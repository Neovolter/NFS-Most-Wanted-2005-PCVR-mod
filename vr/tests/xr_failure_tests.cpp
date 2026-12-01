// Focused regressions for transactional texture attachment, view validation and
// swapchain-image cleanup. All OpenXR and D3D11 calls are synthetic.
#define NFSMW_XR_HOST
#include "../src/xr.cpp"
#include <assert.h>
#include <limits>

Config g_cfg;
void Log(const char*, ...) {}
static int failures;
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

struct FakeChild : ID3D11DeviceChild {
    ULONG refs = 0, releases = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ++releases; return --refs; }
    void STDMETHODCALLTYPE GetDevice(ID3D11Device**) override {}
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT*, void*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown*) override { return E_NOTIMPL; }
};
struct FakeTexture : ID3D11Texture2D {
    FakeChild child;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override { return child.QueryInterface(id, out); }
    ULONG STDMETHODCALLTYPE AddRef() override { return child.AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return child.Release(); }
    void STDMETHODCALLTYPE GetDevice(ID3D11Device** out) override { child.GetDevice(out); }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID id, UINT n, const void* p) override { return child.SetPrivateData(id, n, p); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID id, UINT* n, void* p) override { return child.GetPrivateData(id, n, p); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID id, const IUnknown* p) override { return child.SetPrivateDataInterface(id, p); }
    void STDMETHODCALLTYPE GetType(D3D11_RESOURCE_DIMENSION* out) override { *out = D3D11_RESOURCE_DIMENSION_TEXTURE2D; }
    UINT STDMETHODCALLTYPE GetEvictionPriority() override { return 0; }
    void STDMETHODCALLTYPE SetEvictionPriority(UINT) override {}
    void STDMETHODCALLTYPE GetDesc(D3D11_TEXTURE2D_DESC* out) override { memset(out, 0, sizeof(*out)); }
};
struct FakeSrv : ID3D11ShaderResourceView {
    FakeChild child;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override { return child.QueryInterface(id, out); }
    ULONG STDMETHODCALLTYPE AddRef() override { return child.AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return child.Release(); }
    void STDMETHODCALLTYPE GetDevice(ID3D11Device** out) override { child.GetDevice(out); }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID id, UINT n, const void* p) override { return child.SetPrivateData(id, n, p); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID id, UINT* n, void* p) override { return child.GetPrivateData(id, n, p); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID id, const IUnknown* p) override { return child.SetPrivateDataInterface(id, p); }
    void STDMETHODCALLTYPE GetResource(ID3D11Resource** out) override { *out = nullptr; }
    void STDMETHODCALLTYPE GetDesc(D3D11_SHADER_RESOURCE_VIEW_DESC* out) override { memset(out, 0, sizeof(*out)); }
};
struct FakeRtv : ID3D11RenderTargetView {
    FakeChild child;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override { return child.QueryInterface(id, out); }
    ULONG STDMETHODCALLTYPE AddRef() override { return child.AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return child.Release(); }
    void STDMETHODCALLTYPE GetDevice(ID3D11Device** out) override { child.GetDevice(out); }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID id, UINT n, const void* p) override { return child.SetPrivateData(id, n, p); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID id, UINT* n, void* p) override { return child.GetPrivateData(id, n, p); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID id, const IUnknown* p) override { return child.SetPrivateDataInterface(id, p); }
    void STDMETHODCALLTYPE GetResource(ID3D11Resource** out) override { *out = nullptr; }
    void STDMETHODCALLTYPE GetDesc(D3D11_RENDER_TARGET_VIEW_DESC* out) override { memset(out, 0, sizeof(*out)); }
};

