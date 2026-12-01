// Focused headless regressions for clutch calibration identity in input.cpp.
#include "../src/common.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/input.cpp"

Config g_cfg;
void Log(const char*, ...) {}
double Now() { return 1.0; }
const char* const kButtonKeys[6] = {"Handbrake", "Nitro", "Speedbreaker", "Reset", "Camera", "Lookback"};
const char* const kSeatKeys[7] = {"Forward", "Back", "Left", "Right", "Up", "Down", "Reset"};

static int g_checks = 0;
static int g_failures = 0;
static void Expect(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

static void ResetCalibration() {
    g_cfg = {};
    s_cal.clear();
    s_clutch.clear();
    s_calGlobalReleased = s_calGlobalPressed = -1;
    s_calGlobalAxisKnown = false;
    std::memset(s_joyWanted, 0, sizeof(s_joyWanted));
}

static void TestGlobalEndpointsAreNotBroadcast() {
    ResetCalibration();
    g_cfg.clutch = "joy0:x,joy1:-rz";
    g_cfg.clutchReleased = 10000;
    g_cfg.clutchPressed = -1;
    ParseAll();
    Expect(s_clutch.size() == 2 && s_cal.size() == 2, "two clutch axes parse");
    Expect(s_cal[0].known && s_cal[0].released == 10000.0f,
           "the configured clutch axis receives the global endpoint pair");
    Expect(!(s_cal[1].known && s_cal[1].released == 10000.0f),
           "the global endpoint pair is not broadcast to a different physical axis");
}

static void TestReplacementDoesNotInheritPositionalCalibration() {
    ResetCalibration();
    g_cfg.clutch = "joy0:x";
    ParseAll();
    s_cal[0] = {true, 20000.0f, 65535.0f};
    g_cfg.clutch = "joy1:x"; // same list position, different physical axis
    ParseAll();
    Expect(!s_cal[0].known, "a replacement axis does not inherit the old axis's calibration");
}

static void TestReorderPreservesPhysicalIdentity() {
    ResetCalibration();
    g_cfg.clutch = "joy0:x,joy1:-rz";
    ParseAll();
    s_cal[0] = {true, 20000.0f, 65535.0f};
    s_cal[1] = {true, 65535.0f, 0.0f};
    g_cfg.clutch = "joy1:-rz,joy0:x";
    ParseAll();
    Expect(s_cal[0].known && s_cal[0].released == 65535.0f && s_cal[0].pressed == 0.0f,
           "reordering keeps joy1's calibration with joy1");
    Expect(s_cal[1].known && s_cal[1].released == 20000.0f && s_cal[1].pressed == 65535.0f,
           "reordering keeps joy0's calibration with joy0");
}

static void TestCapturedAppendKeepsExistingCalibration() {
    ResetCalibration();
    g_cfg.clutch = "joy0:x";
    ParseAll();
    s_cal[0] = {true, 20000.0f, 65535.0f};
    // The UI appends the captured axis and then updates the global rest endpoint.
    g_cfg.clutch = "joy0:x,joy1:-rz";
    g_cfg.clutchReleased = 10000;
    g_cfg.clutchPressed = -1;
    ParseAll();
    Expect(s_cal[0].known && s_cal[0].released == 20000.0f,
           "capturing another clutch axis preserves the existing axis calibration");
    Expect(s_cal[1].known && s_cal[1].released == 10000.0f,
           "the newly captured axis receives the new global endpoint pair");
}

int main() {
    TestGlobalEndpointsAreNotBroadcast();
    TestReplacementDoesNotInheritPositionalCalibration();
    TestReorderPreservesPhysicalIdentity();
    TestCapturedAppendKeepsExistingCalibration();
    std::printf("input clutch calibration: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
