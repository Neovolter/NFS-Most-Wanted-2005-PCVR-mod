// Focused query-lifetime regressions for frame tracing across Reset and failed GPU waits.
#include "../src/frametrace.cpp"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

Config g_cfg;
alignas(16) static volatile uint8_t gameAddressPadding[0x990000];
void Log(const char*, ...) {}
double D3D_ProfNow() { return 0; }
const char* GameDir() { return ""; }
void Game_TraceInfo(int* envFaces, int* rearView, int* shadow) {
    *envFaces = *rearView = *shadow = 0;
}

struct FakeQuery : IDirect3DQuery9 {
    ULONG refs = 1;
    int releases = 0, issues = 0;
    HRESULT issueResult = S_OK;
    UINT64 value = 0;
    BOOL bad = FALSE;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ++releases; return --refs; }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9**) override { return E_NOTIMPL; }
    D3DQUERYTYPE STDMETHODCALLTYPE GetType() override { return D3DQUERYTYPE_TIMESTAMP; }
    DWORD STDMETHODCALLTYPE GetDataSize() override { return sizeof(UINT64); }
    HRESULT STDMETHODCALLTYPE Issue(DWORD) override { ++issues; return issueResult; }
    HRESULT STDMETHODCALLTYPE GetData(void* out, DWORD size, DWORD) override {
        if (size == sizeof(BOOL)) *static_cast<BOOL*>(out) = bad;
        else *static_cast<UINT64*>(out) = value;
        return S_OK;
    }
};

static FakeQuery queries[TS_COUNT + 2];
static void Arm(FakeQuery* timestamp = queries) {
    ReleaseQueries();
    s.on = true;
    s.dev = reinterpret_cast<IDirect3DDevice9*>(0x1234);
    if (!s.rows) s.rows = static_cast<Row*>(std::malloc(sizeof(Row) * kMaxRows));
    assert(s.rows);
    s.cur = Row{};
    for (int i = 0; i < TS_COUNT; ++i) {
        queries[i] = FakeQuery();
        s.ts[i] = &queries[i];
        s.issued[i] = true;
    }
    queries[TS_COUNT] = FakeQuery();
    queries[TS_COUNT + 1] = FakeQuery();
    s.disjoint = &queries[TS_COUNT];
    s.freq = &queries[TS_COUNT + 1];
    if (timestamp != queries) s.ts[0] = timestamp;
}
static void CheckAllReleased() {
    for (int i = 0; i < TS_COUNT + 2; ++i) assert(queries[i].releases == 1);
    for (int i = 0; i < TS_COUNT; ++i) assert(!s.ts[i] && !s.issued[i]);
    assert(!s.disjoint && !s.freq);
}

static void TestReset() {
    Arm();
    Row* allocation = s.rows;
    s.cur.eyeCpu[0] = 12.5;
    s.cur.draws[1] = 34;
    Trace_Reset();
    assert(!s.on && !s.dev && s.rows == allocation);
    assert(s.cur.eyeCpu[0] == 0 && s.cur.draws[1] == 0);
    CheckAllReleased();
    Trace_Reset(); // idempotent, and still retains the reusable rows allocation
    assert(s.rows == allocation);
    for (int i = 0; i < TS_COUNT + 2; ++i) assert(queries[i].releases == 1);
    std::puts("Trace_Reset: trace/device cleared, all queries and issued flags released, rows retained");
}

static void TestGpuWaitFailure() {
    Arm();
    IDirect3DDevice9* device = s.dev;
    s.cur.gpuEye[0] = 1;
    s.cur.gpuEye[1] = 2;
    s.cur.gpuFrame = 3;
    s.cur.eyeCpu[0] = 4;
    Trace_AfterGpuWait(false);
    assert(s.on && s.dev == device); // CPU tracing continues
    assert(s.cur.gpuEye[0] == -1 && s.cur.gpuEye[1] == -1 && s.cur.gpuFrame == -1);
    assert(s.cur.eyeCpu[0] == 4);
    CheckAllReleased();
    std::puts("Trace_AfterGpuWait(false): GPU data invalidated and queries discarded, CPU trace retained");
}

