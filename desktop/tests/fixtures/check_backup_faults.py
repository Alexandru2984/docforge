"""Exercise backup failure boundaries using a synthetic profile."""
import importlib.util
from pathlib import Path
import sqlite3
import sys
import tempfile
from unittest.mock import patch


def expect_error(operation, message):
    try:
        operation()
    except (OSError, ValueError) as error:
        assert message in str(error), error
    else:
        raise AssertionError(f"expected failure: {message}")


def main():
    helper, directory, source, database = sys.argv[1:]
    spec = importlib.util.spec_from_file_location("backup", helper)
    backup = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(backup)
    root = Path(directory)
    source = Path(source)
    archive = root / "backup.zip"
    payload = {"database_path": database, "data_dir": directory, "output": str(archive)}
    check = backup.check_archive

    def change_database(*args, **kwargs):
        with sqlite3.connect(database) as writer:
            writer.execute("INSERT INTO library_collections(name, created_at) VALUES (?, 0)",
                           ("Synthetic concurrent commit",))
        return check(*args, **kwargs)

    def change_file(*args, **kwargs):
        with source.open("ab") as writer:
            writer.write(b"\n% synthetic concurrent edit\n")
        return check(*args, **kwargs)

    for mutation, message in [(change_database, "library changed"),
                              (change_file, "backup file changed")]:
        with patch.object(backup, "check_archive", mutation):
            expect_error(lambda: backup.create(payload), message)
        assert not archive.exists()

    backup.create(payload)
    with patch.object(backup, "MAX_ARCHIVE_BYTES", 128):
        expect_error(lambda: backup.verify({"archive": str(archive)}), "size or entry limit")

    destination = root / "restore"
    destination.mkdir()
    with tempfile.TemporaryDirectory(dir=destination, prefix=".test-restore-") as stage:
        restore = {"archive": str(archive), "destination": str(destination), "stage": stage}
        with patch.object(Path, "rename", side_effect=PermissionError("synthetic rename failure")):
            expect_error(lambda: backup.restore(restore), "synthetic rename failure")
        assert not list(destination.glob("docforge-restore-*"))
    assert not list(destination.iterdir())


if __name__ == "__main__":
    main()
