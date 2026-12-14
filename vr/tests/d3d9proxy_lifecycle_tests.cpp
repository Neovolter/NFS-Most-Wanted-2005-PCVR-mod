// Focused CPU regressions for the renderer's fence, borrowed caches and VEH.
// Pass --gpu to also exercise HUD state restoration and Reset on a real D3D9Ex device.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <vector>

static int failures;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

static int logCalls;
static void ProxyTestLog(const char*, ...) { ++logCalls; }
static BOOL WINAPI ProxyTestWriteFile(HANDLE, LPCVOID data, DWORD size, LPDWORD written, LPOVERLAPPED);
static void WINAPI ProxyTestOutputDebugStringA(LPCSTR);

#define Log ProxyTestLog
#define WriteFile ProxyTestWriteFile
#define OutputDebugStringA ProxyTestOutputDebugStringA
#define DllMain ProxyTestDllMain
#include "../src/d3d9proxy.cpp"
#undef DllMain
#undef OutputDebugStringA
#undef WriteFile
#undef Log

Config g_cfg;
static bool g_hudComponentsReady;
static IDirect3DTexture9* g_hudComponentTex[DASH_EL_COUNT];
static float g_hudComponentCoverage[DASH_EL_COUNT][4];
static float g_hudCanvasExtra;
static float g_hudCanvasShift[DASH_EL_COUNT];
static IDirect3DTexture9* g_hudRemaining;
static IDirect3DSurface9* g_hudRemainingSurface;
float g_steeringWheelAngle, g_cockpitHandbrake, g_cockpitShiftUp, g_cockpitShiftDown;
float g_seatInput[4];
const char* const kDashElKey[6] = {};
void LogInit(const char*) {}
void LoadConfig() {}
int SimRateTargetForHeadset(float hz) { return (int)hz; }
const char* GameDir() { return ""; }
void ConfigFile(const char*, char* out, bool) { if (out) *out = '\0'; }
bool Game_ValidateHooks() { return true; }
bool Game_InstallHooks() { return true; }
bool Game_MirrorShaderPatchOk() { return true; }
bool Game_StereoThisFrame() { return false; }
void Game_RenderedFov(float* x, float* y) { *x = *y = 1.0f; }
void Game_EndOfFrame() {}
void Game_ToggleLevel() {}
void Game_ToggleStereo() {}
bool Xr_Init(LUID) { return false; }
bool Xr_BeginFrame() { return false; }
float Xr_DisplayHz() { return 60.0f; }
const EyeView& Xr_Eye(int) { static EyeView eye{}; return eye; }
unsigned Xr_PoseEpoch() { return 0; }
bool Xr_SetSharedTextures(void*, void*, void*, int, int) { return false; }
void Xr_EndFrame(LayerMode, float, float, bool) {}
void Xr_Recenter() {}
SpectatorMode Spectator_Mode() { return SpectatorMode::Smooth; }
void Spectator_Reset() {}
void Spectator_Release() {}
void Spectator_CycleMode() {}
float* Spectator_Setting(const char*) { return nullptr; }
bool Spectator_Edit(const char*, float) { return false; }
float Spectator_WindowAspect(int, int) { return 1.0f; }
bool Spectator_ConsumeResize() { return false; }
void Spectator_Draw(IDirect3DDevice9*, const SpectatorFrame&) {}
void Spectator_BlendFullscreen(IDirect3DDevice9*, IDirect3DTexture9*, int, int, IDirect3DSurface9*, bool, float, float) {}
void Cockpit_PerCarDefaults() {}
float* Cockpit_PerCarDefault(const float*) { return nullptr; }
void Cockpit_Install() {}
void Cockpit_Keys() {}
void Crash_Initialize() {}
void Trace_KeyCheck(int, IDirect3DDevice9*) {}
void Trace_EyeBegin(int) {}
void Trace_EyeEnd(int, double, unsigned) {}
void Trace_BeforeGpuWait() {}
void Trace_AfterGpuWait(bool) {}
void Trace_HudProbe() {}
void Trace_Reset() {}
void Trace_Frame(const double*, int, double, double) {}
void HudProbe_Install() {}
void HudProbe_Begin(IDirect3DDevice9*, IDirect3DSurface9*, int, int, bool) {}
void HudProbe_Draw(IDirect3DDevice9*, D3DPRIMITIVETYPE, unsigned, const void*, unsigned) {}
void HudProbe_OtherDraw(IDirect3DDevice9*) {}
void HudProbe_End(IDirect3DDevice9*) {}
void HudProbe_RequestCapture() {}
void HudProbe_Release() {}
IDirect3DTexture9* HudProbe_Texture() { return nullptr; }
bool HudComponents_Ready() { return g_hudComponentsReady; }
IDirect3DTexture9* HudComponents_Texture(int element) {
    return element >= 0 && element < DASH_EL_COUNT ? g_hudComponentTex[element] : nullptr;
}
IDirect3DSurface9* HudComponents_Remaining() { return g_hudRemainingSurface; }
bool HudComponents_Coverage(int element, float* const out) {
    if (element < 0 || element >= DASH_EL_COUNT || !g_hudComponentTex[element]) return false;
    std::memcpy(out, g_hudComponentCoverage[element], sizeof(g_hudComponentCoverage[element]));
    return true;
}
float HudCanvasExtra() { return g_hudCanvasExtra; }
float HudCanvasShift(int element) {
    return element >= 0 && element < DASH_EL_COUNT ? g_hudCanvasShift[element] : 0.0f;
}

