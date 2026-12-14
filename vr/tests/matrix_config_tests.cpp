// Focused regressions for invalid numeric VR configuration reaching camera matrices.
#include "../src/common.cpp"
#include "../src/game.cpp"
#include <assert.h>
#include <limits>
#include <stdio.h>
#include <string.h>

volatile uint8_t gameAddressPadding[0x600000];
bool D3D_EnsureXr() { return false; }
void D3D_BeginEyes() {}
void D3D_EyePassBegin(int) {}
void D3D_EyeRenderProfile(int, double) {}
void D3D_ResetForNextEye() {}
void D3D_CaptureEye(int) {}
void D3D_BeginHudPhase() {}
void D3D_EndFlatDash() {}
void D3D_DropDraws(bool) {}
void D3D_ProfUpdateDone() {}
bool Xr_Available() { return false; }
bool Xr_BeginFrame() { return false; }
void Xr_RecommendedSize(int* w, int* h) { *w = *h = 0; }
const EyeView& Xr_Eye(int) { static EyeView e; return e; }
bool Cockpit_ApplySeat(M4&) { return false; }
void Cockpit_EndFrame() {}
void Cockpit_BeginEye() {}
bool Cockpit_IsPlayerCarMatrix(const void*) { return false; }
int Cockpit_PlayerCarMatrices() { return 0; }
void Cockpit_SetGaze(const float*, const float*) {}
void Cockpit_EndEye() {}
void D3D_BeginMirrorEye(const float*, const float*) {}
void D3D_AddMirror(void*, const float*, int, const float*, int, float) {}
void D3D_RegisterMirrorGlass(void*, int, int, const float*, const uint16_t*, int) {}
void D3D_SetGlassCorners(void*, int, const float*, float, bool) {}
void D3D_AddMirrorGlassPart(void*, int, const float*, const uint16_t*, int) {}
void D3D_EndMirrorEye(void*) {}
void D3D_BeginWheelEye(bool, const float*, const float*, const float*) {}
void D3D_EndWheelEye() {}
void D3D_EndDashEye() {}
void D3D_BeginDashEye(bool, const float*, const float*) {}
double D3D_ProfNow() { return 0; }
void D3D_ProfAdd(int, double) {}
void D3D_HideTextures(void*, void*, void*) {}
void* D3D_TextureOfSurface(void*) { return nullptr; }

static int s_failures;
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); ++s_failures; \
} } while (0)

static char s_ini[MAX_PATH];

static void TestReadFloat() {
    char temp[MAX_PATH];
    CHECK(GetTempPathA(sizeof(temp), temp) != 0);
    CHECK(GetTempFileNameA(temp, "vrmat", 0, s_ini) != 0);
    CHECK(WritePrivateProfileStringA("VR", "Valid", "1.25", s_ini));
    CHECK(ReadFloat(s_ini, "Valid", 9.0f) == 1.25f);
    const char* const invalid[] = {"", " ", "junk", "nan", "inf", "-inf", "1e999",
                                   "1.25junk", "1.25 9", "1e-999", "3.4028236e38"};
    for (const char* value : invalid) {
        CHECK(WritePrivateProfileStringA("VR", "Number", value, s_ini));
        float got = ReadFloat(s_ini, "Number", 7.5f);
        CHECK(got == 7.5f);
    }
    CHECK(WritePrivateProfileStringA("VR", "Number", " \t1.25 \t", s_ini));
    CHECK(ReadFloat(s_ini, "Number", 7.5f) == 1.25f);
    // NaN is an intentional dashboard default, not a numeric configuration value to reject.
    float automatic = ReadFloat(s_ini, "Missing", NAN);
    if (!isnan(automatic)) fprintf(stderr, "automatic layout default parsed as %g\n", automatic);
    CHECK(isnan(automatic));
}

static M4 Perspective(float cotX, float cotY, float n, float f) {
    M4 p = {};
    p.m[0][0] = cotX; p.m[1][1] = cotY;
    p.m[2][2] = f / (f - n); p.m[2][3] = 1.0f; p.m[3][2] = -n * f / (f - n);
    return p;
}

