#!/usr/bin/env bash
# Validate the built plugin: pluginval (VST3 + AU) and auval. Usage: scripts/validate.sh [strictness]
set -euo pipefail
cd "$(dirname "$0")/.."
STRICT="${1:-5}"
scripts/fetch_pluginval.sh
PV="tools/pluginval/pluginval.app/Contents/MacOS/pluginval"
VST3=$(find build -name "additive_.vst3" -type d | head -1)
AU=$(find build -name "additive_.component" -type d | head -1)
[ -n "$VST3" ] || { echo "VST3 not found in build/"; exit 1; }
[ -n "$AU" ]   || { echo "AU not found in build/"; exit 1; }

echo "== pluginval VST3 (strictness $STRICT)"
"$PV" --strictness-level "$STRICT" --validate-in-process --skip-gui-tests --timeout-ms 600000 --validate "$VST3"

# AU must be visible to the system component registry; COPY_PLUGIN_AFTER_BUILD installs it to ~/Library.
INSTALLED_AU="$HOME/Library/Audio/Plug-Ins/Components/additive_.component"
if [ ! -d "$INSTALLED_AU" ]; then
  mkdir -p "$(dirname "$INSTALLED_AU")"; cp -R "$AU" "$INSTALLED_AU"
fi
killall -9 AudioComponentRegistrar 2>/dev/null || true
sleep 1

echo "== pluginval AU (strictness $STRICT)"
"$PV" --strictness-level "$STRICT" --validate-in-process --skip-gui-tests --timeout-ms 600000 --validate "$INSTALLED_AU"

echo "== auval"
auval -v aumu Adt1 Rmsl
echo "== validate OK"
