#!/usr/bin/env python3
"""Create, verify or restore a DocForge-managed local data archive."""
from contextlib import closing
import hashlib
import json
import os
from pathlib import Path
import re
import sqlite3
import stat
import sys
import tempfile
import time
import uuid
import zipfile

MANIFEST_NAME = "manifest.json"
DATABASE_NAME = "database/docforge.db"
PREFERENCES_NAME = "preferences.json"
ARCHIVE_VERSION = 2
CHUNK_SIZE = 1024 * 1024
MAX_METADATA = 16 * CHUNK_SIZE
MAX_ARCHIVE_BYTES = 16 * 1024 * CHUNK_SIZE
MAX_MEMBERS = 10000


def transfer(source, destination=None, limit=MAX_ARCHIVE_BYTES):
    digest = hashlib.sha256()
    size = 0
    for chunk in iter(lambda: source.read(CHUNK_SIZE), b""):
        size += len(chunk)
        if size > limit:
            raise ValueError("the backup entry exceeds the size limit")
        if destination is not None:
            destination.write(chunk)
        digest.update(chunk)
    return size, digest.hexdigest()


def file_digest(path):
    with open(path, "rb") as source:
        return transfer(source)


def safe_name(value):
    value = str(value or "document")
    value = re.sub(r"[^A-Za-z0-9._-]+", "-", value).strip("-")
    return value[:120].rstrip(".") or "document"


def readonly_database(path):
    connection = sqlite3.connect(Path(path).absolute().as_uri() + "?mode=ro", uri=True)
    connection.execute("PRAGMA trusted_schema = OFF")
    return connection


def check_database(connection):
    if connection.execute("PRAGMA integrity_check").fetchone() != ("ok",):
        raise ValueError("the database snapshot failed integrity_check")
    if connection.execute("PRAGMA foreign_key_check").fetchone() is not None:
        raise ValueError("the database snapshot contains invalid references")


def collect_documents(database):
    documents, versions, drafts, external = [], [], [], []
    connection = readonly_database(database)
    connection.row_factory = sqlite3.Row
    try:
        for row in connection.execute(
            "SELECT id, title, path, managed_path, size_bytes FROM library_items"
            " WHERE trashed_at = 0 AND managed_path <> '' ORDER BY id"
        ):
            documents.append(dict(row))
        for row in connection.execute(
            "SELECT v.id, v.document_id, v.version_number, v.path, v.size_bytes"
            " FROM document_versions v JOIN library_items d ON d.id = v.document_id"
            " WHERE v.trashed_at = 0 AND d.trashed_at = 0 ORDER BY v.document_id, v.version_number"
        ):
            versions.append(dict(row))
        for row in connection.execute(
            "SELECT id, name, draft_path, updated_at FROM drafts ORDER BY id"
        ):
            drafts.append(dict(row))
        for row in connection.execute(
            "SELECT id, title, path FROM library_items"
            " WHERE trashed_at = 0 AND (managed_path = '' OR managed_path IS NULL)"
        ):
            external.append(dict(row))
        trashed = connection.execute(
            "SELECT (SELECT COUNT(*) FROM library_items WHERE trashed_at > 0)"
            " + (SELECT COUNT(*) FROM document_versions WHERE trashed_at > 0)"
        ).fetchone()[0]
    finally:
        connection.close()
    return documents, versions, drafts, external, trashed


def positive_integer(value):
    if type(value) is not int or value < 1:
        raise ValueError("the database snapshot contains an invalid record number")
    return value


def entries(documents, versions, drafts):
    for row in documents:
        path = row["managed_path"]
        item = positive_integer(row["id"])
        name = f"library/{item}-{safe_name(os.path.basename(path))}"
        yield "document", item, path, name
    for row in versions:
        path = row["path"]
        item = positive_integer(row["id"])
        document = positive_integer(row["document_id"])
        version = positive_integer(row["version_number"])
        name = f"versions/{document}/{version}-{safe_name(os.path.basename(path))}"
        yield "version", item, path, name
    for row in drafts:
        path = row["draft_path"]
        item = positive_integer(row["id"])
        name = f"drafts/{item}-{safe_name(os.path.basename(path))}"
        yield "draft", item, path, name


