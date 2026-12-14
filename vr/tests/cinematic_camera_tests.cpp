#include "../src/game.cpp"
#include <stdlib.h>

Config g_cfg;
volatile uint8_t gameAddressPadding[0x990000];
static bool xrAvailable;
static int failures;
static int totaledCalls, jumpCalls, playCalls, actionCalls, selectCalls, nisCalls, directorCalls;
static const char* lastAction;
static uint8_t* testDirectors[4];

#define CHECK(condition, message) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, message); ++failures; } } while (0)

bool Xr_Available() { return xrAvailable; }
void Log(const char*, ...) {}
void D3D_ProfUpdateDone() {}
double D3D_ProfNow() { return 0.0; }
void D3D_ProfAdd(int, double) {}
void D3D_CaptureEye(int) {}
bool D3D_EnsureXr() { return false; }
void D3D_BeginEyes() {}
void D3D_EyePassBegin(int) {}
void D3D_EyeRenderProfile(int, double) {}
void D3D_ResetForNextEye() {}
void* D3D_TextureOfSurface(void*) { return nullptr; }
void D3D_BeginWheelEye(bool, const float*, const float*, const float*) {}
void D3D_EndWheelEye() {}
void D3D_HideTextures(void*, void*, void*) {}
void D3D_BeginMirrorEye(const float*, const float*) {}
void D3D_EndMirrorEye(void*) {}
void D3D_BeginDashEye(bool, const float*, const float*) {}
void D3D_EndDashEye() {}
void D3D_BeginHudPhase() {}
void D3D_EndFlatDash() {}
void D3D_DropDraws(bool) {}
void Xr_RecommendedSize(int*, int*) {}
bool Xr_BeginFrame() { return false; }
const EyeView& Xr_Eye(int) { static EyeView eye{}; return eye; }
bool Cockpit_ApplySeat(M4&) { return false; }
void Cockpit_EndFrame() {}
void Cockpit_BeginEye() {}
bool Cockpit_IsPlayerCarMatrix(const void*) { return false; }
int Cockpit_PlayerCarMatrices() { return 0; }
void Cockpit_SetGaze(const float*, const float*) {}
void Cockpit_EndEye() {}

static void __cdecl CaptureTotaled(void*) { ++totaledCalls; }
static bool __cdecl CaptureJump() { ++jumpCalls; return true; }
static void __fastcall CapturePlay(void*, void*, const char*, const char*) { ++playCalls; }
static void __cdecl CaptureAction(int, const char* action) { ++actionCalls; lastAction = action; }
static void __fastcall CaptureSelect(void*, void*) { ++selectCalls; }
static void __fastcall CaptureNis(void*, void*) { ++nisCalls; At<float>((void*)kMomentNisTime, 0) += 1.0f; }
static void* __fastcall CaptureKey(ActionKey* key, void*, const char* text) {
    key->string = text;
    return key;
}
static void __fastcall CaptureDirector(void*, void*, ActionKey key) { ++directorCalls; lastAction = key.string; }

static void Stub(uintptr_t address, const void* function) {
    DWORD old;
    CHECK(VirtualProtect((void*)address, 5, PAGE_EXECUTE_READWRITE, &old) != 0,
          "make synthetic camera function executable");
    uint8_t* code = (uint8_t*)address;
    code[0] = 0xE9;
    *(int32_t*)(code + 1) = (int32_t)((uintptr_t)function - address - 5);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
}

static void ResetCalls() {
    totaledCalls = jumpCalls = playCalls = actionCalls = selectCalls = nisCalls = directorCalls = 0;
    lastAction = nullptr;
    s_iceSkipped = false;
    s_totaledCamera = false;
    *(void**)kNisInstance = nullptr;
    *(uint8_t***)kDirectorList = testDirectors;
    *(int*)kDirectorCount = 0;
    At<float>((void*)kMomentNisTime, 0) = 10.0f;
}

static void TestDisabledInVr() {
    ResetCalls();
    xrAvailable = true;
    g_cfg.cinematicCameras = 0.0f;
    uint8_t director[0x300] = {};
    At<int>(director, kDirectorView) = 1;
    At<float>(director, kDirectorTrackCopTimer) = 2.0f;
    At<float>(director, kDirectorSlowdown) = 1.0f;
    hkTotaledCam(nullptr);
    CHECK(totaledCalls == 0, "disabled totaled camera stays in first person");
    CHECK(!hkJumpCamsOn() && jumpCalls == 0, "disabled pursuit/jump option is off");
    hkPlayIce(nullptr, nullptr, "moment", "track");
    hkIceAction(1, "CDActionIce");
    CHECK(playCalls == 0 && actionCalls == 0 && s_iceSkipped, "disabled ICE cinematic is skipped");
    hkTriggerMomentNis(nullptr, nullptr);
    CHECK(nisCalls == 1 && At<float>((void*)kMomentNisTime, 0) == 10.0f,
          "disabled pursuit-breaker NIS timestamp is restored");
    ActionKey ice = {};
    ice.string = "CDActionIce";
    hkDirectorSetAction(director, nullptr, ice);
    CHECK(directorCalls == 1 && lastAction && strcmp(lastAction, "CDActionDrive") == 0,
          "disabled director action is replaced with driving camera");
    hkSelectAction(director, nullptr);
    CHECK(selectCalls == 1 && At<float>(director, kDirectorTrackCopTimer) == 0.0f,
          "disabled pursuit-breaker track-cop timer is cleared");
}

