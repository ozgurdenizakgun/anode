#!/bin/bash
# Builds an unsigned macOS installer package from a Release build:
#   dist/Anode-v<version>-macOS-universal.pkg
# It installs Anode.component, Anode.vst3 and Anode.app either for the current user
# (~/Library/Audio/Plug-Ins, ~/Applications; no admin password) or for all users
# (/Library/Audio/Plug-Ins, /Applications). Files placed by Installer are not quarantined,
# so no Terminal step (xattr) is needed after installing. The package itself is not signed:
# Gatekeeper asks once, and it is opened from System Settings > Privacy & Security > Open Anyway.
#
# Usage: tools/make_macos_pkg.sh [build-dir]      (default: build)
set -euo pipefail

cd "$(dirname "$0")/.."
BUILD="${1:-build}"
ART="$BUILD/Anode_artefacts/Release"
VERSION="$(sed -n 's/^project(Anode VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
OUT="dist/Anode-v$VERSION-macOS-universal.pkg"

for b in AU/Anode.component VST3/Anode.vst3 Standalone/Anode.app; do
    [ -d "$ART/$b" ] || { echo "missing $ART/$b: build the Release configuration first" >&2; exit 1; }
    codesign -v "$ART/$b"
done

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
ROOT="$WORK/root"
mkdir -p "$ROOT/Library/Audio/Plug-Ins/Components" "$ROOT/Library/Audio/Plug-Ins/VST3" "$ROOT/Applications"
ditto "$ART/AU/Anode.component" "$ROOT/Library/Audio/Plug-Ins/Components/Anode.component"
ditto "$ART/VST3/Anode.vst3" "$ROOT/Library/Audio/Plug-Ins/VST3/Anode.vst3"
ditto "$ART/Standalone/Anode.app" "$ROOT/Applications/Anode.app"

# Install exactly where stated: never "relocate" a bundle to a copy found elsewhere on disk.
pkgbuild --analyze --root "$ROOT" "$WORK/components.plist" > /dev/null
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$WORK/components.plist" > /dev/null 2>&1; do
    /usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$WORK/components.plist" > /dev/null 2>&1 || true
    /usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$WORK/components.plist"
    i=$((i + 1))
done

pkgbuild --root "$ROOT" --component-plist "$WORK/components.plist" --identifier com.ozda.anode.pkg \
         --version "$VERSION" --install-location / "$WORK/anode.pkg" > /dev/null

cat > "$WORK/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Anode $VERSION</title>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="true"/>
    <volume-check><allowed-os-versions><os-version min="11.0"/></allowed-os-versions></volume-check>
    <welcome mime-type="text/plain"><![CDATA[Anode $VERSION - hybrid wavetable synthesizer, powered by thermion dsp.

Installs:
  Anode.component (AU, for GarageBand and Logic)
  Anode.vst3      (VST3)
  Anode.app       (Standalone)

Choose "Install for me only" to install into your own Library without an admin password.
Restart your DAW (GarageBand: Cmd+Q) after installing.

Apple Silicon and Intel. Licence: GNU AGPLv3.]]></welcome>
    <choices-outline><line choice="anode"/></choices-outline>
    <choice id="anode" title="Anode"><pkg-ref id="com.ozda.anode.pkg"/></choice>
    <pkg-ref id="com.ozda.anode.pkg" version="$VERSION">anode.pkg</pkg-ref>
</installer-gui-script>
EOF

mkdir -p dist
productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK" "$OUT" > /dev/null
echo "$OUT"