def owned_file(path, root):
    source = Path(path).absolute()
    if (root.resolve() != root or source.resolve(strict=True) != source
            or not source.is_relative_to(root)):
        raise ValueError("a backup file is outside its DocForge storage directory")
    info = source.stat()
    if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
        raise ValueError("a backup file must be a regular, unshared file")
    return info


def fingerprint(info):
    return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns


def create(payload):
    data_dir = Path(payload["data_dir"]).resolve()
    database = payload["database_path"]
    output = Path(payload["output"]).absolute()
    # BackupService reserves this output inside a private staging directory.
    # The application publishes it only after this helper completes.
    with tempfile.TemporaryDirectory(prefix=".docforge-backup-", dir=output.parent) as work:
        snapshot = Path(work) / "docforge.db"
        staged = Path(work) / "backup.zip"
        with closing(readonly_database(database)) as source:
            data_version = source.execute("PRAGMA data_version").fetchone()
            with closing(sqlite3.connect(snapshot)) as target:
                source.backup(target)
                check_database(target)
            documents, versions, drafts, external, trashed = collect_documents(snapshot)
            preferences = json.dumps(payload.get("preferences") or {},
                                     ensure_ascii=False).encode("utf-8")
            database_size, database_hash = file_digest(snapshot)
            manifest = {
                "archive_version": ARCHIVE_VERSION,
                "created_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                "app_version": str(payload.get("app_version") or ""),
                "database": DATABASE_NAME,
                "database_size": database_size,
                "database_sha256": database_hash,
                "preferences": PREFERENCES_NAME,
                "preferences_size": len(preferences),
                "preferences_sha256": hashlib.sha256(preferences).hexdigest(),
                "files": [],
                "external_references": external,
                "excluded_trash_items": trashed,
                "notes": payload.get("notes") or "",
            }
            observed = []
            with zipfile.ZipFile(staged, "x", compression=zipfile.ZIP_DEFLATED,
                                 compresslevel=6) as archive:
                archive.write(snapshot, DATABASE_NAME)
                archive.writestr(PREFERENCES_NAME, preferences)
                for kind, item_id, path, name in entries(documents, versions, drafts):
                    root = data_dir / name.split("/")[0]
                    before = fingerprint(owned_file(path, root))
                    with open(path, "rb") as handle, archive.open(name, "w", force_zip64=True) as entry:
                        if fingerprint(os.fstat(handle.fileno())) != before:
                            raise ValueError("a backup file changed while being opened")
                        size, digest = transfer(handle, entry)
                        if fingerprint(os.fstat(handle.fileno())) != before:
                            raise ValueError("a backup file changed while being read")
                    observed.append((path, root, before))
                    manifest["files"].append({"arcname": name, "kind": kind, "id": item_id,
                                              "size": size, "sha256": digest})
                archive.writestr(MANIFEST_NAME, json.dumps(manifest, ensure_ascii=False))
            with zipfile.ZipFile(staged) as archive:
                check_archive(archive, Path(work) / "verified")
            archive_hash = file_digest(staged)[1]
            for path, root, before in observed:
                if fingerprint(owned_file(path, root)) != before:
                    raise ValueError("a backup file changed while the archive was being created")
            if source.execute("PRAGMA data_version").fetchone() != data_version:
                raise ValueError("the library changed while the archive was being created")
        staged.chmod(0o600)
        staged.rename(output)
    return report("create", output=str(output), sha256=archive_hash,
                  documents=len(documents), versions=len(versions), drafts=len(drafts),
                  external_references=len(external), excluded_trash_items=trashed,
                  files=len(manifest["files"]))