static void TestIssueFailures() {
    Arm();
    static_cast<FakeQuery*>(s.ts[0])->issueResult = D3DERR_DEVICELOST;
    assert(!Stamp(TS_EYE0_BEGIN));
    assert(!s.issued[TS_EYE0_BEGIN]);
    static_cast<FakeQuery*>(s.ts[0])->issueResult = S_OK;
    assert(Stamp(TS_EYE0_BEGIN) && s.issued[TS_EYE0_BEGIN]);

    Arm();
    static_cast<FakeQuery*>(s.freq)->issueResult = D3DERR_DEVICELOST;
    Trace_BeforeGpuWait();
    CheckAllReleased(); // a partially issued window cannot be read or reused
    assert(s.on);

    Arm();
    static_cast<FakeQuery*>(s.ts[TS_FRAME_END])->issueResult = E_FAIL;
    Trace_BeforeGpuWait();
    CheckAllReleased();
    std::puts("Stamp/BeforeGpuWait: failed Issue never marks data valid and partial windows are released");
}

static void TestSimulationAccounting() {
    Arm();
    uintptr_t begin = (uintptr_t)gameAddressPadding;
    uintptr_t end = begin + sizeof(gameAddressPadding);
    if (begin >= kSimStepCount || end <= kSimTime + sizeof(float)) {
        std::fprintf(stderr, "trace fixtures out of range: %p..%p, game %p..%p\n",
                     (void*)begin, (void*)end, (void*)kSimStepCount, (void*)(kSimTime + 4));
        std::abort();
    }
    *(float*)kSimTime = 10.0f + 8.0f / 180.0f;
    *(uint32_t*)kSimStepCount = 18;
    s.lastSim = 10.0f;
    s.lastStep = 10;
    s.n = 0;
    double phases[PROF_COUNT] = {};
    Trace_Frame(phases, PROF_COUNT, 1.0 / 22.5, 0.0);
    assert(s.n == 1);
    assert(fabsf(s.rows[0].simStep - 8.0f / 180.0f) < 0.000001f);
    assert(s.rows[0].physicsSteps == 8);
    *(uint32_t*)kSimStepCount = 21;
    s.cur = Row{};
    Trace_Frame(phases, PROF_COUNT, 1.0 / 22.5, 0.0);
    assert(s.rows[1].physicsSteps == 3);
    std::puts("Trace_Frame: physics steps use the game's actual simulation counter");
}

static void TestSuccessfulWindow() {
    Arm();
    static_cast<FakeQuery*>(s.freq)->value = 1000000;
    static_cast<FakeQuery*>(s.ts[TS_EYE0_BEGIN])->value = 100;
    static_cast<FakeQuery*>(s.ts[TS_EYE0_END])->value = 200;
    static_cast<FakeQuery*>(s.ts[TS_EYE1_BEGIN])->value = 300;
    static_cast<FakeQuery*>(s.ts[TS_EYE1_END])->value = 500;
    static_cast<FakeQuery*>(s.ts[TS_FRAME_END])->value = 700;
    Trace_AfterGpuWait(true);
    assert(s.cur.gpuEye[0] > 0.099 && s.cur.gpuEye[0] < 0.101);
    assert(s.cur.gpuEye[1] > 0.199 && s.cur.gpuEye[1] < 0.201);
    assert(s.cur.gpuFrame > 0.599 && s.cur.gpuFrame < 0.601);
    for (int i = 0; i < TS_COUNT; ++i) assert(!s.issued[i]);
    assert(static_cast<FakeQuery*>(s.disjoint)->issues == 1); // next window begun only after a successful read
    ReleaseQueries();
    std::puts("Trace_AfterGpuWait(true): timestamp math and next-window Issue remain intact");
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    TestReset();
    TestGpuWaitFailure();
    TestIssueFailures();
    TestSimulationAccounting();
    TestSuccessfulWindow();
    ReleaseQueries();
    std::free(s.rows);
    s.rows = nullptr;
    std::puts("frametrace reset tests passed");
    return 0;
}
