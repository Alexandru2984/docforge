import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest


class BackupVerifierTests(unittest.TestCase):
    def test_requires_matching_document_from_dump(self):
        helper = Path(__file__).resolve().parents[2] / "scripts" / "verify-backup.py"
        content = b"synthetic document content"
        digest = hashlib.sha256(content).hexdigest()
        rows = ("COPY public.documents (storage_key, size_bytes, sha256) FROM stdin;\n"
                f"objects/sample.pdf\t{len(content)}\t{digest}\n\\.\n")
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "storage.tar"
            for name, data, valid in (
                ("storage/objects/sample.pdf", content, True),
                ("storage/objects/sample.pdf", b"x" * len(content), False),
                ("storage/objects/sample.pdf", content[:-1], False),
                ("storage/objects/other.pdf", content, False),
            ):
                with self.subTest(name=name, valid=valid):
                    with tarfile.open(path, "w") as archive:
                        member = tarfile.TarInfo(name)
                        member.size = len(data)
                        archive.addfile(member, io.BytesIO(data))
                    result = subprocess.run(
                        [sys.executable, helper, path, "storage"],
                        input=rows, text=True, capture_output=True, timeout=15,
                    )
                    self.assertEqual(result.returncode == 0, valid, result.stderr)
            incomplete = subprocess.run(
                [sys.executable, helper, path, "storage"],
                input=rows.removesuffix("\\.\n"), text=True, capture_output=True, timeout=15,
            )
            self.assertNotEqual(incomplete.returncode, 0)
            self.assertIn("no complete documents COPY section", incomplete.stderr)
