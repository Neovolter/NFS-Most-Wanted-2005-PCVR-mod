#!/usr/bin/env bash
# Builds all binaries and packages both ASI-plugin and Standalone-DLL distributions into dist/.
# Usage: ./package_linux.sh path/to/Ultimate-ASI-Loader/dinput8.dll
set -euo pipefail
cd "$(dirname "$0")"
LOADER="${1:-}"
[ -f "$LOADER" ] || { echo "usage: ./package_linux.sh path/to/Ultimate-ASI-Loader/dinput8.dll" >&2; exit 1; }

./build_linux.sh

rm -rf dist
mkdir -p dist/asi-plugins/scripts dist/standalone-dlls/scripts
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
cp release/NFSMostWanted.WidescreenFix.ini dist/asi-plugins/scripts/NFSMostWanted.WidescreenFix.ini.default
cp release/HOW-TO-INSTALL.txt release/README.txt release/FIXES.md release/EXTRA-OPTIONS.md release/Install-ExtraOptions.ps1 \
   release/NFSMWExtraOptionsSettings.ini gameplay/TUNING.md \
   release/LICENSE-asi-loader.txt release/LICENSE-widescreen-fix.txt LICENSE dist/asi-plugins/
cp gameplay/third_party/imgui/LICENSE.txt dist/asi-plugins/LICENSE-imgui.txt
cp -a drivermod dist/asi-plugins/

# 2. Standalone proxy DLLs pack (copy directly next to speed.exe without ASI loader)
cp vr/bin/d3d9.dll dist/standalone-dlls/d3d9.dll
cp "$LOADER" dist/standalone-dlls/dinput8.dll
cp ffb/build/dinput8.dll dist/standalone-dlls/scripts/nfsmw_ffb.asi
cp gameplay/build/dsound.dll dist/standalone-dlls/dsound.dll
cp vr/bin/nfsmw_vr_host.exe vr/bin/nfsmw_crashdump.exe ffb/build/ffbtool.exe dist/standalone-dlls/
for ini in vr/nfsmw_vr*.ini ffb/nfsmw_ffb.ini gameplay/nfsmw_gameplay.ini; do
    cp "$ini" "dist/standalone-dlls/$(basename "$ini")"
done
cp release/HOW-TO-INSTALL.txt release/README.txt release/FIXES.md release/EXTRA-OPTIONS.md release/Install-ExtraOptions.ps1 \
   release/NFSMWExtraOptionsSettings.ini gameplay/TUNING.md \
   release/LICENSE-asi-loader.txt LICENSE dist/standalone-dlls/
cp gameplay/third_party/imgui/LICENSE.txt dist/standalone-dlls/LICENSE-imgui.txt
cp -a drivermod dist/standalone-dlls/
for dest in dist/asi-plugins dist/standalone-dlls; do
    for required in Install-ExtraOptions.ps1 EXTRA-OPTIONS.md \
        dinput8.dll scripts/nfsmw_ffb.asi LICENSE-asi-loader.txt \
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

# 3. Zip archives
(cd dist/asi-plugins && zip -qr ../nfsmw-merged-v0.31-asi-plugins.zip .)
(cd dist/standalone-dlls && zip -qr ../nfsmw-merged-v0.31-standalone-dlls.zip .)

echo "=== Packaged ready-made files in dist/ ==="
ls -lh dist/
ls -lh dist/asi-plugins/ dist/asi-plugins/scripts/
ls -lh dist/standalone-dlls/