static bool Finite(const M4& m) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            if (!std::isfinite(m.m[i][j])) return false;
    return true;
}

static void TestCarDepthVariant() {
    M4 p = Perspective(1.2f, 1.1f, 0.3f, 3000.0f);
    g_cfg = Config();
    CHECK(ValidCarNearZ(0.09f));
    CHECK(ValidCarNearZ(std::nextafter(kCarFarZ, 0.0f)));
    const float invalidNear[] = {0.0f, -1.0f, kCarFarZ, NAN, INFINITY};
    for (float nearZ : invalidNear) CHECK(!ValidCarNearZ(nearZ));
    g_cfg.nearZ = kCarFarZ;
    CHECK(!SplitPlayerDepth(nullptr)); // rejected before touching a view or dividing by f - n
    g_cfg.nearZ = 0.09f;
    M4 expected = p;
    float n = g_cfg.nearZ, f = kCarFarZ;
    float A = f / (f - n), B = -n * f / (f - n);
    for (int i = 0; i < 4; i++) expected.m[i][2] = kCarDepth * (A * p.m[i][3] + (i == 3 ? B : 0.0f));
    M4 got = CarDepthVariant(p);
    CHECK(memcmp(&expected, &got, sizeof(M4)) == 0); // valid math is unchanged

    const float invalid[] = {kCarFarZ, NAN, INFINITY};
    for (float nearZ : invalid) {
        g_cfg.nearZ = nearZ;
        M4 got = CarDepthVariant(p);
        CHECK(Finite(got));
        CHECK(memcmp(&got, &p, sizeof(M4)) == 0); // no fabricated singular car projection
    }
    g_cfg = Config();
}

static void TestCameraMatrixRange() {
    g_cfg = Config();
    uint8_t saved[kCameraParamsSize] = {}, cam[kCameraParamsSize] = {};
    M4 identity = {};
    for (int i = 0; i < 4; i++) identity.m[i][i] = 1.0f;
    memcpy(saved + kCamMatrix, &identity, sizeof(identity));
    At<float>(saved, kCamTargetDistance) = 1.0f;
    EyeView eye = {};
    eye.relOrientation = {0, 0, 0, 1};
    eye.relPosition = {2, 0, 0};
    g_cfg.worldScale = std::numeric_limits<float>::max();
    ApplyEyeToCamera(cam, saved, eye);
    M4 got;
    memcpy(&got, cam + kCamMatrix, sizeof(got));
    CHECK(Finite(got));
    CHECK(memcmp(&got, &identity, sizeof(got)) == 0);
    for (int i = 0; i < 3; i++) {
        CHECK(std::isfinite(At<float>(cam, kCamPosition + i * sizeof(float))));
        CHECK(std::isfinite(At<float>(cam, kCamDirection + i * sizeof(float))));
        CHECK(std::isfinite(At<float>(cam, kCamTarget + i * sizeof(float))));
    }
    g_cfg = Config();
}

static void* s_testCam;
static uint16_t s_lastFov;
static int s_lastWidth, s_lastHeight;
static M4 s_lastProjection;
static int s_setupCalls;

static void __fastcall FakeViewSetup(void* platInfo, void*, void* view, uint32_t nearArg,
                                     uint32_t, uint32_t, uint32_t) {
    ++s_setupCalls;
    s_lastFov = At<uint16_t>(s_testCam, kCamFov);
    void* rt = At<void*>(view, kViewRenderTarget);
    s_lastWidth = At<int>(rt, kRtWidth);
    s_lastHeight = At<int>(rt, kRtHeight);
    int index = At<int>(view, kViewId);
    bool scaled = index == 1 || index == 2 || index == 4 || index == 5;
    float scale = scaled ? *(float*)kPlayerAspectScale : 1.0f;
    float half = (s_lastFov / 65536.0f * kTwoPi) * 0.5f;
    float cotX = 1.0f / tanf(half);
    float cotY = cotX * (s_lastWidth / (float)s_lastHeight) / scale;
    float n;
    memcpy(&n, &nearArg, sizeof(n));
    s_lastProjection = Perspective(cotX, cotY, n, 3000.0f);
    memcpy((uint8_t*)platInfo + kPlatProjection, &s_lastProjection, sizeof(s_lastProjection));
}

