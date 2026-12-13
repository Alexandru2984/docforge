#!/usr/bin/env python3
"""Create, verify or restore a DocForge-managed local data archive."""
import hashlib
import json
import os
import re
import sqlite3
import sys
import tempfile
import time
import zipfile

MANIFEST_NAME = "manifest.json"
ARCHIVE_VERSION = 1


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def safe_name(value):
    value = str(value or "document")
    value = re.sub(r"[^A-Za-z0-9._-]+", "-", value).strip("-")
    return value[:120] or "document"


def within(path, root):
    try:
        return os.path.commonpath([os.path.realpath(path), os.path.realpath(root)]) == os.path.realpath(root)
    except ValueError:
        return False


def snapshot_database(source, destination):
    source_db = sqlite3.connect("file:" + source + "?mode=ro", uri=True)
    target_db = sqlite3.connect(destination)
    try:
        source_db.backup(target_db)
        result = target_db.execute("PRAGMA integrity_check").fetchone()
        if not result or result[0] != "ok":
            raise RuntimeError("the database snapshot failed integrity_check")
    finally:
        target_db.close()
        source_db.close()


def collect_documents(database):
    documents, versions, drafts, external = [], [], [], []
    connection = sqlite3.connect(database)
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


def create(payload):
    data_dir = os.path.realpath(payload["data_dir"])
    database = payload["database_path"]
    output = payload["output"]
    if os.path.exists(output):
        raise ValueError("the backup destination already exists")
    if not os.path.isfile(database):
        raise ValueError("the DocForge database is missing")
    documents, versions, drafts, external, trashed = collect_documents(database)
    manifest = {
        "archive_version": ARCHIVE_VERSION,
        "created_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "app_version": str(payload.get("app_version") or ""),
        "database": "database/docforge.db",
        "preferences": "preferences.json",
        "files": [],
        "external_references": external,
        "excluded_trash_items": trashed,
        "notes": payload.get("notes") or "",
    }
    with tempfile.TemporaryDirectory(prefix="docforge-backup-") as work:
        snapshot = os.path.join(work, "docforge.db")
        snapshot_database(database, snapshot)
        manifest["database_sha256"] = sha256(snapshot)
        with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED,
                             compresslevel=6) as archive:
            archive.write(snapshot, "database/docforge.db")
            preferences = json.dumps(payload.get("preferences") or {},
                                     ensure_ascii=False, indent=2)
            archive.writestr("preferences.json", preferences)
            def add_file(path, arcname, kind, item_id, detail=None):
                if not path or not os.path.isfile(path):
                    return
                if not within(path, data_dir):
                    manifest["files"].append({
                        "path": path, "kind": kind, "id": item_id,
                        "skipped": "outside DocForge data directory"
                    })
                    return
                archive.write(path, arcname)
                manifest["files"].append({
                    "arcname": arcname, "kind": kind, "id": item_id,
                    "size": os.path.getsize(path), "sha256": sha256(path),
                    "detail": detail or "",
                })
            for document in documents:
                arcname = "library/%s-%s" % (
                    document["id"], safe_name(os.path.basename(document["managed_path"])))
                add_file(document["managed_path"], arcname, "document", document["id"],
                         document["title"])
            for version in versions:
                arcname = "versions/%s/%s-%s" % (
                    version["document_id"], version["version_number"],
                    safe_name(os.path.basename(version["path"])))
                add_file(version["path"], arcname, "version", version["id"],
                         "document %s version %s" % (version["document_id"],
                                                     version["version_number"]))
            for draft in drafts:
                arcname = "drafts/%s-%s" % (
                    draft["id"], safe_name(os.path.basename(draft["draft_path"])))
                add_file(draft["draft_path"], arcname, "draft", draft["id"],
                         draft["name"])
            archive.writestr(MANIFEST_NAME,
                             json.dumps(manifest, ensure_ascii=False, indent=2))
    archive_hash = sha256(output)
    print(json.dumps({
        "ok": True, "action": "create", "output": output,
        "sha256": archive_hash, "documents": len(documents),
        "versions": len(versions), "drafts": len(drafts),
        "external_references": len(external),
        "excluded_trash_items": trashed,
        "files": len(manifest["files"]),
    }, ensure_ascii=False))
    return 0


def load_manifest(archive):
    with zipfile.ZipFile(archive) as zipped:
        try:
            return json.loads(zipped.read(MANIFEST_NAME).decode("utf-8"))
        except KeyError as exc:
            raise ValueError("the archive has no manifest") from exc


