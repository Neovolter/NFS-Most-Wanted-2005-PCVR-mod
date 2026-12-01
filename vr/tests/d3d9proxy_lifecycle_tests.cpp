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
float g_steeringWheelAngle, g_cockpitHandbrake, g_cockpitShiftUp, g_cockpitShiftDown;
float g_seatInput[4];
const char* const kDashElKey[6] = {};
void LogInit(const char*) {}
void LoadConfig() {}
const char* GameDir() { return ""; }
void ConfigFile(const char*, char* out, bool) { if (out) *out = '\0'; }
bool Game_ValidateHooks() { return true; }
bool Game_InstallHooks() { return true; }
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
bool HudComponents_Ready() { return false; }
IDirect3DTexture9* HudComponents_Texture(int) { return nullptr; }
IDirect3DSurface9* HudComponents_Remaining() { return nullptr; }
bool HudComponents_Coverage(int, float* const) { return false; }
float HudCanvasExtra() { return 0.0f; }
float HudCanvasShift(int) { return 0.0f; }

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

static void Good(HRESULT hr) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "D3D failure 0x%08lx\n", hr);
        std::fflush(stderr);
        std::abort();
    }
}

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