static void SetupTestView(void* view, void* plat, void* cam, void* rt, float tanX, float tanY) {
    memset(view, 0, 0x80);
    memset(plat, 0, 0x140);
    memset(cam, 0, kCameraParamsSize);
    memset(rt, 0, 0x20);
    At<void*>(view, kViewPlatInfo) = plat;
    At<int>(view, kViewId) = 1;
    At<void*>(view, kViewRenderTarget) = rt;
    At<int>(rt, kRtWidth) = 1280;
    At<int>(rt, kRtHeight) = 720;
    s_testCam = cam;
    s_setupCalls = s_lastWidth = s_lastHeight = 0;
    s_lastFov = 0;
    uint32_t args[4] = {};
    SetupViewFov(view, 1, cam, tanX, tanY, args);
}

static void TestFovBoundary() {
    CHECK(ValidFovTangents(1.0f, 0.75f));
    CHECK(!ValidFovTangents(0.0f, 0.75f));
    CHECK(!ValidFovTangents(-1.0f, 0.75f));
    CHECK(!ValidFovTangents(NAN, 0.75f));
    CHECK(!ValidFovTangents(1.0f, INFINITY));
    uint8_t view[0x80], plat[0x140], cam[kCameraParamsSize], rt[0x20];
    ViewSetupFn saved = oViewSetup;
    oViewSetup = FakeViewSetup;
    float gameAspect = *(float*)kPlayerAspectScale;
    *(float*)kPlayerAspectScale = 1.15f;

    SetupTestView(view, plat, cam, rt, 1.0f, 0.75f);
    int expectedFov = (int)(2 * atanf(1.0f) / kTwoPi * 65536.0f + 0.5f);
    int expectedHeight = (int)(100000.0f * (atanf(0.75f) / atanf(1.0f)) / 1.15f + 0.5f);
    CHECK(s_setupCalls == 1 && s_lastFov == expectedFov);
    CHECK(s_lastWidth == 100000 && s_lastHeight == expectedHeight);
    CHECK(At<int>(rt, kRtWidth) == 1280 && At<int>(rt, kRtHeight) == 720);
    CHECK(Finite(s_lastProjection));

    const float invalid[] = {0.0f, -1.0f, NAN, INFINITY, -INFINITY};
    for (float tan : invalid) {
        SetupTestView(view, plat, cam, rt, tan, tan * 0.75f);
        CHECK(s_setupCalls == 1);
        CHECK(s_lastFov > 0);
        CHECK(s_lastWidth > 0 && s_lastHeight > 0);
        CHECK(Finite(s_lastProjection));
        CHECK(At<int>(rt, kRtWidth) == 1280 && At<int>(rt, kRtHeight) == 720);
    }
    // A positive tangent can still round the game's 16-bit FOV to zero; one is the smallest
    // quantized angle that keeps 1 / tan(fov / 2) finite.
    float tiny = std::numeric_limits<float>::denorm_min();
    SetupTestView(view, plat, cam, rt, tiny, tiny);
    CHECK(s_lastFov == 1 && s_lastHeight > 0 && Finite(s_lastProjection));

    float huge = std::numeric_limits<float>::max();
    SetupTestView(view, plat, cam, rt, huge, tiny);
    CHECK(s_setupCalls == 1 && s_lastWidth > 0 && s_lastHeight > 0);
    CHECK(s_lastProjection.m[0][0] > 0.0f && s_lastProjection.m[1][1] > 0.0f);
    CHECK(At<int>(rt, kRtWidth) == 1280 && At<int>(rt, kRtHeight) == 720);
    SetupTestView(view, plat, cam, rt, tiny, huge);
    CHECK(s_setupCalls == 1 && s_lastWidth > 0 && s_lastHeight > 0);
    CHECK(s_lastProjection.m[0][0] > 0.0f && s_lastProjection.m[1][1] > 0.0f);
    CHECK(At<int>(rt, kRtWidth) == 1280 && At<int>(rt, kRtHeight) == 720);
    *(float*)kPlayerAspectScale = gameAspect;
    oViewSetup = saved;
}