def verify_archive(archive):
    manifest = load_manifest(archive)
    if manifest.get("archive_version") != ARCHIVE_VERSION:
        raise ValueError("unsupported archive version")
    verified = 0
    failures = []
    with zipfile.ZipFile(archive) as zipped:
        names = set(zipped.namelist())
        for item in manifest.get("files", []):
            arcname = item.get("arcname")
            if not arcname or arcname not in names:
                failures.append("missing file: %s" % arcname)
                continue
            data = zipped.read(arcname)
            if len(data) != int(item.get("size", -1)):
                failures.append("size mismatch: %s" % arcname)
                continue
            if hashlib.sha256(data).hexdigest() != item.get("sha256"):
                failures.append("hash mismatch: %s" % arcname)
                continue
            verified += 1
        database_name = manifest.get("database")
        if database_name not in names:
            failures.append("database snapshot is missing")
        else:
            database_data = zipped.read(database_name)
            if hashlib.sha256(database_data).hexdigest() != manifest.get("database_sha256"):
                failures.append("database snapshot hash mismatch")
            with tempfile.TemporaryDirectory(prefix="docforge-verify-") as work:
                path = os.path.join(work, "docforge.db")
                with open(path, "wb") as handle:
                    handle.write(database_data)
                try:
                    connection = sqlite3.connect(path)
                    result = connection.execute("PRAGMA integrity_check").fetchone()
                    connection.close()
                    if not result or result[0] != "ok":
                        failures.append("database integrity_check failed")
                except Exception as exc:  # noqa: BLE001
                    failures.append("database read failed: %s" % str(exc)[:120])
    if failures:
        raise ValueError("; ".join(failures[:10]))
    return manifest, verified


def verify(payload):
    manifest, verified = verify_archive(payload["archive"])
    print(json.dumps({
        "ok": True, "action": "verify", "archive": payload["archive"],
        "files_verified": verified,
        "documents": sum(1 for item in manifest.get("files", [])
                         if item.get("kind") == "document"),
        "versions": sum(1 for item in manifest.get("files", [])
                        if item.get("kind") == "version"),
        "drafts": sum(1 for item in manifest.get("files", [])
                      if item.get("kind") == "draft"),
        "external_references": len(manifest.get("external_references", [])),
        "created_at": manifest.get("created_at", ""),
        "app_version": manifest.get("app_version", ""),
    }, ensure_ascii=False))
    return 0


def restore(payload):
    archive = payload["archive"]
    destination = os.path.realpath(payload["destination"])
    manifest, verified = verify_archive(archive)
    target = os.path.join(destination,
                          "docforge-restore-" + time.strftime("%Y%m%d-%H%M%S"))
    if os.path.exists(target):
        raise ValueError("the restore destination already exists")
    os.makedirs(target, mode=0o700)
    with zipfile.ZipFile(archive) as zipped:
        for name in zipped.namelist():
            normalized = os.path.normpath(name)
            if normalized.startswith("..") or os.path.isabs(normalized):
                raise ValueError("the archive contains an unsafe path")
            if name == MANIFEST_NAME:
                continue
            path = os.path.join(target, normalized)
            os.makedirs(os.path.dirname(path), mode=0o700, exist_ok=True)
            with open(path, "wb") as handle:
                handle.write(zipped.read(name))
    # Rewrite managed paths so the isolated restored profile is internally
    # consistent. External references keep their original explicit paths.
    database_path = os.path.join(target, manifest.get("database", "database/docforge.db"))
    if os.path.isfile(database_path):
        connection = sqlite3.connect(database_path)
        try:
            for item in manifest.get("files", []):
                arcname = item.get("arcname")
                if not arcname:
                    continue
                restored_path = os.path.join(target, arcname)
                if item.get("kind") == "document":
                    connection.execute(
                        "UPDATE library_items SET path = ?, managed_path = ? WHERE id = ?",
                        (restored_path, restored_path, item.get("id")))
                elif item.get("kind") == "version":
                    connection.execute(
                        "UPDATE document_versions SET path = ? WHERE id = ?",
                        (restored_path, item.get("id")))
                elif item.get("kind") == "draft":
                    connection.execute(
                        "UPDATE drafts SET draft_path = ? WHERE id = ?",
                        (restored_path, item.get("id")))
            connection.commit()
        finally:
            connection.close()
    with open(os.path.join(target, "restore-manifest.json"), "w",
              encoding="utf-8") as handle:
        json.dump({"archive": os.path.abspath(archive),
                   "restored_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                   "source_manifest": manifest}, handle, indent=2)
    print(json.dumps({
        "ok": True, "action": "restore", "destination": target,
        "files_verified": verified,
        "database": os.path.join(target, manifest.get("database", "database/docforge.db")),
        "external_references": len(manifest.get("external_references", [])),
    }, ensure_ascii=False))
    return 0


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