static void TestEnabledInVr() {
    ResetCalls();
    xrAvailable = true;
    g_cfg.cinematicCameras = 1.0f;
    uint8_t director[0x300] = {};
    At<int>(director, kDirectorView) = 1;
    At<float>(director, kDirectorTrackCopTimer) = 2.0f;
    hkTotaledCam(nullptr);
    CHECK(totaledCalls == 1, "enabled totaled camera reaches the game");
    CHECK(hkJumpCamsOn() && jumpCalls == 1, "enabled pursuit/jump option reaches the game");
    hkPlayIce(nullptr, nullptr, "moment", "track");
    hkIceAction(1, "CDActionIce");
    CHECK(playCalls == 1 && actionCalls == 1 && !s_iceSkipped && lastAction &&
          strcmp(lastAction, "CDActionIce") == 0, "enabled ICE cinematic and action reach the game");
    hkTriggerMomentNis(nullptr, nullptr);
    CHECK(nisCalls == 1 && At<float>((void*)kMomentNisTime, 0) == 11.0f,
          "enabled pursuit-breaker NIS timestamp is preserved");
    ActionKey ice = {};
    ice.string = "CDActionIce";
    hkDirectorSetAction(director, nullptr, ice);
    CHECK(directorCalls == 1 && lastAction == ice.string, "enabled director action is unchanged");
    hkSelectAction(director, nullptr);
    CHECK(selectCalls == 1 && At<float>(director, kDirectorTrackCopTimer) == 2.0f,
          "enabled pursuit-breaker track-cop timer is preserved");
}

static void TestOutsideVr() {
    ResetCalls();
    xrAvailable = false;
    g_cfg.cinematicCameras = 0.0f;
    hkTotaledCam(nullptr);
    CHECK(hkJumpCamsOn() && totaledCalls == 1 && jumpCalls == 1,
          "VR setting does not alter flat-screen camera behavior");
    hkPlayIce(nullptr, nullptr, "moment", "track");
    hkIceAction(1, "CDActionIce");
    CHECK(playCalls == 1 && actionCalls == 1 && !s_iceSkipped,
          "flat-screen ICE cinematic is never suppressed");
}

static void TestCinematicState() {
    ResetCalls();
    xrAvailable = true;
    g_cfg.cinematicCameras = 1.0f;
    uint8_t director[0x300] = {};
    At<int>(director, kDirectorView) = 1;
    At<const char*>(director, kDirectorActionName) = (const char*)kActionDriveName;
    CHECK(!Game_CinematicCameraThisFrame(), "empty director list has no cinematic camera");
    testDirectors[0] = director;
    *(int*)kDirectorCount = 1;
    CHECK(!Game_CinematicCameraThisFrame(), "driving action keeps first-person seating");
    At<const char*>(director, kDirectorActionName) = "CDActionDebugCamera";
    CHECK(!Game_CinematicCameraThisFrame(), "debug camera keeps first-person seating");
    At<const char*>(director, kDirectorActionName) = "CDActionTrackCop";
    CHECK(Game_CinematicCameraThisFrame(), "player track-cop action preserves the third-person camera");
    At<int>(director, kDirectorView) = 2;
    CHECK(!Game_CinematicCameraThisFrame(), "another view's cinematic does not replace the player seat");
    At<int>(director, kDirectorView) = 1;
    At<const char*>(director, kDirectorActionName) = (const char*)kActionDriveName;
    *(void**)kNisInstance = director;
    CHECK(Game_CinematicCameraThisFrame(), "active NIS preserves the third-person camera");
    *(void**)kNisInstance = nullptr;
    hkTotaledCam(nullptr);
    CHECK(Game_CinematicCameraThisFrame(), "enabled totaled camera preserves the third-person camera");
    g_cfg.cinematicCameras = 0.0f;
    CHECK(!Game_CinematicCameraThisFrame(), "disabled cinematics never bypass the seat");
    g_cfg.cinematicCameras = 1.0f;
    xrAvailable = false;
    CHECK(!Game_CinematicCameraThisFrame(), "flat-screen rendering is unaffected");
}

int main() {
    static_assert(sizeof(void*) == 4, "test the game's 32-bit layout");
    uintptr_t begin = (uintptr_t)gameAddressPadding;
    uintptr_t end = begin + sizeof(gameAddressPadding);
    CHECK(begin < kStringKeyCtor && end > kNisInstance + sizeof(void*),
          "camera-address fixtures lie within test padding");
    if (begin >= kStringKeyCtor || end <= kNisInstance + sizeof(void*)) return 2;
    strcpy((char*)kActionDriveName, "CDActionDrive");
    Stub(kTotaledCam, (void*)&CaptureTotaled);
    Stub(kJumpCamsOn, (void*)&CaptureJump);
    Stub(kPlayIce, (void*)&CapturePlay);
    Stub(kSetAction, (void*)&CaptureAction);
    Stub(kSelectAction, (void*)&CaptureSelect);
    Stub(kTriggerMomentNis, (void*)&CaptureNis);
    Stub(kStringKeyCtor, (void*)&CaptureKey);
    Stub(kDirectorSetAction, (void*)&CaptureDirector);
    TestDisabledInVr();
    TestEnabledInVr();
    TestOutsideVr();
    TestCinematicState();
    if (failures) fprintf(stderr, "%d cinematic camera checks failed\n", failures);
    else puts("cinematic camera tests passed");
    return failures ? 1 : 0;
}
