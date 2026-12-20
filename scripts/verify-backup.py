#!/usr/bin/env python3
"""Verify that the document rows in a pg_restore stream match a storage tar."""
import hashlib
import re
import sys
import tarfile


def expected_documents(rows):
    for line in rows:
        header = re.fullmatch(r"COPY public\.documents \((.+)\) FROM stdin;\n", line)
        if header is None:
            continue
        columns = header.group(1).split(", ")
        key, size, digest = (columns.index(name) for name in ("storage_key", "size_bytes", "sha256"))
        documents = {}
        for line in rows:
            if line == "\\.\n":
                return documents
            values = line.rstrip("\n").split("\t")
            documents[values[key]] = (int(values[size]), values[digest])
    raise ValueError("the backup contains no complete documents COPY section")


def _safe_member_name(name):
    if name.startswith("/") or "\\" in name or ".." in name.split("/"):
        raise ValueError(f"unsafe archive member path: {name}")


def verify_storage(documents, archive, root):
    missing = {f"{root}/{key}": info for key, info in documents.items()}
    seen = set()
    with tarfile.open(archive, "r|", bufsize=256 * 1024) as storage:
        for member in storage:
            _safe_member_name(member.name)
            if member.name in seen:
                raise ValueError(f"duplicate archive member: {member.name}")
            seen.add(member.name)
            info = missing.pop(member.name, None)
            if info is None:
                continue
            size, digest = info
            if not member.isfile() or member.size != size:
                raise ValueError("a backed-up document has the wrong type or size")
            with storage.extractfile(member) as content:
                checksum = hashlib.sha256()
                while chunk := content.read(256 * 1024):
                    checksum.update(chunk)
            if checksum.hexdigest() != digest:
                raise ValueError("a backed-up document does not match its stored hash")
    if missing:
        raise ValueError("the storage archive is missing a document referenced by the dump")


if __name__ == "__main__":
    try:
        verify_storage(expected_documents(sys.stdin), sys.argv[1], sys.argv[2])
    except (ValueError, IndexError, OSError, tarfile.TarError) as error:
        sys.exit(f"Backup verification failed: {error}")
