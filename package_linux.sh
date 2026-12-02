#!/usr/bin/env bash
# Builds all binaries and packages both ASI-plugin and Standalone-DLL distributions into dist/.
# Usage: ./package_linux.sh path/to/NFSMostWanted.WidescreenFix [version, e.g. v0.32]
# The widescreen fix folder is NFSMostWanted.WidescreenFix.zip from ThirteenAG/WidescreenFixesPack's
# "nfsmw" release, extracted (with scripts/ inside). Its .asi and .tpk ship in the ASI-plugin pack,
# which the VR mod needs (it sets the game's physics rate and shadow size through the fix's ini).
# The standalone pack has no ASI loader to load the fix, so it ships without it.
# The version defaults to the latest git tag; it names the zips and is built into the binaries.
set -euo pipefail
cd "$(dirname "$0")"

WSFIX="${1:-}"
USAGE="usage: ./package_linux.sh path/to/NFSMostWanted.WidescreenFix [vX.Y]"
[ -f "$WSFIX/scripts/NFSMostWanted.WidescreenFix.asi" ] && [ -f "$WSFIX/scripts/NFSMostWanted.WidescreenFix.tpk" ] || {
    echo "$USAGE (the extracted widescreen fix zip, with scripts/ inside)" >&2; exit 1;
}
VERSION="${2:-$(git describe --tags --abbrev=0 2>/dev/null || true)}"
case "$VERSION" in
    v[0-9]*) ;;
    *) echo "version must start with v and a digit (e.g. v0.32): $USAGE" >&2; exit 1 ;;
esac
case "$VERSION" in
    *[!a-zA-Z0-9._-]*) echo "invalid version: use letters, digits, dots, underscores or hyphens" >&2; exit 1 ;;
esac

MOD_VERSION="$VERSION" ./build_linux.sh

rm -rf dist
mkdir -p dist/asi-plugins/scripts dist/standalone-dlls
PS=pwsh; command -v pwsh >/dev/null || PS=powershell
$PS -NoProfile -ExecutionPolicy Bypass -File ./prepare-extra-options.ps1 -Destination "$(pwd)/dist/extra-options"
mkdir -p dist/asi-plugins/extras dist/standalone-dlls/extras
cp -a dist/extra-options/. dist/asi-plugins/extras/ExtraOptions/
cp -a dist/extra-options/. dist/standalone-dlls/extras/ExtraOptions/

# 1. ASI plugins pack (for installs with Ultimate ASI Loader + scripts\ folder)
cp vr/bin/d3d9.dll dist/asi-plugins/scripts/nfsmw_vr.asi
cp ffb/build/dinput8.dll dist/asi-plugins/scripts/nfsmw_ffb.asi
cp gameplay/build/dsound.dll dist/asi-plugins/scripts/nfsmw_gameplay.asi
cp vr/bin/nfsmw_vr_host.exe vr/bin/nfsmw_crashdump.exe ffb/build/ffbtool.exe dist/asi-plugins/
for ini in vr/nfsmw_vr*.ini ffb/nfsmw_ffb.ini gameplay/nfsmw_gameplay.ini; do
    cp "$ini" "dist/asi-plugins/scripts/$(basename "$ini").default"
done
cp "$WSFIX/scripts/NFSMostWanted.WidescreenFix.asi" "$WSFIX/scripts/NFSMostWanted.WidescreenFix.tpk" dist/asi-plugins/scripts/
cp release/NFSMostWanted.WidescreenFix.ini dist/asi-plugins/scripts/NFSMostWanted.WidescreenFix.ini.default
cp release/HOW-TO-INSTALL.txt CHANGELOG.md release/README.txt release/FIXES.md release/EXTRA-OPTIONS.md release/Install-ExtraOptions.ps1 \
   release/NFSMWExtraOptionsSettings.ini gameplay/TUNING.md \
   release/LICENSE-asi-loader.txt release/LICENSE-widescreen-fix.txt LICENSE dist/asi-plugins/
cp gameplay/third_party/imgui/LICENSE.txt dist/asi-plugins/LICENSE-imgui.txt
cp -a drivermod dist/asi-plugins/

# 2. Standalone proxy DLLs pack (copy directly next to speed.exe without ASI loader)
cp vr/bin/d3d9.dll dist/standalone-dlls/d3d9.dll
cp ffb/build/dinput8.dll dist/standalone-dlls/dinput8.dll
cp gameplay/build/dsound.dll dist/standalone-dlls/dsound.dll
cp vr/bin/nfsmw_vr_host.exe vr/bin/nfsmw_crashdump.exe ffb/build/ffbtool.exe dist/standalone-dlls/
for ini in vr/nfsmw_vr*.ini ffb/nfsmw_ffb.ini gameplay/nfsmw_gameplay.ini; do
    cp "$ini" "dist/standalone-dlls/$(basename "$ini")"
done
cp release/HOW-TO-INSTALL.txt CHANGELOG.md release/README.txt release/FIXES.md release/EXTRA-OPTIONS.md release/Install-ExtraOptions.ps1 \
   release/NFSMWExtraOptionsSettings.ini gameplay/TUNING.md LICENSE dist/standalone-dlls/
cp gameplay/third_party/imgui/LICENSE.txt dist/standalone-dlls/LICENSE-imgui.txt
cp -a drivermod dist/standalone-dlls/
for dest in dist/asi-plugins dist/standalone-dlls; do
    for required in Install-ExtraOptions.ps1 EXTRA-OPTIONS.md \
        extras/ExtraOptions/scripts/NFSMWExtraOptions.asi \
        extras/ExtraOptions/scripts/NFSMWExtraOptionsSettings.ini \
        extras/ExtraOptions/README-upstream.txt \
        extras/ExtraOptions/LICENSE-extra-options.txt drivermod/README.txt; do
        [ -f "$dest/$required" ] || { echo "missing package file: $dest/$required" >&2; exit 1; }
    done
    compgen -G "$dest/extras/ExtraOptions/NFSMWExOpts-source-*.zip" >/dev/null || {
        echo "missing Extra Options source archive: $dest" >&2; exit 1;
    }
done
for required in NFSMostWanted.WidescreenFix.asi NFSMostWanted.WidescreenFix.tpk NFSMostWanted.WidescreenFix.ini.default; do
    [ -f "dist/asi-plugins/scripts/$required" ] || { echo "missing package file: dist/asi-plugins/scripts/$required" >&2; exit 1; }
done

# 3. Zip archives
(cd dist/asi-plugins && zip -qr "../nfsmw-merged-$VERSION-asi-plugins.zip" .)
(cd dist/standalone-dlls && zip -qr "../nfsmw-merged-$VERSION-standalone-dlls.zip" .)

echo "=== Packaged ready-made files in dist/ ==="
ls -lh dist/
ls -lh dist/asi-plugins/ dist/asi-plugins/scripts/
ls -lh dist/standalone-dlls/