static int crashWrites;
static std::string crashText, debugText;
static EXCEPTION_POINTERS* nestedException;
static BOOL WINAPI ProxyTestWriteFile(HANDLE, LPCVOID data, DWORD size, LPDWORD written, LPOVERLAPPED) {
    ++crashWrites;
    crashText.assign((const char*)data, size);
    if (written) *written = size;
    if (nestedException) {
        EXCEPTION_POINTERS* ep = nestedException;
        nestedException = nullptr;
        CHECK(CrashLogger(ep) == EXCEPTION_CONTINUE_SEARCH);
        CHECK(crashWrites == 1); // the nested fault must not append a second line
    }
    return FALSE; // diagnostics failure must not change exception handling
}
static void WINAPI ProxyTestOutputDebugStringA(LPCSTR text) { debugText = text; }

struct FakeQuery : IDirect3DQuery9 {
    ULONG refs = 1;
    int releases = 0, issues = 0, reads = 0;
    HRESULT issueResult = S_OK;
    UINT64 value = 0;
    BOOL bad = FALSE;
    std::vector<HRESULT> results;
    std::vector<DWORD> flags;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ++releases; return --refs; }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9**) override { return E_NOTIMPL; }
    D3DQUERYTYPE STDMETHODCALLTYPE GetType() override { return D3DQUERYTYPE_EVENT; }
    DWORD STDMETHODCALLTYPE GetDataSize() override { return 0; }
    HRESULT STDMETHODCALLTYPE Issue(DWORD) override { ++issues; return issueResult; }
    HRESULT STDMETHODCALLTYPE GetData(void* out, DWORD size, DWORD getFlags) override {
        ++reads;
        flags.push_back(getFlags);
        if (out && size == sizeof(UINT64)) *static_cast<UINT64*>(out) = value;
        if (out && size == sizeof(BOOL)) *static_cast<BOOL*>(out) = bad;
        return reads <= (int)results.size() ? results[reads - 1] : S_OK;
    }
};

struct FakeStateBlock : IDirect3DStateBlock9 {
    ULONG refs = 1;
    int captures = 0, applies = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE Capture() override { ++captures; return S_OK; }
    HRESULT STDMETHODCALLTYPE Apply() override { ++applies; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9**) override { return E_NOTIMPL; }
};

