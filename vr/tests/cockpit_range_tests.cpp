// Focused regressions for draw-entry range arithmetic. The game's fixed
// addresses are reserved synthetic memory; no game process is used.
#include "../src/cockpit.cpp"
#include <stdlib.h>

Config g_cfg;
volatile uint8_t gameAddressPadding[0x600000];
void Log(const char*, ...) {}
void ConfigFile(const char*, char* out, bool) { strcpy(out, "missing-cockpit-range-test.ini"); }
void D3D_AddMirror(void*, const float*, int, const float*, int, float) {}
void D3D_RegisterMirrorGlass(void*, int, int, const float*, const uint16_t*, int) {}
void D3D_SetGlassCorners(void*, int, const float*, float, bool) {}
void D3D_AddMirrorGlassPart(void*, int, const float*, const uint16_t*, int) {}
void D3D_RegisterWheelDraw(void*, int) {}
void D3D_AddDash(void*, const float*, const float*, const float*, const float*) {}
void D3D_AddColorTris(void*, const float*, int, uint32_t) {}
void D3D_AddCustomDriver(void*, const float*, const CustomDriver::Controls&) {}
void D3D_DrawOverlay(const float*, int, uint32_t) {}
bool Game_CinematicCameraThisFrame() { return false; }

static int failures;
#define CHECK(condition, message) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, message); ++failures; } } while (0)

static uint8_t* submittedEntry;
static int submitCalls;
static void __cdecl CaptureSubmit(uint8_t* entry, uint32_t, uint32_t, uint32_t, uint32_t,
                                  const float*, uint32_t, uint32_t, uint32_t) {
    submittedEntry = entry;
    ++submitCalls;
}
static void ResetSubmitted() { submittedEntry = nullptr; submitCalls = 0; }

static uint8_t solid[0x100], plat[0x40], modelData[0x10], camera[0x50];
alignas(16) static uint8_t entryStorage[1 + 3 * kEntrySize];
static uint8_t* entries;
static float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
static Driver driver;
static Wheel wheel;
static GlassSplit split;

static void Stub(uintptr_t address, const void* function) {
    DWORD old;
    CHECK(VirtualProtect((void*)address, 5, PAGE_EXECUTE_READWRITE, &old) != 0,
          "make synthetic submit function executable");
    uint8_t* code = (uint8_t*)address;
    code[0] = 0xE9;
    *(int32_t*)(code + 1) = (int32_t)((uintptr_t)function - address - 5);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
}
static SolidInfo& PrepareSolid() {
    memset(solid, 0, sizeof(solid));
    memset(plat, 0, sizeof(plat));
    memset(modelData, 0, sizeof(modelData));
    memset(entryStorage, 0, sizeof(entryStorage));
    entries = entryStorage + 1;
    strcpy((char*)solid + kSolidName, "RANGECAR_BODY_A");
    At<uint8_t*>(solid, kSolidPlat) = plat;
    At<uint8_t*>(modelData, kModelSolid) = solid;
    At<int>(plat, kPlatNumEntries) = 3;
    At<uint8_t*>(plat, kPlatEntries) = entries;
    At<int>(entries, kEntryFirstIndex) = 0;
    At<int>(entries, kEntryTris) = 1;
    At<void*>((void*)kPlayerView, kViewCamera) = camera;
    s_submitModel = modelData;
    s_curConn = nullptr;
    s_curPlayerCar = false;
    s_haveBase = false;
    s_eyeDone.clear();
    g_cfg.hideHead = 0;
    g_cfg.hideArms = 0;
    g_cfg.mirrors = 0;
    SolidInfo& info = s_solids[solid];
    info = SolidInfo{};
    strcpy(info.name, "RANGECAR_BODY_A");
    info.plat = plat;
    info.entries = entries;
    info.hashSeen = s_hashSerial;
    return info;
}

