#!/bin/sh
# Install the official veraPDF CLI into the project-owned .verapdf directory.
# Source: https://software.verapdf.org/rel/1.30/
# Artifact: verapdf-greenfield-1.30.4-installer.zip
# SHA-256: 04415ef3f149526a3048b9889723e81320ddf013bd891bcc7f0f297f3eadcc23
# Signing key: 13DD102B4DD69354D12DE5A83184863278B17FE7
#              Carl Wilson <techlead@verapdf.org>
set -eu

VERSION="1.30.4"
BASE_URL="https://software.verapdf.org/rel/1.30"
ARCHIVE="verapdf-greenfield-${VERSION}-installer.zip"
EXPECTED_SHA256="04415ef3f149526a3048b9889723e81320ddf013bd891bcc7f0f297f3eadcc23"
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJECT_DIR=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
DESTINATION="$PROJECT_DIR/.verapdf/$VERSION"

if [ -x "$DESTINATION/verapdf" ]; then
    echo "veraPDF $VERSION is already installed at $DESTINATION"
    exit 0
fi

command -v curl >/dev/null 2>&1 || { echo "curl is required" >&2; exit 1; }
command -v unzip >/dev/null 2>&1 || { echo "unzip is required" >&2; exit 1; }
command -v gpg >/dev/null 2>&1 || { echo "gpg is required" >&2; exit 1; }
command -v java >/dev/null 2>&1 || { echo "Java is required for the veraPDF installer" >&2; exit 1; }

WORK=$(mktemp -d "${TMPDIR:-/tmp}/docforge-verapdf.XXXXXX")
cleanup() {
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

curl -fsSLo "$WORK/$ARCHIVE" "$BASE_URL/$ARCHIVE"
curl -fsSLo "$WORK/$ARCHIVE.asc" "$BASE_URL/$ARCHIVE.asc"
printf '%s  %s\n' "$EXPECTED_SHA256" "$WORK/$ARCHIVE" | sha256sum -c -

mkdir -m 700 "$WORK/gnupg"
gpg --homedir "$WORK/gnupg" --batch --import \
    "$SCRIPT_DIR/verapdf-signing-key.asc" >/dev/null 2>&1
gpg --homedir "$WORK/gnupg" --batch --verify \
    "$WORK/$ARCHIVE.asc" "$WORK/$ARCHIVE"

unzip -q "$WORK/$ARCHIVE" -d "$WORK/installer"
mkdir -p "$PROJECT_DIR/.verapdf"
cat > "$WORK/auto-install.xml" <<XML
<AutomatedInstallation langpack="eng">
    <com.izforge.izpack.panels.htmlhello.HTMLHelloPanel id="welcome"/>
    <com.izforge.izpack.panels.target.TargetPanel id="install_dir">
        <installpath>$DESTINATION</installpath>
    </com.izforge.izpack.panels.target.TargetPanel>
    <com.izforge.izpack.panels.packs.PacksPanel id="sdk_pack_select">
        <pack index="0" name="veraPDF GUI" selected="false"/>
        <pack index="1" name="veraPDF CLI" selected="true"/>
        <pack index="2" name="veraPDF Documentation" selected="false"/>
        <pack index="3" name="veraPDF Sample Plugins" selected="false"/>
    </com.izforge.izpack.panels.packs.PacksPanel>
    <com.izforge.izpack.panels.install.InstallPanel id="install"/>
    <com.izforge.izpack.panels.finish.FinishPanel id="finish"/>
</AutomatedInstallation>
XML

cd "$WORK/installer/verapdf-greenfield-$VERSION"
./verapdf-install "$WORK/auto-install.xml" >/dev/null
test -x "$DESTINATION/verapdf"
echo "veraPDF $VERSION installed at $DESTINATION"
