// Focused headless regressions for pedal deadzone restoration and analog rest release.
#include "../src/common.h"
#include "../src/controls.h"
#include "../src/input.h"
#include "../src/patch.h"
#include "../src/physics.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>

struct TestAction { int id; int port; float value; };
static std::vector<TestAction> g_actions;
static int g_fetchCalls = 0;
static uint32_t g_configVersion = 0;
static float g_deadzoneValue = 0.0f;

static bool __thiscall TestReceiveAction(void*, const void* data) {
    const TestAction& a = *static_cast<const TestAction*>(data);
    g_actions.push_back(a);
    return true;
}

static void __thiscall TestFetchInput(void*) { ++g_fetchCalls; }

#define NFSMW_GAMEPLAY_TEST
#include "../src/controls.cpp"
#undef NFSMW_GAMEPLAY_TEST
namespace {
uintptr_t kReceiveAction = (uintptr_t)&TestReceiveAction;
uintptr_t kPedalDeadzone = (uintptr_t)&g_deadzoneValue;
}

Config g_cfg;
static InputSnapshot g_snapshot;
static double g_now = 1.0;
void Log(const char*, ...) {}
double Now() { return g_now; }
InputSnapshot Input_Get() { return g_snapshot; }
float Physics_TcThrottle() { return 1.0f; }
uint32_t Input_ConfigVersion() { return g_configVersion; }

static int g_checks = 0;
static int g_failures = 0;
static void Expect(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

alignas(16) static uint8_t g_input[0x280] = {};
static void* g_inputVtable[5] = {
    nullptr, nullptr, nullptr, nullptr, (void*)&TestFetchInput
};

static int CountAction(int id, float value) {
    int count = 0;
    for (const TestAction& a : g_actions)
        if (a.id == id && a.value == value) ++count;
    return count;
}

static void ResetControls() {
    std::memset(g_input, 0, sizeof(g_input));
    *(void***)g_input = g_inputVtable;
    *(int*)(g_input + kIP_Queue + kAQ_Port) = 0;
    g_actions.clear();
    g_fetchCalls = 0;
    g_snapshot = {};
    g_now = 1.0;
    g_cfg = {};
    g_deadzoneValue = 0.0f;
    g_steerType = -1;
    s = {};
}

static void TestDeadzoneLifecycle() {
    ResetControls();
    float& deadzone = *(float*)kPedalDeadzone;
    deadzone = 0.5f;
    g_snapshot.pedalBound[0] = true;
    Inject(g_input);
    Expect(deadzone == 0.5f, "an unexpected stock deadzone is left alone");

    deadzone = 0.05f;
    Inject(g_input);
    Expect(deadzone == 0.0f, "a later valid stock deadzone is removed");

    g_snapshot.pedalBound[0] = g_snapshot.pedalBound[1] = false;
    Inject(g_input);
    Expect(std::fabs(deadzone - 0.05f) < 1e-6, "unbinding both pedals restores the saved stock deadzone");

    g_snapshot.pedalBound[0] = true;
    Inject(g_input);
    Expect(deadzone == 0.0f, "rebinding a pedal removes the stock deadzone again");
    deadzone = 0.05f; // the game rewrote it after the first override
    Inject(g_input);
    Expect(deadzone == 0.0f, "a runtime stock deadzone rewrite is overridden again");

    deadzone = 0.0f;
    g_cfg.classicInput = true;
    Hook_DoFetchInput(g_input);
    Expect(std::fabs(deadzone - 0.05f) < 1e-6, "classic input restores the saved stock deadzone");
    Expect(g_fetchCalls == 1, "classic input still calls the game's FetchInput");
}

static void TestUnbindReleasesZeroRest() {
    ResetControls();
    g_snapshot.pedalBound[0] = true;
    g_snapshot.pedal[0] = 0.0f;
    Inject(g_input);
    g_actions.clear();
    g_snapshot.pedalBound[0] = false;
    Inject(g_input);
    Expect(CountAction(A_GAS, 0.0f) == 1, "unbinding sends an explicit rest even if the cached value was zero");
}

static void TestReleaseAllReleasesZeroRest() {
    ResetControls();
    g_snapshot.pedalBound[0] = true;
    g_snapshot.pedal[0] = 0.0f;
    Inject(g_input);
    g_actions.clear();
    ReleaseAll(g_input);
    Expect(CountAction(A_GAS, 0.0f) == 1, "ReleaseAll sends an explicit rest for a bound zero-valued action");
}

static void TestReparseRefreshesAnalogRest() {
    ResetControls();
    g_snapshot.pedalBound[0] = true;
    g_snapshot.pedal[0] = 0.25f;
    Hook_DoFetchInput(g_input); // establish the observed configuration generation
    g_actions.clear();
    ++g_configVersion; // binding/rest configuration was reparsed
    Hook_DoFetchInput(g_input);
    Expect(g_actions.size() == 2 && g_actions[0].id == A_GAS && g_actions[0].value == 0.0f &&
           g_actions[1].id == A_GAS && g_actions[1].value == 0.25f,
           "a binding reparse releases and re-sends the current analog rest/value");
}

int main() {
    TestDeadzoneLifecycle();
    TestUnbindReleasesZeroRest();
    TestReleaseAllReleasesZeroRest();
    TestReparseRefreshesAnalogRest();
    std::printf("controls calibration: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