struct FakeDevice : ID3D11Device {
    FakeTexture textures[6];
    FakeSrv srvs[6];
    FakeRtv rtvs[16];
    FakeTexture imageTexture;
    int openCalls = 0, srvCalls = 0, rtvCalls = 0;
    int failOpen = -1, failSrv = -1, failRtv = -1;
    ULONG refs = 1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    int TextureIndex(HANDLE h) {
        uintptr_t n = (uintptr_t)h;
        return n >= 1 && n <= 3 ? (int)n - 1 : n >= 11 && n <= 13 ? (int)n - 8 : -1;
    }
    HRESULT STDMETHODCALLTYPE OpenSharedResource(HANDLE h, REFIID, void** out) override {
        ++openCalls;
        int i = TextureIndex(h);
        *out = nullptr;
        if (openCalls == failOpen || i < 0) return E_INVALIDARG;
        textures[i].child.AddRef();
        *out = &textures[i];
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateShaderResourceView(ID3D11Resource* resource, const D3D11_SHADER_RESOURCE_VIEW_DESC*,
                                                       ID3D11ShaderResourceView** out) override {
        ++srvCalls;
        *out = nullptr;
        int i = -1;
        for (int n = 0; n < 6; ++n) if (resource == &textures[n]) i = n;
        if (srvCalls == failSrv || i < 0) return E_INVALIDARG;
        srvs[i].child.AddRef();
        *out = &srvs[i];
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateRenderTargetView(ID3D11Resource*, const D3D11_RENDER_TARGET_VIEW_DESC*,
                                                     ID3D11RenderTargetView** out) override {
        ++rtvCalls;
        *out = nullptr;
        if (rtvCalls == failRtv || rtvCalls > 16) return E_INVALIDARG;
        rtvs[rtvCalls - 1].child.AddRef();
        *out = &rtvs[rtvCalls - 1];
        return S_OK;
    }
#define STUB_RESULT(name, args) HRESULT STDMETHODCALLTYPE name args { return E_NOTIMPL; }
    STUB_RESULT(CreateBuffer, (const D3D11_BUFFER_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Buffer**))
    STUB_RESULT(CreateTexture1D, (const D3D11_TEXTURE1D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture1D**))
    STUB_RESULT(CreateTexture2D, (const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**))
    STUB_RESULT(CreateTexture3D, (const D3D11_TEXTURE3D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture3D**))
    STUB_RESULT(CreateUnorderedAccessView, (ID3D11Resource*, const D3D11_UNORDERED_ACCESS_VIEW_DESC*, ID3D11UnorderedAccessView**))
    STUB_RESULT(CreateDepthStencilView, (ID3D11Resource*, const D3D11_DEPTH_STENCIL_VIEW_DESC*, ID3D11DepthStencilView**))
    STUB_RESULT(CreateInputLayout, (const D3D11_INPUT_ELEMENT_DESC*, UINT, const void*, SIZE_T, ID3D11InputLayout**))
    STUB_RESULT(CreateVertexShader, (const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11VertexShader**))
    STUB_RESULT(CreateGeometryShader, (const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11GeometryShader**))
    STUB_RESULT(CreateGeometryShaderWithStreamOutput, (const void*, SIZE_T, const D3D11_SO_DECLARATION_ENTRY*, UINT, const UINT*, UINT, UINT, ID3D11ClassLinkage*, ID3D11GeometryShader**))
    STUB_RESULT(CreatePixelShader, (const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11PixelShader**))
    STUB_RESULT(CreateHullShader, (const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11HullShader**))
    STUB_RESULT(CreateDomainShader, (const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11DomainShader**))
    STUB_RESULT(CreateComputeShader, (const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11ComputeShader**))
    STUB_RESULT(CreateClassLinkage, (ID3D11ClassLinkage**))
    STUB_RESULT(CreateBlendState, (const D3D11_BLEND_DESC*, ID3D11BlendState**))
    STUB_RESULT(CreateDepthStencilState, (const D3D11_DEPTH_STENCIL_DESC*, ID3D11DepthStencilState**))
    STUB_RESULT(CreateRasterizerState, (const D3D11_RASTERIZER_DESC*, ID3D11RasterizerState**))
    STUB_RESULT(CreateSamplerState, (const D3D11_SAMPLER_DESC*, ID3D11SamplerState**))
    STUB_RESULT(CreateQuery, (const D3D11_QUERY_DESC*, ID3D11Query**))
    STUB_RESULT(CreatePredicate, (const D3D11_QUERY_DESC*, ID3D11Predicate**))
    STUB_RESULT(CreateCounter, (const D3D11_COUNTER_DESC*, ID3D11Counter**))
    STUB_RESULT(CreateDeferredContext, (UINT, ID3D11DeviceContext**))
    STUB_RESULT(CheckFormatSupport, (DXGI_FORMAT, UINT*))
    STUB_RESULT(CheckMultisampleQualityLevels, (DXGI_FORMAT, UINT, UINT*))
    STUB_RESULT(CheckCounter, (const D3D11_COUNTER_DESC*, D3D11_COUNTER_TYPE*, UINT*, LPSTR, UINT*, LPSTR, UINT*, LPSTR, UINT*))
    STUB_RESULT(CheckFeatureSupport, (D3D11_FEATURE, void*, UINT))
    STUB_RESULT(GetPrivateData, (REFGUID, UINT*, void*))
    STUB_RESULT(SetPrivateData, (REFGUID, UINT, const void*))
    STUB_RESULT(SetPrivateDataInterface, (REFGUID, const IUnknown*))
    STUB_RESULT(GetDeviceRemovedReason, ())
#undef STUB_RESULT
    void STDMETHODCALLTYPE CheckCounterInfo(D3D11_COUNTER_INFO*) override {}
    D3D_FEATURE_LEVEL STDMETHODCALLTYPE GetFeatureLevel() override { return D3D_FEATURE_LEVEL_11_0; }
    UINT STDMETHODCALLTYPE GetCreationFlags() override { return 0; }
    void STDMETHODCALLTYPE GetImmediateContext(ID3D11DeviceContext**) override {}
    HRESULT STDMETHODCALLTYPE SetExceptionMode(UINT) override { return S_OK; }
    UINT STDMETHODCALLTYPE GetExceptionMode() override { return 0; }
};

static FakeDevice device;
static XrSwapchain nextHandle = 100;
static int createCalls, destroyCalls;
static int failSwap = -1;
static XrResult XRAPI_CALL CreateSwapchainControlled(XrSession session, const XrSwapchainCreateInfo* info, XrSwapchain* out) {
    if (createCalls + 1 == failSwap) return XR_ERROR_RUNTIME_FAILURE;
    ++createCalls;
    *out = nextHandle++;
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL DestroySwapchain(XrSwapchain) { ++destroyCalls; return XR_SUCCESS; }
static XrResult XRAPI_CALL EnumerateImages(XrSwapchain, uint32_t capacity, uint32_t* count, XrSwapchainImageBaseHeader* images) {
    *count = 1;
    if (capacity && images) {
        auto* image = (XrSwapchainImageD3D11KHR*)images;
        image->texture = &device.imageTexture;
    }
    return XR_SUCCESS;
}
static void ResetDevice() {
    device = FakeDevice();
    nextHandle = 100;
    createCalls = destroyCalls = 0;
    failSwap = -1;
    s = State{};
    s.session = (XrSession)1;
    s.dev = &device;
    s.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    xrCreateSwapchain = CreateSwapchainControlled;
    xrDestroySwapchain = DestroySwapchain;
    xrEnumerateSwapchainImages = EnumerateImages;
}
static void EstablishAttachment() {
    CHECK(Xr_SetSharedTextures((HANDLE)1, (HANDLE)2, (HANDLE)3, 640, 480));
    createCalls = destroyCalls = 0;
    device.openCalls = device.srvCalls = device.rtvCalls = 0;
}
static void TestAttachmentFailure(const char* name, int failOpen, int failSrv, int failCreate, int failRtv) {
    ResetDevice();
    EstablishAttachment();
    ID3D11Texture2D* oldTex[3]; ID3D11ShaderResourceView* oldSrv[3]; XrSwapchain oldChain[3];
    for (int i = 0; i < 3; ++i) {
        oldTex[i] = s.eyeTex[i]; oldSrv[i] = s.eyeSrv[i]; oldChain[i] = s.chains[i].handle;
    }
    device.failOpen = failOpen; device.failSrv = failSrv; device.failRtv = failRtv;
    failSwap = failCreate;
    CHECK(!Xr_SetSharedTextures((HANDLE)11, (HANDLE)12, (HANDLE)13, 1280, 720));
    for (int i = 0; i < 3; ++i) {
        CHECK(s.eyeTex[i] == oldTex[i] && s.eyeSrv[i] == oldSrv[i] && s.chains[i].handle == oldChain[i]);
        CHECK(device.textures[i].child.refs == 1 && device.srvs[i].child.refs == 1);
        CHECK(device.textures[i + 3].child.refs == 0 && device.srvs[i + 3].child.refs == 0);
    }
    CHECK(s.eyeW == 640 && s.eyeH == 480);
    CHECK(createCalls == destroyCalls);
    fprintf(stderr, "%s: old=%p/%p new=%p/%p create=%d destroy=%d\n", name,
            (void*)s.eyeTex[0], (void*)s.eyeSrv[0], (void*)&device.textures[3], (void*)&device.srvs[3], createCalls, destroyCalls);
}
static void TestAttachmentCommit() {
    ResetDevice();
    EstablishAttachment();
    ID3D11Texture2D* oldTex[3]; ID3D11ShaderResourceView* oldSrv[3]; XrSwapchain oldChain[3];
    for (int i = 0; i < 3; ++i) {
        oldTex[i] = s.eyeTex[i]; oldSrv[i] = s.eyeSrv[i]; oldChain[i] = s.chains[i].handle;
    }
    CHECK(Xr_SetSharedTextures((HANDLE)11, (HANDLE)12, (HANDLE)13, 1280, 720));
    for (int i = 0; i < 3; ++i) {
        CHECK(s.eyeTex[i] == &device.textures[i + 3] && s.eyeSrv[i] == &device.srvs[i + 3]);
        CHECK(device.textures[i].child.refs == 0 && device.srvs[i].child.refs == 0);
        CHECK(device.textures[i + 3].child.refs == 1 && device.srvs[i + 3].child.refs == 1);
        CHECK(s.chains[i].handle != oldChain[i]);
    }
    CHECK(s.eyeW == 1280 && s.eyeH == 720 && createCalls == 3 && destroyCalls == 3);
}

static XrResult XRAPI_CALL Poll(XrInstance, XrEventDataBuffer*) { return XR_EVENT_UNAVAILABLE; }
static XrResult XRAPI_CALL Wait(XrSession, const XrFrameWaitInfo*, XrFrameState* state) {
    state->shouldRender = true; state->predictedDisplayTime = 1; return XR_SUCCESS;
}
static XrResult XRAPI_CALL Begin(XrSession, const XrFrameBeginInfo*) { return XR_SUCCESS; }
static XrResult XRAPI_CALL End(XrSession, const XrFrameEndInfo*) { return XR_SUCCESS; }
static XrViewStateFlags viewFlags;
static uint32_t viewCount;
static XrView viewValues[2];
static XrResult XRAPI_CALL Views(XrSession, const XrViewLocateInfo*, XrViewState* state, uint32_t, uint32_t* count, XrView* views) {
    *count = viewCount; state->viewStateFlags = viewFlags;
    for (uint32_t i = 0; i < viewCount && i < 2; ++i) views[i] = viewValues[i];
    return XR_SUCCESS;
}
static XrSpaceLocation originLocation;
static XrResult XRAPI_CALL Space(XrSpace, XrSpace, XrTime, XrSpaceLocation* out) { *out = originLocation; return XR_SUCCESS; }
static void ResetViews() {
    s = State{};
    s.session = (XrSession)1; s.running = true; s.haveOrigin = true;
    viewFlags = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    viewCount = 2;
    for (int i = 0; i < 2; ++i) {
        viewValues[i] = {XR_TYPE_VIEW};
        viewValues[i].pose.orientation.w = 1;
        viewValues[i].pose.position.x = i ? 0.032f : -0.032f;
        viewValues[i].fov = {-0.8f, 0.8f, 0.8f, -0.8f};
    }
    xrPollEvent = Poll; xrWaitFrame = Wait; xrBeginFrame = Begin; xrLocateViews = Views;
    xrLocateSpace = Space; xrEndFrame = End;
}
static void RejectViews(const char* name) {
    unsigned epoch = s_poseEpoch;
    CHECK(!Xr_BeginFrame());
    CHECK(Xr_FrameBegun() && !s.viewsValid && s_poseEpoch != epoch);
    Xr_EndFrame(LayerMode::None, 0, 0, false);
}
static void TestViewValidation() {
    ResetViews();
    viewFlags = XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    RejectViews("position flag");
    ResetViews(); viewCount = 1; RejectViews("view count");
    ResetViews(); viewValues[1].pose.position.x = std::numeric_limits<float>::quiet_NaN(); RejectViews("NaN position");
    ResetViews(); viewValues[0].pose.orientation.x = std::numeric_limits<float>::infinity(); RejectViews("infinite orientation");
    ResetViews(); viewValues[0].pose.orientation = {0, 0, 0, 0}; RejectViews("zero quaternion");
    ResetViews(); viewValues[0].pose.orientation.w = 2; RejectViews("non-unit quaternion");
    ResetViews(); viewValues[1].fov.angleUp = std::numeric_limits<float>::quiet_NaN(); RejectViews("NaN FOV");
    ResetViews(); viewValues[0].fov.angleLeft = 0.8f; RejectViews("FOV signs");
    ResetViews();
    CHECK(Xr_BeginFrame() && s.viewsValid && s.eyes[0].tanLeft > 0 && s.eyes[1].tanRight > 0);
    Xr_EndFrame(LayerMode::None, 0, 0, false);
}
static void TestOriginValidation() {
    ResetViews();
    s.haveOrigin = false; s.recenterPending = true;
    originLocation = {XR_TYPE_SPACE_LOCATION};
    originLocation.locationFlags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    originLocation.pose.orientation.w = 1;
    originLocation.pose.position.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(Xr_BeginFrame() && s.viewsValid);
    CHECK(!s.haveOrigin && s.recenterPending);
    CHECK(s.originRot.w == 1.0f && s.originPos.x == 0.0f && s.originPos.y == 0.0f && s.originPos.z == 0.0f);
    Xr_EndFrame(LayerMode::None, 0, 0, false);

    ResetViews();
    s.haveOrigin = true; s.recenterPending = true;
    s.originRot = {0.0f, 1.0f, 0.0f, 0.0f};
    s.originPos = {1.0f, 2.0f, 3.0f};
    CHECK(Xr_BeginFrame() && s.viewsValid);
    CHECK(s.haveOrigin && s.recenterPending);
    CHECK(s.originRot.y == 1.0f && s.originRot.w == 0.0f);
    CHECK(s.originPos.x == 1.0f && s.originPos.y == 2.0f && s.originPos.z == 3.0f);
    Xr_EndFrame(LayerMode::None, 0, 0, false);
}

static int acquireCalls, waitCalls, releaseCalls;
static XrResult acquireResult, waitResult, releaseResult;
static XrResult XRAPI_CALL Acquire(XrSwapchain, const XrSwapchainImageAcquireInfo*, uint32_t* index) {
    ++acquireCalls; *index = 0; return acquireResult;
}
static XrResult XRAPI_CALL WaitImage(XrSwapchain, const XrSwapchainImageWaitInfo*) { ++waitCalls; return waitResult; }
static XrResult XRAPI_CALL ReleaseImage(XrSwapchain, const XrSwapchainImageReleaseInfo*) { ++releaseCalls; return releaseResult; }
static void ResetImageCalls(XrResult acquire, XrResult wait, XrResult release) {
    acquireCalls = waitCalls = releaseCalls = 0;
    acquireResult = acquire; waitResult = wait; releaseResult = release;
    xrAcquireSwapchainImage = Acquire; xrWaitSwapchainImage = WaitImage; xrReleaseSwapchainImage = ReleaseImage;
}
static void TestImageCleanup() {
    Swapchain sc; sc.handle = (XrSwapchain)1;
    ResetImageCalls(XR_SUCCESS, XR_ERROR_RUNTIME_FAILURE, XR_SUCCESS);
    CHECK(!BlitToSwapchain(sc, (ID3D11ShaderResourceView*)1));
    CHECK(acquireCalls == 1 && waitCalls == 1 && releaseCalls == 1);
    ResetImageCalls(XR_SUCCESS, XR_ERROR_RUNTIME_FAILURE, XR_ERROR_RUNTIME_FAILURE);
    CHECK(!ClearSwapchain(sc));
    CHECK(acquireCalls == 1 && waitCalls == 1 && releaseCalls == 1);
    ResetImageCalls(XR_ERROR_RUNTIME_FAILURE, XR_SUCCESS, XR_SUCCESS);
    CHECK(!BlitToSwapchain(sc, (ID3D11ShaderResourceView*)1));
    CHECK(acquireCalls == 1 && waitCalls == 0 && releaseCalls == 0);
}

int main() {
    TestAttachmentFailure("OpenSharedResource", 2, -1, -1, -1);
    TestAttachmentFailure("CreateShaderResourceView", -1, 2, -1, -1);
    TestAttachmentFailure("CreateSwapchain", -1, -1, 2, -1);
    TestAttachmentFailure("CreateRenderTargetView", -1, -1, -1, 2);
    TestAttachmentCommit();
    TestViewValidation();
    TestOriginValidation();
    TestImageCleanup();
    if (failures) fprintf(stderr, "%d XR regression checks failed\n", failures);
    else puts("XR failure-path tests passed");
    return failures ? 1 : 0;
}