def check_archive(archive, workspace, restore_files=False):
    infos = archive.infolist()
    if (len(infos) > MAX_MEMBERS
            or sum(entry.file_size for entry in infos) > MAX_ARCHIVE_BYTES):
        raise ValueError("the backup archive exceeds the size or entry limit")
    members = {entry.filename: entry for entry in infos}
    if len(members) != len(infos):
        raise ValueError("the backup archive contains duplicate entries")
    if any(entry.is_dir() or stat.S_IFMT(entry.external_attr >> 16)
           not in (0, stat.S_IFREG) for entry in infos):
        raise ValueError("the backup archive contains a non-file entry")
    for name in (MANIFEST_NAME, DATABASE_NAME, PREFERENCES_NAME):
        if name not in members:
            raise ValueError("the backup archive is missing a required entry")
    if any(members[name].file_size > MAX_METADATA
           for name in (MANIFEST_NAME, PREFERENCES_NAME)):
        raise ValueError("the backup metadata exceeds the size limit")
    manifest = json.loads(archive.read(MANIFEST_NAME))
    if (not isinstance(manifest, dict) or manifest.get("archive_version") not in (1, 2)
            or manifest.get("database") != DATABASE_NAME
            or manifest.get("preferences") != PREFERENCES_NAME
            or not isinstance(manifest.get("files"), list)):
        raise ValueError("invalid or unsupported backup manifest")
    preferences = archive.read(PREFERENCES_NAME)
    if not isinstance(json.loads(preferences), dict):
        raise ValueError("invalid backup preferences")
    if manifest["archive_version"] == ARCHIVE_VERSION and (
            manifest.get("preferences_size") != len(preferences)
            or manifest.get("preferences_sha256") != hashlib.sha256(preferences).hexdigest()):
        raise ValueError("the backup preferences failed validation")

    def read_member(name, digest, size, destination=None):
        info = members.get(name)
        if info is None or info.file_size != size:
            raise ValueError("a backup entry is missing or has an incorrect size")
        with archive.open(info) as handle:
            if destination is None:
                actual = transfer(handle, limit=size)
            else:
                destination.parent.mkdir(parents=True, exist_ok=True)
                with destination.open("xb") as target:
                    actual = transfer(handle, target, limit=size)
        if actual != (size, digest):
            raise ValueError("a backup entry failed checksum verification")

    database = workspace / DATABASE_NAME
    legacy = manifest["archive_version"] == 1
    read_member(DATABASE_NAME, manifest.get("database_sha256"),
                members[DATABASE_NAME].file_size if legacy else manifest.get("database_size"),
                database)
    with closing(readonly_database(database)) as connection:
        check_database(connection)
    documents, versions, drafts, external, _ = collect_documents(database)
    if manifest.get("external_references") != external:
        raise ValueError("the backup external references differ from the database")
    expected = {(kind, item_id): name
                for kind, item_id, _, name in entries(documents, versions, drafts)}
    seen = {MANIFEST_NAME, DATABASE_NAME, PREFERENCES_NAME}
    for item in manifest["files"]:
        if not isinstance(item, dict):
            raise ValueError("invalid backup file record")
        name = expected.pop((item.get("kind"), item.get("id")), None)
        if not name or item.get("arcname") != name or name in seen:
            raise ValueError("a backup entry does not match the database")
        seen.add(name)
        read_member(name, item.get("sha256"), item.get("size"),
                    workspace / name if restore_files else None)
    if expected or seen != members.keys():
        raise ValueError("the backup archive has missing or unexpected entries")
    if restore_files:
        (workspace / PREFERENCES_NAME).write_bytes(preferences)
    return manifest


def report(action, **fields):
    print(json.dumps({"ok": True, "action": action, **fields}, ensure_ascii=False))
    return 0


def verify(payload):
    with tempfile.TemporaryDirectory(prefix="docforge-verify-") as work:
        with zipfile.ZipFile(payload["archive"]) as archive:
            manifest = check_archive(archive, Path(work))
    counts = {key: sum(item["kind"] == kind for item in manifest["files"])
              for key, kind in (("documents", "document"), ("versions", "version"),
                                ("drafts", "draft"))}
    return report("verify", archive=payload["archive"], files_verified=len(manifest["files"]),
                  external_references=len(manifest["external_references"]),
                  created_at=manifest.get("created_at", ""), app_version=manifest.get("app_version", ""),
                  **counts)