struct FakeQueryDevice : DeviceWrapBase {
    HRESULT createResult = S_OK;
    bool returnNull = false;
    int creates = 0;
    FakeQuery* last = nullptr;
    explicit FakeQueryDevice() : DeviceWrapBase(nullptr) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Present(const RECT*, const RECT*, HWND, const RGNDATA*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateTexture(UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                            IDirect3DTexture9**, HANDLE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                   IDirect3DVolumeTexture9**, HANDLE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                IDirect3DCubeTexture9**, HANDLE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT, DWORD, DWORD, D3DPOOL,
                                                 IDirect3DVertexBuffer9**, HANDLE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                IDirect3DIndexBuffer9**, HANDLE*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD, IDirect3DSurface9*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE, IDirect3DQuery9** out) override {
        ++creates;
        *out = nullptr;
        if (FAILED(createResult)) return createResult;
        if (returnNull) return S_OK;
        last = new FakeQuery;
        *out = last;
        return S_OK;
    }
};

static void ClearFence(FakeQueryDevice& device) {
    ReleaseFence();
    delete device.last;
    device.last = nullptr;
    device.creates = 0;
    device.createResult = S_OK;
    device.returnNull = false;
    s_lastFenceFailure = S_OK;
}

static void TestFence() {
    FakeQueryDevice device;
    logCalls = 0;
    ClearFence(device);

    device.createResult = D3DERR_DEVICELOST;
    CHECK(!WaitForGpu(&device));
    CHECK(s_fence == nullptr && s_lastFenceFailure == D3DERR_DEVICELOST && logCalls == 1);

    device.createResult = S_OK;
    device.returnNull = true;
    CHECK(!WaitForGpu(&device));
    CHECK(s_fence == nullptr && s_lastFenceFailure == E_FAIL);

    device.returnNull = false;
    ClearFence(device);

    CHECK(WaitForGpu(&device));
    FakeQuery* query = device.last;
    CHECK(query && query->issues == 1 && query->reads == 1 && s_fence == query);
    query->issueResult = D3DERR_DEVICELOST;
    CHECK(!WaitForGpu(&device));
    CHECK(query->releases == 1 && s_fence == nullptr && s_lastFenceFailure == D3DERR_DEVICELOST);
    ClearFence(device);

    CHECK(WaitForGpu(&device));
    query = device.last;
    query->reads = 0;
    query->results = {D3DERR_DEVICELOST};
    CHECK(!WaitForGpu(&device));
    CHECK(query->releases == 1 && s_fence == nullptr && s_lastFenceFailure == D3DERR_DEVICELOST);
    ClearFence(device);

    CHECK(WaitForGpu(&device));
    query = device.last;
    query->results = {S_FALSE, S_FALSE, S_OK};
    CHECK(WaitForGpu(&device));
    CHECK(query->reads == 3 && query->releases == 0 && s_fence == query);
    CHECK(std::find(query->flags.begin(), query->flags.end(), D3DGETDATA_FLUSH) != query->flags.end());
    CHECK(s_lastFenceFailure == S_OK);
    ClearFence(device);

    CHECK(WaitForGpu(&device));
    CHECK(s_lastFenceFailure == S_OK);
    ClearFence(device);
    CHECK(!WaitForGpu(nullptr));
    std::puts("fence: creation, Issue, GetData, S_FALSE polling, recovery and release passed");
}

struct FakeSurface : IDirect3DSurface9 {
    ULONG refs = 1;
    IDirect3DTexture9* container = nullptr;
    int lookups = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, const void*, DWORD, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, void*, DWORD*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID) override { return E_NOTIMPL; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_SURFACE; }
    HRESULT STDMETHODCALLTYPE GetContainer(REFIID id, void** out) override {
        ++lookups;
        *out = nullptr;
        if (!container || id != __uuidof(IDirect3DTexture9)) return E_NOINTERFACE;
        container->AddRef();
        *out = container;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT*, const RECT*, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRect() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDC(HDC*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE ReleaseDC(HDC) override { return E_NOTIMPL; }
};

struct FakeTexture : IDirect3DTexture9 {
    ULONG refs = 1;
    D3DFORMAT format = D3DFMT_A8R8G8B8;
    int queries = 0, descriptions = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        ++queries;
        if (id != __uuidof(IUnknown) && id != __uuidof(IDirect3DBaseTexture9) && id != __uuidof(IDirect3DTexture9))
            return E_NOINTERFACE;
        *out = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, const void*, DWORD, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, void*, DWORD*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID) override { return E_NOTIMPL; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_TEXTURE; }
    DWORD STDMETHODCALLTYPE SetLOD(DWORD) override { return 0; }
    DWORD STDMETHODCALLTYPE GetLOD() override { return 0; }
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return 1; }
    HRESULT STDMETHODCALLTYPE SetAutoGenFilterType(D3DTEXTUREFILTERTYPE) override { return E_NOTIMPL; }
    D3DTEXTUREFILTERTYPE STDMETHODCALLTYPE GetAutoGenFilterType() override { return D3DTEXF_NONE; }
    void STDMETHODCALLTYPE GenerateMipSubLevels() override {}
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT, D3DSURFACE_DESC* desc) override {
        ++descriptions;
        *desc = {};
        desc->Format = format;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT, IDirect3DSurface9**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRect(UINT, D3DLOCKED_RECT*, const RECT*, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRect(UINT) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT*) override { return E_NOTIMPL; }
};

