# BLOCKERS.md — things only Seth can do

Items are added as they come up. Resolved items move to the bottom.

## Open
1. **Replace `CLAUDE.md`.** The checked-in `CLAUDE.md` is for an OP-1-style arpeggiator ("ARP-1"), not additive_. The build is following its generic process rules only (see DECISIONS.md #1). Please replace it with an additive_ version (keep the ADHD-friendly reporting format and hard rules; drop the arp behaviour spec, control map, and `Arp1` identity).
2. **Fill in `CLAUDE.md → My setup`**: main DAW for testing (Logic, Live 12 and REAPER are installed).

3. **Developer ID signing (v1 release).** `scripts/release.sh` produces an ad-hoc signed zip in `dist/`. For distribution outside your own machines, sign with your Developer ID Application certificate (needs your Apple Developer account and the certificate in your login keychain):
   ```bash
   scripts/release.sh v1.0.0
   for b in dist/additive_-v1.0.0-macOS/additive_.vst3 dist/additive_-v1.0.0-macOS/additive_.component dist/additive_-v1.0.0-macOS/additive_.app; do
     codesign --force --deep --options runtime --timestamp -s "Developer ID Application: Richardson Media Solutions LLC (TEAMID)" "$b"
   done
   ```
4. **Notarization.** After signing: `ditto -c -k --keepParent dist/additive_-v1.0.0-macOS dist/notarize.zip && xcrun notarytool submit dist/notarize.zip --keychain-profile "AC_PASSWORD" --wait`, then `xcrun stapler staple` each bundle. The keychain profile comes from `xcrun notarytool store-credentials AC_PASSWORD --apple-id <id> --team-id <TEAMID>` (app-specific password).
5. **Installer (optional).** A `.pkg` that drops the VST3/AU/app into `~/Library/Audio/Plug-Ins/...` and `/Applications`: `pkgbuild --component ... --install-location ...` per bundle, `productbuild --synthesize`, then sign with "Developer ID Installer" and notarize the pkg. Until then the zip + manual install instructions in `MANUAL.md` §1 are the release.
6. **Listen before announcing v1.** Nothing in this build has been heard by a person: the factory presets were levelled and checked by measurement only. Load `renders/v0.13/m13_*.wav` or the plugin itself in your DAW and flag any preset that needs re-voicing.

## Resolved
- (none)
