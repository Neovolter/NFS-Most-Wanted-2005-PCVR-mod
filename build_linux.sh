#!/usr/bin/env bash
# Cross-compiles all Windows x86 and x64 binaries from Linux using MinGW-w64.
set -euo pipefail
cd "$(dirname "$0")"

# The release this build comes from, shown in F4 and the logs: MOD_VERSION if set (package_linux.sh
# passes its version), otherwise git describe (a tag, commits past it, -dirty), as build.sh does.
if [ -z "${MOD_VERSION:-}" ]; then
    git -c core.autocrlf=true update-index -q --refresh >/dev/null 2>&1 || true
    MOD_VERSION=$(git -c core.autocrlf=true describe --tags --always --dirty 2>/dev/null || echo dev)
fi
VERSION="$MOD_VERSION"
MINGW32="i686-w64-mingw32-g++-posix"
MINGW64="x86_64-w64-mingw32-g++-posix"

mkdir -p ffb/build gameplay/build/imgui vr/bin vr/obj/x64

echo "=== Building FFB (dinput8.dll, ffbtool.exe) ==="
"$MINGW32" -DMOD_VERSION="\"$VERSION\"" -std=c++17 -O2 -Wall -Wno-unused-function \
    -Wno-delete-non-virtual-dtor -Wno-stringop-truncation -Wno-sign-compare \
    -march=i686 -mfpmath=387 -shared -static -static-libgcc -static-libstdc++ \
    -o ffb/build/dinput8.dll \
    ffb/src/dllmain.cpp ffb/src/common.cpp ffb/src/dinput_wrap.cpp \
    ffb/src/ffb_engine.cpp ffb/src/ffb_model.cpp ffb/src/ffb_effects.cpp \
    ffb/src/ffb_device.cpp ffb/src/telemetry.cpp \
    ffb/src/dinput8.def -ldxguid -lwinmm -Wl,--enable-stdcall-fixup -Wl,--kill-at -s

"$MINGW32" -std=c++17 -O2 -Wall -static -static-libgcc -static-libstdc++ \
    -o ffb/build/ffbtool.exe ffb/tools/ffbtool.cpp -ldinput8 -ldxguid -s

echo "=== Building Gameplay (dsound.dll) ==="
GP_FLAGS="-std=c++17 -O2 -Wall -Wno-unused-function -march=i686 -static -static-libgcc -static-libstdc++"
GP_IMGUI="-Igameplay/third_party/imgui -DIMGUI_USE_BGRA_PACKED_COLOR -DIMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS -DIMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS -DIMGUI_DISABLE_DEMO_WINDOWS -DIMGUI_DISABLE_DEBUG_TOOLS"
for f in imgui imgui_draw imgui_tables imgui_widgets; do
    if [ ! -f "gameplay/build/imgui/$f.o" ] || [ "gameplay/third_party/imgui/$f.cpp" -nt "gameplay/build/imgui/$f.o" ]; then
        "$MINGW32" $GP_FLAGS $GP_IMGUI -c -o "gameplay/build/imgui/$f.o" "gameplay/third_party/imgui/$f.cpp"
    fi
done

"$MINGW32" $GP_FLAGS $GP_IMGUI -DMOD_VERSION="\"$VERSION\"" -shared \
    -o gameplay/build/dsound.dll \
    gameplay/src/dllmain.cpp gameplay/src/common.cpp gameplay/src/devices.cpp \
    gameplay/src/input.cpp gameplay/src/game.cpp gameplay/src/hud.cpp \
    gameplay/src/physics.cpp gameplay/src/cars.cpp gameplay/src/vfx.cpp \
    gameplay/src/traffic.cpp gameplay/src/ui.cpp gameplay/src/draw2d.cpp \
    gameplay/src/telemetry.cpp gameplay/src/controls.cpp gameplay/src/flow.cpp \
    gameplay/src/inisave.cpp gameplay/src/iconpack.cpp \
    gameplay/build/imgui/imgui.o gameplay/build/imgui/imgui_draw.o \
    gameplay/build/imgui/imgui_tables.o gameplay/build/imgui/imgui_widgets.o \
    gameplay/src/dsound.def -ldxguid -lwinmm -lgdi32 -lpsapi -Wl,--enable-stdcall-fixup -Wl,--kill-at -s

echo "=== Building VR (d3d9.dll, nfsmw_crashdump.exe, nfsmw_vr_host.exe) ==="
VR_CFLAGS="-O2 -std=c++17 -Wall -Wno-unused-function -Wno-unknown-pragmas -DNDEBUG -D_CRT_SECURE_NO_WARNINGS -Ivr/third_party/openxr/include -DMOD_VERSION=\"$VERSION\" -static -static-libgcc -static-libstdc++"
for f in common xr game d3d9proxy spectator cockpit crash crash_helper frametrace hud_probe; do
    "$MINGW32" -c $VR_CFLAGS -march=i686 -o "vr/obj/$f.o" "vr/src/$f.cpp"
done

"$MINGW32" -shared -static -static-libgcc -static-libstdc++ -o vr/bin/d3d9.dll \
    vr/obj/common.o vr/obj/xr.o vr/obj/game.o vr/obj/d3d9proxy.o \
    vr/obj/spectator.o vr/obj/cockpit.o vr/obj/crash.o vr/obj/frametrace.o vr/obj/hud_probe.o \
    vr/src/d3d9.def -ld3d11 -ldxgi -luser32 -ladvapi32 -Wl,--enable-stdcall-fixup -Wl,--kill-at -s

"$MINGW32" -mwindows -static -static-libgcc -static-libstdc++ -o vr/bin/nfsmw_crashdump.exe \
    vr/obj/common.o vr/obj/crash_helper.o -ldbghelp -lpsapi -luser32 -s

for f in common xr xr_host; do
    "$MINGW64" -c $VR_CFLAGS -DNFSMW_XR_HOST -o "vr/obj/x64/$f.o" "vr/src/$f.cpp"
done

"$MINGW64" -mwindows -static -static-libgcc -static-libstdc++ -o vr/bin/nfsmw_vr_host.exe \
    vr/obj/x64/common.o vr/obj/x64/xr.o vr/obj/x64/xr_host.o \
    -ld3d11 -ldxgi -luser32 -ladvapi32 -s

echo "=== All 6 binaries built successfully ==="
ls -lh ffb/build/dinput8.dll ffb/build/ffbtool.exe gameplay/build/dsound.dll vr/bin/d3d9.dll vr/bin/nfsmw_crashdump.exe vr/bin/nfsmw_vr_host.exe