def update_draft(connection, item, stage, target, relocated):
    draft_id = item["id"]
    kind, source = connection.execute(
        "SELECT kind, source_path FROM drafts WHERE id = ?", (draft_id,)).fetchone()
    new_source = source
    draft = stage / item["arcname"]
    # Leave existing unrecognized formats and malformed drafts intact.
    if kind in ("editor", "organizer") and draft.stat().st_size <= MAX_METADATA:
        try:
            content = json.loads(draft.read_bytes())
        except (ValueError, UnicodeError):
            content = None
        changed = False
        if isinstance(content, dict):
            if kind == "editor" and source in relocated and content.get("source") == source:
                new_source = relocated[source]
                content["source"] = new_source
                changed = True
            if kind == "organizer" and isinstance(content.get("pages"), list):
                for page in content["pages"]:
                    old = page.get("source") if isinstance(page, dict) else None
                    if isinstance(old, str) and old in relocated:
                        page["source"] = relocated[old]
                        changed = True
            if changed:
                draft.write_text(json.dumps(content, ensure_ascii=False), encoding="utf-8")
    connection.execute("UPDATE drafts SET draft_path = ?, source_path = ? WHERE id = ?",
                       (str(target / item["arcname"]), new_source, draft_id))


def restore(payload):
    archive_path = payload["archive"]
    destination = Path(payload["destination"]).resolve(strict=True)
    stage = Path(payload["stage"]) / "profile"
    with zipfile.ZipFile(archive_path) as archive:
        manifest = check_archive(archive, stage, restore_files=True)
    container = destination / (time.strftime("docforge-restore-%Y%m%d-%H%M%S-") + uuid.uuid4().hex)
    target = container / "profile"
    drafts = []
    relocated = {}
    with closing(sqlite3.connect(stage / DATABASE_NAME)) as connection:
        connection.execute("PRAGMA trusted_schema = OFF")
        connection.execute("PRAGMA foreign_keys = ON")
        with connection:
            connection.execute("DELETE FROM document_versions WHERE trashed_at > 0")
            connection.execute("DELETE FROM library_items WHERE trashed_at > 0")
            for item in manifest["files"]:
                path = str(target / item["arcname"])
                if item["kind"] == "document":
                    old, = connection.execute(
                        "SELECT managed_path FROM library_items WHERE id = ?", (item["id"],)).fetchone()
                    relocated.setdefault(old, path)
                    connection.execute(
                        "UPDATE library_items SET path = ?, managed_path = ? WHERE id = ?",
                        (path, path, item["id"]))
                elif item["kind"] == "version":
                    old, = connection.execute(
                        "SELECT path FROM document_versions WHERE id = ?", (item["id"],)).fetchone()
                    relocated.setdefault(old, path)
                    connection.execute("UPDATE document_versions SET path = ? WHERE id = ?",
                                       (path, item["id"]))
                else:
                    drafts.append(item)
            for entry in manifest["external_references"]:
                relocated.pop(entry["path"], None)
            for item in drafts:
                update_draft(connection, item, stage, target, relocated)
        check_database(connection)
    (stage / "restore-manifest.json").write_text(json.dumps({
        "archive": os.path.abspath(archive_path),
        "restored_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "source_manifest": manifest,
    }, indent=2), encoding="utf-8")
    container.mkdir(mode=0o700)
    try:
        stage.rename(target)
    except OSError:
        container.rmdir()
        raise
    return report("restore", destination=str(target), database=str(target / DATABASE_NAME),
                  files_verified=len(manifest["files"]),
                  external_references=len(manifest["external_references"]))


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    action = str(payload.get("action") or "create")
    if action == "create":
        return create(payload)
    if action == "verify":
        return verify(payload)
    if action == "restore":
        return restore(payload)
    raise ValueError("unsupported backup action")


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "backup_failed",
                          "detail": str(exc)[:500]}))
        sys.exit(1)
