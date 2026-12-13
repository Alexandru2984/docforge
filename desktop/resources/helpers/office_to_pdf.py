#!/usr/bin/env python3
"""Convert Office documents to PDF with an isolated LibreOffice profile."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        plan = json.load(handle)
    source = plan["input"]
    output = plan["output"]
    work = plan.get("stage") or os.path.dirname(output)
    profile = os.path.join(work, "lo-profile")
    outdir = os.path.join(work, "lo-out")
    os.makedirs(profile, mode=0o700, exist_ok=True)
    os.makedirs(outdir, mode=0o700, exist_ok=True)
    # Macro security: very high, no automatic macro execution.
    user_dir = os.path.join(profile, "user")
    os.makedirs(user_dir, mode=0o700, exist_ok=True)
    config = os.path.join(user_dir, "registrymodifications.xcu")
    with open(config, "w", encoding="utf-8") as handle:
        handle.write(
            '<?xml version="1.0" encoding="UTF-8"?>'
            '<oor:items xmlns:oor="http://openoffice.org/2001/registry">'
            '<item oor:path="/org.openoffice.Office.Common/Security/Scripting">'
            '<prop oor:name="MacroSecurityLevel" oor:op="fuse"><value>3</value></prop>'
            '<prop oor:name="DisableMacrosExecution" oor:op="fuse"><value>true</value></prop>'
            '</item></oor:items>'
        )
    argv = [
        "soffice", "--headless", "--norestore", "--nolockcheck", "--nodefault",
        f"-env:UserInstallation={Path(profile).resolve().as_uri()}",
        "--convert-to", "pdf", "--outdir", outdir, source,
    ]
    result = subprocess.run(argv, capture_output=True, text=True, timeout=600)
    produced = [
        os.path.join(outdir, name)
        for name in os.listdir(outdir)
        if name.lower().endswith(".pdf")
    ]
    if result.returncode != 0 or not produced:
        raise RuntimeError((result.stderr or result.stdout or "LibreOffice failed")[:400])
    shutil.copyfile(produced[0], output)
    print(json.dumps({"ok": True, "outputs": [output]}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "office_conversion_failed",
                          "detail": str(exc)[:400]}))
        sys.exit(1)