static void TestBorrowedCaches() {
    alignas(FakeTexture) unsigned char textureStorage[sizeof(FakeTexture)];
    alignas(FakeSurface) unsigned char surfaceStorage[sizeof(FakeSurface)];
    auto* firstTexture = new (textureStorage) FakeTexture;
    auto* firstSurface = new (surfaceStorage) FakeSurface;
    firstSurface->container = firstTexture;
    CHECK(D3D_TextureOfSurface(firstSurface) == firstTexture);
    CHECK(firstSurface->lookups == 1 && firstTexture->refs == 1);
    firstSurface->~FakeSurface();
    firstTexture->~FakeTexture();

    auto* secondTexture = new (textureStorage) FakeTexture;
    auto* secondSurface = new (surfaceStorage) FakeSurface;
    secondSurface->container = secondTexture;
    CHECK(D3D_TextureOfSurface(secondSurface) == secondTexture);
    CHECK(secondSurface->lookups == 1 && secondTexture->refs == 1);
    CHECK(D3D_TextureOfSurface(nullptr) == nullptr);
    secondSurface->container = nullptr;
    CHECK(D3D_TextureOfSurface(secondSurface) == nullptr);
    secondSurface->~FakeSurface();
    secondTexture->~FakeTexture();

    ResetTextureCaches();
    auto* depth = new (textureStorage) FakeTexture;
    depth->format = D3DFMT_D24S8;
    s_depthTex.push_back(depth);
    CHECK(IsDepthTexture((IDirect3DBaseTexture9*)depth));
    CHECK(depth->refs == 1 && depth->queries == 0 && depth->descriptions == 0);
    depth->~FakeTexture();
    auto* colour = new (textureStorage) FakeTexture;
    colour->format = D3DFMT_A8R8G8B8;
    ForgetDepthTexture(colour);
    CHECK(!IsDepthTexture((IDirect3DBaseTexture9*)colour));
    CHECK(s_depthTex.empty());
    colour->~FakeTexture();

    s_depthTex.push_back((void*)0x1234);
    s_boundTex[0] = (void*)0x2345;
    s_hideTex[0] = (void*)0x3456;
    s_gameMinFilter[0] = D3DTEXF_ANISOTROPIC;
    s_setMinFilter[0] = D3DTEXF_ANISOTROPIC;
    s_stageDepth[0] = true;
    s_texHidden = true;
    s_curIndices = (void*)0x4567;
    ResetTextureCaches();
    CHECK(s_depthTex.empty() && !s_boundTex[0] && !s_hideTex[0] && !s_texHidden && !s_curIndices);
    CHECK(!s_gameMinFilter[0] && !s_setMinFilter[0] && !s_stageDepth[0]);

    s_hudPhase = false;
    D3D_HideTextures((void*)0x1111, nullptr, nullptr);
    s_boundTex[0] = (void*)0x2222;
    s_boundTex[1] = (void*)0x1111;
    UpdateHiddenTextureState();
    CHECK(!s_texHidden); // an unused sampler must not suppress the scene
    s_hudPhase = true;
    UpdateHiddenTextureState();
    CHECK(!s_texHidden);
    s_boundTex[0] = (void*)0x1111;
    UpdateHiddenTextureState();
    CHECK(s_texHidden); // the HUD mirror is hidden only while it is actually sampled
    s_hudPhase = false;
    UpdateHiddenTextureState();
    CHECK(!s_texHidden); // scene passes never disappear because a HUD texture stayed bound
    ResetTextureCaches();

    FakeStateBlock state;
    s_hudPhase = true;
    D3D_HideTextures((void*)0x1111, nullptr, nullptr);
    s_boundTex[0] = (void*)0x1111;
    s_boundTex[3] = (void*)0x2222;
    s_gameMinFilter[0] = D3DTEXF_LINEAR;
    s_setMinFilter[0] = D3DTEXF_ANISOTROPIC;
    s_stageDepth[0] = true;
    s_gameMinFilter[7] = D3DTEXF_POINT;
    s_setMinFilter[7] = D3DTEXF_POINT;
    s_stageDepth[7] = true;
    UpdateHiddenTextureState();
    CaptureSavedState(&state);
    CHECK(state.captures == 1);
    s_boundTex[0] = (void*)0x3333;
    s_boundTex[3] = nullptr;
    s_gameMinFilter[0] = D3DTEXF_POINT;
    s_setMinFilter[0] = D3DTEXF_POINT;
    s_stageDepth[0] = false;
    s_gameMinFilter[7] = D3DTEXF_LINEAR;
    s_setMinFilter[7] = D3DTEXF_ANISOTROPIC;
    s_stageDepth[7] = false;
    UpdateHiddenTextureState();
    CHECK(!s_texHidden);
    ApplySavedState(&state);
    CHECK(state.applies == 1);
    CHECK(s_boundTex[0] == (void*)0x1111 && s_boundTex[3] == (void*)0x2222 && s_texHidden);
    CHECK(s_gameMinFilter[0] == D3DTEXF_LINEAR && s_setMinFilter[0] == D3DTEXF_ANISOTROPIC && s_stageDepth[0]);
    CHECK(s_gameMinFilter[7] == D3DTEXF_POINT && s_setMinFilter[7] == D3DTEXF_POINT && s_stageDepth[7]);
    s_hudPhase = false;
    ResetTextureCaches();

    D3DSURFACE_DESC back = {}, depthDesc = {};
    back.Width = depthDesc.Width = 64;
    back.Height = depthDesc.Height = 64;
    back.MultiSampleType = depthDesc.MultiSampleType = D3DMULTISAMPLE_2_SAMPLES;
    back.MultiSampleQuality = depthDesc.MultiSampleQuality = 0;
    CHECK(DashDepthMatches(back, depthDesc));
    depthDesc.MultiSampleQuality = 1;
    CHECK(!DashDepthMatches(back, depthDesc));

    s_glassJobs.push_back(MirrorGlassJob());
    s_glassJobsByIb[(void*)0x3333].push_back(0);
    s_pendingMirrors.push_back(PendingMirror());
    ReleaseEyeTargets();
    CHECK(s_glassJobs.size() == 1 && s_glassJobsByIb.size() == 1 && s_pendingMirrors.size() == 1);
    ResetMirrorRegistrations();
    CHECK(s_glassJobs.empty() && s_glassJobsByIb.empty() && s_pendingMirrors.empty());
    std::puts("borrowed caches: address reuse, HUD suppression, state-block caches, depth MSAA and mirror lifetime passed");
}

