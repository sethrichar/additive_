#!/usr/bin/env bash
# Release build: Release config, universal binary, no tools/tests, ad-hoc code signature on every bundle,
# verification, and a zip in dist/. Usage: scripts/release.sh [version-label]
# Developer ID signing / notarization are manual steps for the account holder (see BLOCKERS.md).
set -euo pipefail
cd "$(dirname "$0")/.."
LABEL="${1:-$(git describe --tags --always)}"
BUILD_DIR="build-dist"
cmake -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DADDITIVE_UNIVERSAL=ON \
      -DADDITIVE_BUILD_TOOLS=OFF -DADDITIVE_BUILD_TESTS=OFF > /dev/null
cmake --build "$BUILD_DIR" --parallel --target additive__VST3 additive__AU additive__Standalone
ART="$BUILD_DIR/src/plugin/additive__artefacts/Release"
VST3="$ART/VST3/additive_.vst3"; AU="$ART/AU/additive_.component"; APP="$ART/Standalone/additive_.app"
for b in "$VST3" "$AU" "$APP"; do
  [ -d "$b" ] || { echo "missing $b"; exit 1; }
  codesign --force --deep --options runtime --timestamp=none -s - "$b"
  codesign --verify --deep --strict "$b"
  lipo -archs "$b/Contents/MacOS/"* | head -1 | sed "s|^|  $(basename "$b"): |"
done
OUT="dist/additive_-$LABEL-macOS"
rm -rf "$OUT" "$OUT.zip"; mkdir -p "$OUT"
cp -R "$VST3" "$AU" "$APP" "$OUT/"
cp MANUAL.md RELEASE_NOTES.md CHANGELOG.md "$OUT/"
(cd dist && ditto -c -k --keepParent "$(basename "$OUT")" "$(basename "$OUT").zip")
echo "release: $OUT.zip"
ls -la "$OUT.zip"
