// Focused headless regressions for GO timestamp ownership in flow.cpp.
#include "../src/common.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

static float g_simTime = 0.0f;
alignas(8) static uint8_t g_race[0x1970] = {};
static bool g_aiControl = false;
static bool g_inputBlocked = false;
static int g_becomeAiCalls = 0;
static int g_becomePlayerCalls = 0;
static int g_releaseOwnerCalls = 0;

static bool __fastcall TestAiControl(void*, void*) { return g_aiControl; }
static void __fastcall TestBecomeAi(void*, void*) { ++g_becomeAiCalls; }
static void __fastcall TestBecomePlayer(void*, void*) { ++g_becomePlayerCalls; g_aiControl = false; }
static void* __fastcall TestCountdownDone(void* msg, void*) { return msg; }
static void __fastcall TestBlockInput(void*, void*, bool block) { g_inputBlocked = block; }
static bool __fastcall TestInputBlocked(void*, void*) { return g_inputBlocked; }
static int __cdecl TestStartRaceTimers(void*) { return 7; }

#define NFSMW_GAMEPLAY_TEST
#include "../src/flow.cpp"
#undef NFSMW_GAMEPLAY_TEST
namespace {
uintptr_t kBecomeAiCar = (uintptr_t)&TestBecomeAi;
uintptr_t kBecomePlayerCar = (uintptr_t)&TestBecomePlayer;
uintptr_t kCountdownDoneMsg = (uintptr_t)&TestCountdownDone;
uintptr_t kSimTime = (uintptr_t)&g_simTime;
uintptr_t kRaceStatus = (uintptr_t)g_race;
}

Config g_cfg;
static InputSnapshot g_snapshot;
void Log(const char*, ...) {}
double Now() { return (double)g_simTime; }
void* Game_PlayerInterface(void* handle) {
    static void* aiVtable[4] = {nullptr, nullptr, nullptr, (void*)&TestAiControl};
    static uint8_t ai[4] = {};
    static void* inputVtable[3] = {nullptr, (void*)&TestBlockInput, (void*)&TestInputBlocked};
    static uint8_t input[4] = {};
    *(void***)ai = aiVtable;
    *(void***)input = inputVtable;
    if (handle == (void*)0x403770) return ai;
    if (handle == (void*)0x403F80) return input;
    return nullptr;
}
// The fixed implementation delegates block release to game.cpp's owner arbiter. This stub records
// the hand-back without releasing a protected block, as the menu/totaled owners require.
void Game_ReleaseRaceInputBlock() { ++g_releaseOwnerCalls; }
InputSnapshot Input_Get() { return g_snapshot; }
float Physics_PlayerSpeed() { return 0.0f; }

static int g_checks = 0;
static int g_failures = 0;
static void Expect(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

static void ResetWorld() {
    g_simTime = 0.0f;
    std::memset(g_race, 0, sizeof(g_race));
    *(uint8_t**)kRaceStatus = g_race;
    *(float*)kSimTime = 0.0f;
    g_aiControl = false;
    g_inputBlocked = false;
    g_becomeAiCalls = g_becomePlayerCalls = g_releaseOwnerCalls = 0;
    g_snapshot = {};
    s_start = {};
    s_startRaceTimers = TestStartRaceTimers;
}

static void NoteGo(float now) {
    g_simTime = now;
    *(float*)kSimTime = now;
    Hook_CountdownDoneMsg((void*)0x1234, nullptr);
}

static void TestPreGoAiClearsPendingGo() {
    ResetWorld();
    s_start.goAt = 5.0f;
    g_simTime = *(float*)kSimTime = 4.0f;
    Hook_BecomeAiCar(nullptr, nullptr);
    Expect(s_start.goAt < 0 && g_becomeAiCalls == 1, "pre-GO AI takeover clears a pending GO");
}

static void TestPostGoAiPreservesGo() {
    ResetWorld();
    NoteGo(10.0f);
    g_simTime = *(float*)kSimTime = 10.0f;
    Hook_BecomeAiCar(nullptr, nullptr);
    Expect(s_start.goAt == 10.0f, "AI takeover at GO does not erase the fresh timestamp");
    g_simTime = *(float*)kSimTime = 10.5f;
    Hook_BecomeAiCar(nullptr, nullptr);
    Expect(s_start.goAt == 10.0f, "repeated post-GO AI activation preserves the GO timestamp");
}

static void TestDuplicateGoActivationIsAsymmetric() {
    ResetWorld();
    NoteGo(10.0f);
    g_simTime = *(float*)kSimTime = 12.0f;
    Hook_StartRaceTimers(nullptr);
    Expect(s_start.goAt == 12.0f, "the last duplicate GO signal wins rather than being deduplicated");
    g_simTime = *(float*)kSimTime = 12.0f;
    Hook_BecomeAiCar(nullptr, nullptr);
    Expect(s_start.goAt == 12.0f, "AI activation at the winning GO time cannot cancel it");
}

static void TestPlayerControlClearsCompletedGo() {
    ResetWorld();
    NoteGo(10.0f);
    s_start.ai = true;
    g_aiControl = false;
    g_simTime = *(float*)kSimTime = 10.0f;
    Flow_PlayerStep();
    Expect(s_start.goAt < 0, "GO is no longer pending once the player has control");
}

static void TestLateAiStillCancelsGo() {
    ResetWorld();
    NoteGo(10.0f);
    g_aiControl = true;
    g_simTime = *(float*)kSimTime = 13.0f;
    Flow_PlayerStep();
    Expect(s_start.goAt < 0, "AI takeover well after GO remains a finished-race transition");
}

static void TestHandBackDelegatesBlockOwnership() {
    ResetWorld();
    g_aiControl = true;
    g_inputBlocked = true;
    HandBackToPlayer(Game_PlayerInterface((void*)0x403770), "test");
    Expect(g_becomePlayerCalls == 1 && !g_aiControl, "hand-back still runs the game's player-car handler");
    Expect(g_releaseOwnerCalls == 1, "hand-back asks the shared owner arbiter to release race input");
    Expect(g_inputBlocked, "hand-back does not blindly clear a protected input block");
}

int main() {
    TestPreGoAiClearsPendingGo();
    TestPostGoAiPreservesGo();
    TestDuplicateGoActivationIsAsymmetric();
    TestPlayerControlClearsCompletedGo();
    TestLateAiStillCancelsGo();
    TestHandBackDelegatesBlockOwnership();
    std::printf("flow GO transitions: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