static void TestCrashHandler() {
    s_crashLog = (HANDLE)0x1234;
    s_crashLogging = 0;
    crashWrites = 0;
    crashText.clear();
    debugText.clear();
    logCalls = 0;
    EXCEPTION_RECORD record = {};
    CONTEXT context = {};
    context.Eip = 0x00401234;
    context.Esp = 1;  // deliberately invalid: the handler must not walk the stack
    context.Ebp = 2;
    EXCEPTION_POINTERS ep = {&record, &context};
    CHECK(CrashLogger(nullptr) == EXCEPTION_CONTINUE_SEARCH);
    CHECK(CrashLogger(&ep) == EXCEPTION_CONTINUE_SEARCH); // not an access violation
    ep.ExceptionRecord = nullptr;
    CHECK(CrashLogger(&ep) == EXCEPTION_CONTINUE_SEARCH);
    ep.ExceptionRecord = &record;
    ep.ContextRecord = nullptr;
    CHECK(CrashLogger(&ep) == EXCEPTION_CONTINUE_SEARCH);
    CHECK(crashWrites == 0 && logCalls == 0);

    ep.ContextRecord = &context;
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = 0;
    record.ExceptionInformation[1] = 0xdeadbeef;
    nestedException = &ep;
    CHECK(CrashLogger(&ep) == EXCEPTION_CONTINUE_SEARCH);
    CHECK(crashWrites == 1 && s_crashLogging == 0 && logCalls == 0);
    CHECK(crashText.find("code=0xc0000005") != std::string::npos);
    CHECK(crashText.find("at=0x00401234") != std::string::npos);
    CHECK(crashText.find("access=read") != std::string::npos);
    CHECK(crashText.find("address=0xdeadbeef") != std::string::npos);
    CHECK(crashText.size() < 192 && debugText == crashText);

    record.ExceptionInformation[0] = 1;
    CHECK(CrashLogger(&ep) == EXCEPTION_CONTINUE_SEARCH);
    CHECK(crashWrites == 2 && crashText.find("access=write") != std::string::npos);
    s_crashLogging = 1;
    CHECK(CrashLogger(&ep) == EXCEPTION_CONTINUE_SEARCH);
    CHECK(crashWrites == 2);
    s_crashLogging = 0;
    std::puts("VEH: null/non-AV filtering, bounded OS data, no logger/stack access and reentrancy guard passed");
}

static int goodLine;
static void Good(HRESULT hr) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "D3D failure 0x%08lx at line %d\n", hr, goodLine);
        std::fflush(stderr);
        std::abort();
    }
}
#define Good(hr) (goodLine = __LINE__, Good(hr))

static constexpr DWORD kHudStates[] = {
    D3DRS_COLORWRITEENABLE, D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_BLENDOPALPHA,
    D3DRS_SRCBLENDALPHA, D3DRS_DESTBLENDALPHA
};
static void ReadHudState(IDirect3DDevice9* dev, DWORD* values) {
    for (int i = 0; i < 5; ++i) Good(dev->GetRenderState((D3DRENDERSTATETYPE)kHudStates[i], &values[i]));
}
static bool SameHudState(IDirect3DDevice9* dev, const DWORD* values) {
    DWORD now[5];
    ReadHudState(dev, now);
    return std::memcmp(now, values, sizeof(now)) == 0;
}

