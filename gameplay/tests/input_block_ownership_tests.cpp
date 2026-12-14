// Focused headless regressions for the player-input block owners in game.cpp.
// The few fixed addresses reached by these tests are backed by test memory/trampolines.
#include "../src/common.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

static bool g_inputPresent = true;
static bool g_inputBlocked = false;
static int g_blockCalls = 0;
static int g_unblockCalls = 0;
static uint8_t* g_testEngine = nullptr;
static uint8_t g_inputObject[4] = {};

static void* __thiscall TestListFind(void*, void* handle) {
    return handle == (void*)0x403F80 && g_inputPresent ? g_inputObject : nullptr;
}

static void __thiscall TestBlockInput(void*, bool block) {
    g_inputBlocked = block;
    if (block) ++g_blockCalls;
    else ++g_unblockCalls;
}

static bool __thiscall TestInputBlocked(void*) {
    return g_inputBlocked;
}

static void __thiscall TestRepair(void*) {
    if (g_testEngine) *(bool*)(g_testEngine + 0x1A4) = false;
}

alignas(16) static uint8_t g_race[0x1970] = {};
#define NFSMW_GAMEPLAY_TEST
#include "../src/game.cpp"
#undef NFSMW_GAMEPLAY_TEST
namespace {
uintptr_t kIListFind = (uintptr_t)&TestListFind;
uintptr_t kRepair = (uintptr_t)&TestRepair;
uintptr_t kRaceStatus = (uintptr_t)g_race;
}

Config g_cfg;
static InputSnapshot g_snapshot;
static double g_now = 1.0;
void Log(const char*, ...) {}
double Now() { return g_now; }
InputSnapshot Input_Get() { return g_snapshot; }
void Flow_PlayerStep() {}
bool Hud_Message(const char*) { return false; }
float Physics_PlayerSpeed() { return 0.0f; }
float Physics_GasInput() { return 0.0f; }
void Physics_SetCar(const char*) {}
void Physics_Install() {}
void Input_Start() {}
void Hud_Frame() {}
void Hud_Install() {}
void Ui_Frame() {}
void Vfx_Install() {}
void Traffic_Install() {}
void Controls_Install() {}
void Flow_Install() {}
bool Telemetry_Shown() { return false; }
const char* GameDir() { return ""; }

static int g_checks = 0;
static int g_failures = 0;
static void Expect(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

alignas(16) static uint8_t g_engine[0x1B0] = {};
alignas(8) static uint8_t g_owner[8] = {};
static void* g_inputVtable[3] = {
    nullptr, (void*)&TestBlockInput, (void*)&TestInputBlocked
};

static void ResetWorld() {
    std::memset(g_engine, 0, sizeof(g_engine));
    std::memset(g_owner, 0, sizeof(g_owner));
    std::memset(g_race, 0, sizeof(g_race));
    Field<uint8_t*>(g_engine, kER_Owner) = g_owner;
    Field<void*>(g_owner, 4) = (void*)1;
    *(void***)g_inputObject = g_inputVtable;
    *(uint8_t**)kRaceStatus = g_race;
    *(int*)(g_race + 0x1960) = 0;
    g_testEngine = g_engine;
    g_inputPresent = true;
    g_inputBlocked = false;
    g_blockCalls = g_unblockCalls = 0;
    g_snapshot = {};
    g_now = 1.0;
    g_cfg = {};
    s = {};
    s.engine = g_engine;
}

static void TestDuplicateMenuActivation() {
    ResetWorld();
    s.menuOpen = true;
    UpdateMenuBlock(g_engine);
    UpdateMenuBlock(g_engine);
    Expect(g_inputBlocked && g_blockCalls == 1, "duplicate menu activation blocks only once");
    s.menuOpen = false;
    UpdateMenuBlock(g_engine);
    UpdateMenuBlock(g_engine);
    Expect(!g_inputBlocked && g_unblockCalls == 1, "duplicate menu release unblocks only once");
}

static void TestOwnerReassertedAfterExternalRelease() {
    ResetWorld();
    s.menuOpen = true;
    UpdateMenuBlock(g_engine);
    BlockPlayerInput(g_engine, false); // a game/race-flow transition released the shared boolean
    UpdateMenuBlock(g_engine);
    Expect(g_inputBlocked, "an open menu reasserts its block after an external release");
}

static void TestMissingInputDoesNotLeaveStaleOwner() {
    ResetWorld();
    g_inputPresent = false;
    s.menuOpen = true;
    UpdateMenuBlock(g_engine);
    g_inputPresent = true;
    UpdateMenuBlock(g_engine);
    Expect(g_inputBlocked, "a menu block is applied when its input interface becomes available");
}

static void TestOverlappingOwners() {
    ResetWorld();
    s.menuOpen = true;
    UpdateMenuBlock(g_engine);
    BlockPlayerInput(g_engine, false); // reproduce the old stale menu owner
    UpdateMenuBlock(g_engine);
    Field<bool>(g_engine, kER_Blown) = true;
    UpdateTotaled(g_engine);
    UpdateTotaled(g_engine);
    Expect(g_inputBlocked && g_blockCalls == 2, "totaled and menu requests share one effective block");
    Field<bool>(g_engine, kER_Blown) = false;
    UpdateTotaled(g_engine);
    Expect(g_inputBlocked, "totaled recovery does not release a still-open menu's block");
    s.menuOpen = false;
    UpdateMenuBlock(g_engine);
    Expect(!g_inputBlocked, "the last owner releases the shared block once");
}

static void TestDebugRepairKeepsMenuOwner() {
    ResetWorld();
    s.menuOpen = true;
    UpdateMenuBlock(g_engine);
    g_snapshot.repairs = 1;
    PlayerEngineStep(g_engine);
    Expect(g_inputBlocked, "debug repair does not release the menu's input block");
    s.menuOpen = false;
    UpdateMenuBlock(g_engine);
    Expect(!g_inputBlocked, "closing the menu after debug repair releases its block");
}

static void TestDebugRepairReleasesNoOtherOwner() {
    ResetWorld();
    *(bool*)(g_engine + 0x1A4) = true;
    g_inputBlocked = true;
    s.inputBlockClaimed = true;
    g_snapshot.repairs = 1;
    PlayerEngineStep(g_engine);
    Expect(!g_inputBlocked, "debug repair releases a blown/totaled car after repair");
}

static void TestExternalBlockIsNotClaimed() {
    ResetWorld();
    g_inputBlocked = true;
    s.menuOpen = true;
    UpdateMenuBlock(g_engine);
    s.menuOpen = false;
    UpdateMenuBlock(g_engine);
    Expect(g_inputBlocked, "menu close leaves an externally owned block untouched");
}

int main() {
    TestDuplicateMenuActivation();
    TestOwnerReassertedAfterExternalRelease();
    TestMissingInputDoesNotLeaveStaleOwner();
    TestOverlappingOwners();
    TestDebugRepairKeepsMenuOwner();
    TestDebugRepairReleasesNoOtherOwner();
    TestExternalBlockIsNotClaimed();
    std::printf("input block ownership: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