static uint32_t FloatBits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void TestNearArg() {
    g_cfg = Config();
    s_depthSplit = false;
    s_setupArgs[0] = FloatBits(0.5f);
    g_cfg.nearZ = 0.09f;
    CHECK(NearArg(nullptr) == FloatBits(0.09f));
    g_cfg.nearZ = INFINITY;
    CHECK(NearArg(nullptr) == FloatBits(0.5f));
    g_cfg.nearZ = NAN;
    CHECK(NearArg(nullptr) == FloatBits(0.5f));
    s_depthSplit = true;
    g_cfg.nearZ = 0.09f;
    g_cfg.worldNearZ = INFINITY;
    CHECK(NearArg(nullptr) == FloatBits(0.5f));
    s_depthSplit = false;
    g_cfg = Config();
}

static void TestSimRateTarget() {
    CHECK(SimRateTargetForHeadset(30.0f) == 120);
    CHECK(SimRateTargetForHeadset(40.0f) == 120);
    CHECK(SimRateTargetForHeadset(50.0f) == 100);
    CHECK(SimRateTargetForHeadset(59.94f) == 120);
    CHECK(SimRateTargetForHeadset(60.0f) == 120);
    CHECK(SimRateTargetForHeadset(72.0f) == 72);
    CHECK(SimRateTargetForHeadset(80.0f) == 80);
    CHECK(SimRateTargetForHeadset(90.0f) == 90);
    CHECK(SimRateTargetForHeadset(100.0f) == 100);
    CHECK(SimRateTargetForHeadset(120.0f) == 120);
    CHECK(SimRateTargetForHeadset(144.0f) == 144);
    CHECK(SimRateTargetForHeadset(240.0f) == 240);
    CHECK(SimRateTargetForHeadset(0.0f) == 0);
    CHECK(SimRateTargetForHeadset(29.0f) == 0);
    CHECK(SimRateTargetForHeadset(501.0f) == 0);
    CHECK(SimRateTargetForHeadset(NAN) == 0);
    CHECK(SimRateTargetForHeadset(INFINITY) == 0);
}

static void TestMirrorMaterialOriginals() {
    uint8_t first[kMatData + sizeof(float) * 30] = {};
    uint8_t second[kMatData + sizeof(float) * 30] = {};
    float* a = (float*)(first + kMatData);
    float* b = (float*)(second + kMatData);
    for (int i = 0; i < 30; i++) a[i] = 0.25f, b[i] = 0.75f;

    MirrorMaterialOriginals originals;
    originals.Capture(first);
    CHECK(originals.have && originals.material == first);
    CHECK(memcmp(originals.values, a, sizeof(originals.values)) == 0);
    a[0] = 1.0f; // the intentional white-material patch
    originals.Capture(first);
    CHECK(originals.values[0] == 0.25f); // still captured once per material object
    originals.Capture(nullptr);
    CHECK(!originals.material && originals.have && originals.captured == first);
    originals.Capture(first);
    CHECK(originals.values[0] == 0.25f); // a temporary missing lookup keeps the originals

    originals.Capture(second);
    CHECK(originals.material == second && originals.have && originals.captured == second);
    CHECK(memcmp(originals.values, b, sizeof(originals.values)) == 0);
    b[0] = 1.0f;
    originals.Capture(nullptr);
    originals.Capture(second);
    CHECK(originals.values[0] == 0.75f);
}

int main() {
    TestReadFloat();
    TestCarDepthVariant();
    TestCameraMatrixRange();
    TestFovBoundary();
    TestNearArg();
    TestSimRateTarget();
    TestMirrorMaterialOriginals();
    DeleteFileA(s_ini);
    if (s_failures) {
        fprintf(stderr, "%d matrix/config regression(s) failed\n", s_failures);
        return 1;
    }
    puts("Matrix/config regression tests passed");
    return 0;
}
