#!/usr/bin/env bash
# Download pluginval (pinned) into tools/pluginval/. Idempotent.
set -euo pipefail
cd "$(dirname "$0")/.."
VERSION="${PLUGINVAL_VERSION:-v1.0.4}"
DEST="tools/pluginval"
if [ -x "$DEST/pluginval.app/Contents/MacOS/pluginval" ]; then
  echo "pluginval already present in $DEST"; exit 0
fi
mkdir -p "$DEST"
URL="https://github.com/Tracktion/pluginval/releases/download/${VERSION}/pluginval_macOS.zip"
echo "Fetching $URL"
curl -fsSL "$URL" -o "$DEST/pluginval_macOS.zip"
(cd "$DEST" && unzip -oq pluginval_macOS.zip && rm pluginval_macOS.zip)
xattr -dr com.apple.quarantine "$DEST/pluginval.app" 2>/dev/null || true
echo "pluginval $VERSION installed in $DEST"
