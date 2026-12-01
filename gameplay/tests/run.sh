#!/bin/sh
set -e
cd "$(dirname "$0")/.."
export PATH=/c/msys64/mingw32/bin:$PATH
mkdir -p build
CXX=${CXX:-g++}
COMMON="-std=c++17 -O2 -Wall -Wno-unused-function -static -ffunction-sections -fdata-sections -Wl,--gc-sections"
$CXX -std=c++17 -O2 -Wall -static -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase \
    -o build/regression_tests.exe tests/regression_tests.cpp -ldxguid -lwinmm
build/regression_tests.exe
$CXX $COMMON -o build/physics_profiles.exe tests/physics_profiles.cpp -lwinmm
build/physics_profiles.exe
$CXX $COMMON -o build/devices_parse_tests.exe tests/devices_parse_tests.cpp -ldxguid -ldinput8 -lwinmm
build/devices_parse_tests.exe
$CXX $COMMON -o build/config_parse_tests.exe tests/config_parse_tests.cpp
build/config_parse_tests.exe
$CXX $COMMON -o build/iconpack_tests.exe tests/iconpack_tests.cpp
build/iconpack_tests.exe
$CXX $COMMON -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase \
    -o build/hud_lifetime_tests.exe tests/hud_lifetime_tests.cpp
build/hud_lifetime_tests.exe
$CXX $COMMON -o build/input_calibration_tests.exe tests/input_calibration_tests.cpp src/devices.cpp -ldxguid -ldinput8 -lwinmm
build/input_calibration_tests.exe
$CXX $COMMON -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase \
    -o build/input_block_ownership_tests.exe tests/input_block_ownership_tests.cpp -lwinmm
build/input_block_ownership_tests.exe
$CXX $COMMON -o build/controls_calibration_tests.exe tests/controls_calibration_tests.cpp -lwinmm
build/controls_calibration_tests.exe
$CXX $COMMON -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase \
    -o build/flow_go_tests.exe tests/flow_go_tests.cpp -lwinmm
build/flow_go_tests.exe
$CXX $COMMON -Wno-array-bounds -Ithird_party/imgui -o build/ui_lifecycle_tests.exe tests/ui_lifecycle_tests.cpp \
    third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp \
    third_party/imgui/imgui_tables.cpp third_party/imgui/imgui_widgets.cpp \
    -lopengl32 -ldxguid -lwinmm
build/ui_lifecycle_tests.exe
