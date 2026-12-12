#!/usr/bin/env python3
"""Emit a CycloneDX inventory of installed DocForge runtime components."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import quote
from zipfile import ZipFile


def command(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT).strip()


def java_components(validator):
    seen = set()
    for jar in sorted((Path(validator).resolve().parent / "bin").glob("*.jar")):
        with jar.open("rb") as source:
            digest = hashlib.file_digest(source, "sha256").hexdigest()
        yield {
            "type": "file", "name": jar.name,
            "hashes": [{"alg": "SHA-256", "content": digest}],
        }
        with ZipFile(jar) as archive:
            for entry in archive.infolist():
                match = re.fullmatch(r"META-INF/maven/([^/]+)/([^/]+)/pom\.properties", entry.filename)
                if not match or entry.file_size > 8192:
                    continue
                group, name = match.groups()
                metadata = archive.read(entry).decode("latin-1")
                version = re.search(r"^version\s*=\s*(\S+)", metadata, re.MULTILINE)
                if not version:
                    continue
                coordinate = (group, name, version.group(1))
                if coordinate in seen:
                    continue
                seen.add(coordinate)
                yield {
                    "type": "library", "group": group, "name": name, "version": version.group(1),
                    "purl": f"pkg:maven/{quote(group)}/{quote(name)}@{quote(version.group(1))}",
                }


def inventory(validator, drogon_revision, pqxx_revision):
    packages = re.compile(
        r"(?:lib(?:argon2|brotli|c-ares|gs|jsoncpp|magic|pq|ssl|stdc\+\+|zstd).*|"
        r"zlib1g|qpdf|libqpdf.*|poppler-utils|libpoppler[0-9]+|ghostscript|"
        r"libreoffice-(?:core|writer|calc|impress)|tesseract-ocr(?:-eng|-ron)?|ocrmypdf|"
        r"python3(?:-pikepdf|-reportlab|-pil|-lxml|-cffi-backend|-cryptography|-packaging|"
        r"-pdfminer|-pluggy|-pypdfium2|-coloredlogs|-deprecation|-rich)?|img2pdf|fonts-dejavu-core|"
        r"openjdk-\d+-jre(?:-headless)?|postgresql-(?:client-)?\d+|nginx)"
    )
    for entry in command("dpkg-query", "-W", "-f=${Package}\t${Version}\t${Architecture}\t${db:Status-Status}\n").splitlines():
        name, version, architecture, status = entry.split("\t")
        if status != "installed" or not packages.fullmatch(name) or name.endswith("-dev"):
            continue
        yield {
            "type": "library", "name": name, "version": version,
            "purl": f"pkg:deb/ubuntu/{name}@{quote(version, safe='')}?arch={architecture}",
        }
    for repository, version, revision in (
        ("drogonframework/drogon", "1.9.11", drogon_revision),
        ("jtv/libpqxx", command("pkg-config", "--modversion", "libpqxx"), pqxx_revision),
    ):
        yield {
            "type": "library", "name": repository.rsplit("/", 1)[1], "version": version,
            "externalReferences": [{"type": "vcs", "url": f"https://github.com/{repository}/tree/{revision}"}],
        }
    if validator:
        version = re.search(r"^veraPDF\s+(\S+)", command(validator, "--version"), re.MULTILINE)
        if not version:
            raise ValueError("could not identify the configured veraPDF release")
        yield {
            "type": "application", "name": "veraPDF", "version": version.group(1),
            "externalReferences": [{"type": "website", "url": "https://verapdf.org/"}],
        }
        yield from java_components(validator)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verapdf")
    parser.add_argument("--drogon-revision", required=True)
    parser.add_argument("--libpqxx-revision", required=True)
    args = parser.parse_args()
    print(json.dumps({
        "bomFormat": "CycloneDX", "specVersion": "1.5", "version": 1,
        "components": list(inventory(args.verapdf, args.drogon_revision, args.libpqxx_revision)),
    }, indent=2))