static void TestDriverRange() {
    SolidInfo& info = PrepareSolid();
    driver = Driver{};
    driver.ok = true;
    driver.body = {1}; driver.arms = {0}; driver.heads = {0};
    driver.parts.assign(kDriverPartSlots * kEntrySize, 0);
    info.driver = &driver;
    g_cfg.hideHead = 1;
    uint8_t* result = OnSubmit(modelData, identity, entries);
    CHECK(result == s_driverEntry && result != entries && s_driverParts == 1,
          "valid driver entry still uses split submission");
    result = OnSubmit(modelData, identity, entries + 1);
    CHECK(result == entries + 1, "unaligned driver entry keeps ordinary submission");
    result = OnSubmit(modelData, identity, entries + 3 * kEntrySize);
    CHECK(result == entries + 3 * kEntrySize, "out-of-range driver entry keeps ordinary submission");
}

static void TestWheelRange() {
    SolidInfo& info = PrepareSolid();
    wheel = Wheel{};
    wheel.ok = true;
    wheel.axis[2] = 1;
    wheel.turned = {1, 0, 1}; wheel.kept = {1, 0, 0};
    wheel.parts.assign(6 * kEntrySize, 0);
    info.wheel = &wheel;
    s_curConn = (uint8_t*)1;
    s_curPlayerCar = true;
    g_steeringWheelAngle = 90;
    ResetSubmitted();
    SubmitEntry(entries + 2 * kEntrySize, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == &wheel.parts[5 * kEntrySize],
          "valid sparse wheel entry still uses split submission");
    ResetSubmitted();
    SubmitEntry(entries + 1, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == entries + 1,
          "unaligned wheel entry keeps ordinary submission");
    ResetSubmitted();
    SubmitEntry(entries - 1, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == entries - 1,
          "pre-range wheel entry keeps ordinary submission");
}

static void TestGlassRange() {
    SolidInfo& info = PrepareSolid();
    split = GlassSplit{};
    split.entries = {{0, {1, 0, 0}}, {2, {1, 0, 0}}};
    split.parts.assign(6 * kEntrySize, 0);
    info.split = &split;
    ResetSubmitted();
    SubmitEntry(entries + 2 * kEntrySize, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == &split.parts[3 * kEntrySize],
          "valid sparse glass entry still uses split submission");
    ResetSubmitted();
    SubmitEntry(entries - 1, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == entries - 1,
          "pre-range glass entry keeps ordinary submission");
    ResetSubmitted();
    SubmitEntry(entries + 1, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == entries + 1,
          "unaligned glass entry keeps ordinary submission");
    ResetSubmitted();
    SubmitEntry(entries + 3 * kEntrySize, 0, 0, 0, 0, identity, 0, 0, 0);
    CHECK(submitCalls == 1 && submittedEntry == entries + 3 * kEntrySize,
          "end-of-range glass entry keeps ordinary submission");
}

int main() {
    static_assert(sizeof(void*) == 4, "test the game's 32-bit layout");
    uintptr_t paddingBegin = (uintptr_t)gameAddressPadding;
    uintptr_t paddingEnd = paddingBegin + sizeof(gameAddressPadding);
    CHECK(paddingBegin < kSubmitEntry && paddingEnd > kPlayerView + 0x70,
          "game-address fixtures lie within test padding");
    if (paddingBegin >= kSubmitEntry || paddingEnd <= kPlayerView + 0x70)
        fprintf(stderr, "padding=%p..%p submit=%p player=%p\n", (void*)paddingBegin, (void*)paddingEnd,
                (void*)kSubmitEntry, (void*)kPlayerView);
    Stub(kSubmitEntry, (void*)&CaptureSubmit);
    TestDriverRange();
    TestWheelRange();
    TestGlassRange();
    if (failures) fprintf(stderr, "%d cockpit range checks failed\n", failures);
    else puts("cockpit range tests passed");
    return failures ? 1 : 0;
}