static void TestGpuDashboardComponentRelocation(IDirect3DDevice9Ex* dev) {
    constexpr UINT W = 64, H = 64;
    constexpr DWORD magenta = D3DCOLOR_XRGB(255, 0, 255);
    constexpr DWORD blue = D3DCOLOR_XRGB(0, 0, 255);
    Config savedConfig = g_cfg;
    float savedMenu = s_uiMenuOpen;
    bool savedDash = s_dashThisFrame, savedHud = s_hudValid;
    UINT savedEyeW = s_eyeW, savedEyeH = s_eyeH;
    Good(dev->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                            D3DPOOL_DEFAULT, &s_eyeTex[2], nullptr));
    Good(s_eyeTex[2]->GetSurfaceLevel(0, &s_eyeSurf[2]));
    s_eyeW = W;
    s_eyeH = H;
    IDirect3DSurface9* readback = nullptr;
    IDirect3DSurface9* sampleTarget = nullptr;
    IDirect3DSurface9* componentSurface = nullptr;
    Good(dev->CreateTexture(16, 16, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                            D3DPOOL_DEFAULT, &g_hudComponentTex[0], nullptr));
    Good(g_hudComponentTex[0]->GetSurfaceLevel(0, &componentSurface));
    Good(dev->ColorFill(componentSurface, nullptr, magenta));
    Good(dev->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                            D3DPOOL_DEFAULT, &g_hudRemaining, nullptr));
    Good(g_hudRemaining->GetSurfaceLevel(0, &g_hudRemainingSurface));
    Good(dev->ColorFill(g_hudRemainingSurface, nullptr, blue));
    Good(dev->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8,
                                          D3DPOOL_SYSTEMMEM, &readback, nullptr));
    Good(dev->CreateRenderTarget(W, H, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE,
                                 0, FALSE, &sampleTarget, nullptr));
    const float coverage[4] = {0.25f, 0.25f, 0.75f, 0.75f};
    std::memcpy(g_hudComponentCoverage[0], coverage, sizeof(coverage));
    g_hudComponentsReady = true;
    g_cfg.dashAutoCrop = false;
    s_uiMenuOpen = 0;
    s_hudValid = true;
    s_dashThisFrame = true;
    Good(dev->ColorFill(s_eyeSurf[2], nullptr, magenta));
    CHECK(EnsureDash());
    ComposeDash();

    auto pixel = [&](IDirect3DSurface9* surface, UINT x, UINT y) {
        RECT source = {(LONG)x, (LONG)y, (LONG)x + 1, (LONG)y + 1};
        Good(dev->StretchRect(surface, &source, sampleTarget, nullptr, D3DTEXF_NONE));
        Good(dev->GetRenderTargetData(sampleTarget, readback));
        D3DLOCKED_RECT locked = {};
        Good(readback->LockRect(&locked, nullptr, D3DLOCK_READONLY));
        DWORD value = *(const DWORD*)((const BYTE*)locked.pBits + (H / 2) * locked.Pitch + (W / 2) * sizeof(DWORD));
        readback->UnlockRect();
        return value;
    };
    CHECK(s_el[0].ok);
    CHECK((pixel(s_dashSurf, 16, 16) & 0x00ffffff) == (magenta & 0x00ffffff));
    DWORD relocated = pixel(s_eyeSurf[2], W / 2, H / 2);
    std::printf("relocated HUD source pixel: 0x%08lx (must be transparent)\n", relocated);
    CHECK(relocated == 0);
    CHECK((pixel(s_eyeSurf[2], 2, 2) & 0x00ffffff) == (blue & 0x00ffffff));
    Good(dev->ColorFill(s_eyeSurf[2], nullptr, magenta));
    RECT clearRect = {16, 16, 48, 48};
    ClearHudRect(clearRect);
    relocated = pixel(s_eyeSurf[2], W / 2, H / 2);
    std::printf("direct HUD clear pixel: 0x%08lx (must be transparent)\n", relocated);
    CHECK(relocated == 0);

    g_hudCanvasExtra = 640;
    g_hudComponentsReady = true;
    Good(dev->ColorFill(s_eyeSurf[2], nullptr, magenta));
    s_dashThisFrame = true;
    ComposeDash();
    CHECK(pixel(s_eyeSurf[2], 16, 16) == 0);
    CHECK((pixel(s_eyeSurf[2], 40, 16) & 0x00ffffff) == (blue & 0x00ffffff));
    g_hudCanvasExtra = 0;

    g_hudComponentsReady = false;
    for (int i = 0; i < DASH_EL_COUNT; ++i) s_dashBox[i] = {};
    s_dashBox[0] = {coverage[0], coverage[1], coverage[2], coverage[3], 0, true};
    Good(dev->ColorFill(s_eyeSurf[2], nullptr, magenta));
    s_dashThisFrame = true;
    ComposeDash();
    CHECK(s_el[0].ok);
    relocated = pixel(s_eyeSurf[2], W / 2, H / 2);
    std::printf("fallback HUD source pixel: 0x%08lx (must be transparent)\n", relocated);
    CHECK(relocated == 0);
    CHECK((pixel(s_eyeSurf[2], 2, 2) & 0x00ffffff) == (magenta & 0x00ffffff));

    g_hudComponentsReady = false;
    g_hudComponentTex[0]->Release();
    g_hudComponentTex[0] = nullptr;
    g_hudRemainingSurface->Release();
    g_hudRemainingSurface = nullptr;
    g_hudRemaining->Release();
    g_hudRemaining = nullptr;
    componentSurface->Release();
    sampleTarget->Release();
    readback->Release();
    s_eyeSurf[2]->Release();
    s_eyeSurf[2] = nullptr;
    s_eyeTex[2]->Release();
    s_eyeTex[2] = nullptr;
    s_eyeW = savedEyeW;
    s_eyeH = savedEyeH;
    ReleaseDash();
    s_dashThisFrame = savedDash;
    s_hudValid = savedHud;
    s_uiMenuOpen = savedMenu;
    g_cfg = savedConfig;
}

static void TestGpuDashboardReflectionOrder(IDirect3DDevice9Ex* dev) {
    constexpr UINT W = 64, H = 64;
    constexpr DWORD green = D3DCOLOR_XRGB(0, 255, 0);
    constexpr DWORD red = D3DCOLOR_XRGB(255, 0, 0);
    Config savedConfig = g_cfg;
    float savedMenu = s_uiMenuOpen;
    IDirect3DSurface9* previous = nullptr;
    Good(dev->GetRenderTarget(0, &previous));
    if (!EnsureDash()) {
        CHECK(false);
        previous->Release();
        return;
    }
    Good(dev->ColorFill(s_dashSurf, nullptr, green));
    Good(dev->CreateTexture(256, 256, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                            D3DPOOL_DEFAULT, &s_mirrorRaw, nullptr));
    Good(s_mirrorRaw->GetSurfaceLevel(0, &s_mirrorRawSurf));
    Good(dev->ColorFill(s_mirrorRawSurf, nullptr, red));
    s_mirrorRawValid = true;
    IDirect3DSurface9* target = nullptr;
    IDirect3DSurface9* readback = nullptr;
    IDirect3DSurface9* depth = nullptr;
    IDirect3DSurface9* previousDepth = nullptr;
    Good(dev->CreateRenderTarget(W, H, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE,
                                 0, FALSE, &target, nullptr));
    Good(dev->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8,
                                          D3DPOOL_SYSTEMMEM, &readback, nullptr));
    Good(dev->CreateDepthStencilSurface(W, H, D3DFMT_D24S8, D3DMULTISAMPLE_NONE,
                                        0, TRUE, &depth, nullptr));
    dev->GetDepthStencilSurface(&previousDepth);
    Good(dev->SetDepthStencilSurface(depth));
    Good(dev->SetRenderTarget(0, target));
    D3DVIEWPORT9 viewport = {0, 0, W, H, 0.0f, 1.0f};
    Good(dev->SetViewport(&viewport));
    Good(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 255), 1.0f, 0));

    g_cfg.dashAdjust = 0;
    g_cfg.dashBox = 0;
    g_cfg.dashGlass = 0;
    g_cfg.dashReflect = 1;
    g_cfg.dashZoom = 4;
    g_cfg.dashScreenW = 0.27f;
    g_cfg.dashScreenH = 0.135f;
    g_cfg.dashGlassDepth = 0.01f;
    g_cfg.dashAutoCrop = false;
    s_uiMenuOpen = 0;
    for (int i = 0; i < DASH_EL_COUNT; ++i) {
        g_cfg.dashEl[i][0] = g_cfg.dashEl[i][1] = 0;
        g_cfg.dashEl[i][2] = 1;
        const float crop[4] = {0, 0, 0.1f, 0.1f};
        std::memcpy(g_cfg.dashCrop[i], crop, sizeof(crop));
        s_el[i] = {true, 0, 0, 0.1f, 0.1f, 0, 0, 1, 1};
    }
    const float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float proj[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0};
    const float origin[3] = {0, 0, 1};
    const float right[3] = {1, 0, 0};
    const float up[3] = {0, 1, 0};
    const float toEye[3] = {0, 0, -1};
    D3D_BeginDashEye(true, view, proj);
    D3D_AddDash((void*)1, origin, right, up, toEye);
    CHECK(SavedStateBlock() != nullptr);
    Good(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 255), 1.0f, 0));
    SetPanelState(s_dashEye.view, s_dashEye.proj);
    Good(dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE));
    PanelVertex direct[6];
    const float directUv[4] = {0, 0, 1, 1};
    PanelQuad(0, 0, 0.1f, 0.1f, 0.001f, directUv, direct);
    SetPicture();
    Good(dev->BeginScene());
    HRESULT directHr = dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, direct, sizeof(PanelVertex));
    Good(dev->EndScene());
    Good(dev->GetRenderTargetData(target, readback));
    D3DLOCKED_RECT directLocked = {};
    Good(readback->LockRect(&directLocked, nullptr, D3DLOCK_READONLY));
    DWORD directPixel = *(const DWORD*)((const BYTE*)directLocked.pBits + (H / 2) * directLocked.Pitch + (W / 2) * sizeof(DWORD));
    readback->UnlockRect();
    std::printf("direct panel draw: hr=0x%08lx pixel=0x%08lx vertex=%.3f %.3f %.3f\n",
                directHr, directPixel, direct[0].x, direct[0].y, direct[0].z);
    CHECK((directPixel & 0x00ffffff) == (green & 0x00ffffff));
    auto drawPixel = [&](bool depthTest) {
        Good(dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
                        D3DCOLOR_XRGB(0, 0, 255), 1.0f, 0));
        Good(dev->BeginScene());
        DrawDash(depthTest);
        Good(dev->EndScene());
        Good(dev->GetRenderTargetData(target, readback));
        D3DLOCKED_RECT locked = {};
        Good(readback->LockRect(&locked, nullptr, D3DLOCK_READONLY));
        DWORD value = *(const DWORD*)((const BYTE*)locked.pBits + (H / 2) * locked.Pitch + (W / 2) * sizeof(DWORD));
        readback->UnlockRect();
        return value;
    };
    for (int i = 0; i < DASH_EL_COUNT; ++i) {
        g_cfg.dashEl[i][2] = 0;
        s_el[i].ok = false;
    }
    g_cfg.dashReflect = 0;
    DWORD pixel = drawPixel(false);
    std::printf("dashboard without reflection: 0x%08lx (must keep the background)\n", pixel);
    CHECK((pixel & 0x00ffffff) == 0x0000ff);
    g_cfg.dashReflect = 0.05f;
    pixel = drawPixel(false);
    std::printf("dashboard subtle reflection: 0x%08lx (must be faint, not a mirror)\n", pixel);
    CHECK(((pixel >> 16) & 0xff) > 0 && ((pixel >> 16) & 0xff) < 32);
    CHECK((pixel & 0xff) > 220);
    for (int i = 0; i < DASH_EL_COUNT; ++i) {
        g_cfg.dashEl[i][2] = 1;
        s_el[i].ok = true;
    }
    for (bool depthTest : {false, true}) {
        g_cfg.dashReflect = 0;
        pixel = drawPixel(depthTest);
        std::printf("dashboard HUD pixel (depth=%d): 0x%08lx (must be green)\n", depthTest, pixel);
        CHECK((pixel & 0x00ffffff) == (green & 0x00ffffff));
        g_cfg.dashReflect = 1;
        pixel = drawPixel(depthTest);
        std::printf("dashboard reflection pixel (depth=%d): 0x%08lx (HUD must remain green, not rear-view red)\n",
                    depthTest, pixel);
        CHECK((pixel & 0x00ffffff) == (green & 0x00ffffff));
    }

    Good(dev->SetRenderTarget(0, previous));
    Good(dev->SetDepthStencilSurface(previousDepth));
    previous->Release();
    if (previousDepth) previousDepth->Release();
    target->Release();
    depth->Release();
    readback->Release();
    s_mirrorRawSurf->Release();
    s_mirrorRawSurf = nullptr;
    s_mirrorRaw->Release();
    s_mirrorRaw = nullptr;
    s_mirrorRawValid = false;
    ReleaseDash();
    s_dashEye.on = false;
    s_dashThisFrame = false;
    s_uiMenuOpen = savedMenu;
    g_cfg = savedConfig;
    ResetTextureCaches();
}

static int TestGpuHudAndReset() {
    constexpr UINT W = 64, H = 64;
    WNDCLASSA wc = {};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = "RendererLifecycleTest";
    if (!RegisterClassA(&wc)) return 77;
    HWND window = CreateWindowA(wc.lpszClassName, "Renderer lifecycle", WS_OVERLAPPEDWINDOW,
                                0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) return 77;
    IDirect3D9Ex* api = nullptr;
    HRESULT hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &api);
    if (FAILED(hr)) {
        std::puts("SKIP: Direct3DCreate9Ex unavailable");
        DestroyWindow(window);
        return 77;
    }
    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = W;
    pp.BackBufferHeight = H;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = window;
    pp.Windowed = TRUE;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9Ex* dev = nullptr;
    Good(api->CreateDeviceEx(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                             &pp, nullptr, &dev));
    s_dev = dev;
    s_wnd = window;
    s_xr = false;
    s_eyeOk = false;
    s_eyeW = W;
    s_eyeH = H;
    g_cfg.hudProbe = false;
    g_cfg.dashRenderer = 0;
    g_cfg.dashGlass = 0;
    g_cfg.disableVSync = true;
    for (int i = 0; i < 3; ++i) {
        Good(dev->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                D3DPOOL_DEFAULT, &s_eyeTex[i], nullptr));
        Good(s_eyeTex[i]->GetSurfaceLevel(0, &s_eyeSurf[i]));
    }
    Good(dev->CreateRenderTarget(W, H, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE,
                                 0, FALSE, &s_hudRT, nullptr));
    const DWORD original[5] = {
        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE,
        TRUE, D3DBLENDOP_SUBTRACT, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA
    };
    for (int i = 0; i < 5; ++i)
        Good(dev->SetRenderState((D3DRENDERSTATETYPE)kHudStates[i], original[i]));
    s_hudValid = true;
    D3D_BeginHudPhase();
    CHECK(s_hudPhase && !s_hudValid && s_hudStateSaved && s_backBuffer);
    DWORD active[5];
    ReadHudState(dev, active);
    CHECK(active[0] == 0x0f && active[1] == TRUE && active[2] == D3DBLENDOP_ADD &&
          active[3] == D3DBLEND_ONE && active[4] == D3DBLEND_INVSRCALPHA);
    IDirect3DSurface9* current = nullptr;
    Good(dev->GetRenderTarget(0, &current));
    CHECK(current == s_hudRT);
    current->Release();
    EndHudPhase();
    CHECK(!s_hudPhase && !s_hudStateSaved && !s_backBuffer);
    CHECK(SameHudState(dev, original));
    CHECK(s_hudValid); // the transparent HUD was copied successfully

    s_hudValid = true;
    s_hudRT->Release();
    s_hudRT = nullptr;
    D3D_BeginHudPhase(); // early return must invalidate the previous frame's HUD
    CHECK(!s_hudValid && !s_hudPhase && !s_hudStateSaved && !s_backBuffer);
    s_mirrorValid = s_mirrorRawValid = true;
    ReleaseEyeTargets();
    CHECK(!s_mirrorValid && !s_mirrorRawValid);

    FakeQuery* fence = new FakeQuery;
    s_fence = fence;
    s_depthTex.push_back((void*)0x1111);
    s_boundTex[0] = (void*)0x2222;
    s_hideTex[0] = (void*)0x3333;
    s_curIndices = (void*)0x4444;
    s_texHidden = true;
    s_glassJobs.push_back(MirrorGlassJob());
    s_glassJobsByIb[(void*)0x5555].push_back(0);
    s_pendingMirrors.push_back(PendingMirror());
    DeviceWrap wrapper(dev);
    Good(wrapper.Reset(&pp));
    CHECK(fence->releases == 1 && s_fence == nullptr);
    CHECK(s_depthTex.empty() && !s_boundTex[0] && !s_hideTex[0] && !s_curIndices && !s_texHidden);
    CHECK(s_glassJobs.empty() && s_glassJobsByIb.empty() && s_pendingMirrors.empty());
    delete fence;
    TestGpuDashboardComponentRelocation(dev);
    TestGpuDashboardReflectionOrder(dev);
    ReleaseEyeTargets(); // release Reset's warm-up resources before device teardown
    s_dev = nullptr;
    dev->Release();
    api->Release();
    DestroyWindow(window);
    std::puts("D3D9Ex GPU: exact five-state HUD restoration, stale-HUD invalidation and pre-Reset cleanup passed");
    return 0;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK(Config{}.dashReflect == 0.05f);
    TestFence();
    TestBorrowedCaches();
    TestCrashHandler();
    if (argc == 2 && std::strcmp(argv[1], "--gpu") == 0) {
        int result = TestGpuHudAndReset();
        if (result == 77) return result;
    }
    if (failures) {
        std::fprintf(stderr, "%d renderer lifecycle check(s) failed\n", failures);
        return 1;
    }
    std::puts("d3d9proxy lifecycle tests passed");
    return 0;
}
