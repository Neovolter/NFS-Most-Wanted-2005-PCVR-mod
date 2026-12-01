// Exercise the production HUD lifetime guard and restoration with fake frontend objects.
#include "../src/hud.cpp"
#include <assert.h>
#include <new>
#include <unordered_map>

Config g_cfg;
volatile unsigned char gameAddressPadding[0x600000];
void Log(const char*, ...) {}
const char* GameDir() { return ""; }
static double g_now = 1.0;
double Now() { return g_now; }
HudStatus Game_Hud() { return {}; }
void Physics_Aids(bool* absActive, bool* tcActive) { *absActive = *tcActive = false; }
bool IconPack_Build(const std::string&, std::string*) { return false; }

static uint8_t* g_feng;
static uint8_t* g_currentPackage;
static unsigned g_colorCalls, g_textureCalls;
static std::unordered_map<uint8_t*, uint32_t> g_colors;

static uint8_t* __fastcall FakeFindPackage(void* feng, void*, const char* name) {
    assert(feng == g_feng);
    assert(strcmp(name, "HUD_Race.fng") == 0);
    return g_currentPackage;
}
static void __cdecl FakeSetColor(uint8_t* obj, uint32_t color) {
    auto found = g_colors.find(obj);
    assert(found != g_colors.end()); // a stale object must never reach an engine call
    found->second = color;
    ++g_colorCalls;
}
static uint32_t __cdecl FakeGetColor(uint8_t* obj) {
    auto found = g_colors.find(obj);
    assert(found != g_colors.end());
    return found->second;
}
static void __cdecl FakeSetTextureHash(uint8_t* obj, uint32_t hash) {
    assert(g_colors.count(obj) != 0);
    Field<uint32_t>(obj, kFO_Handle) = hash;
    ++g_textureCalls;
}
static uint32_t __cdecl FakeStringHash(const char* text) {
    uint32_t hash = 2166136261u;
    for (; *text; ++text) hash = (hash ^ (uint8_t)*text) * 16777619u;
    return hash;
}
static void* __cdecl FakeGetTextureInfo(uint32_t, int, int) { return nullptr; }

static void InstallEngineStubs() {
    const uintptr_t base = (uintptr_t)gameAddressPadding;
    const uintptr_t end = base + sizeof(gameAddressPadding);
    for (uintptr_t at : {kFEngInstance, kFindPackage, kSetColor, kGetColor, kSetTextureHash,
                         kStringHash, kGetTextureInfo, kSimTime})
        assert(base <= at && at + 5 <= end);

    auto jump = [](uintptr_t at, void* target) {
        DWORD old;
        assert(VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old));
        *(uint8_t*)at = 0xE9;
        *(int32_t*)(at + 1) = (int32_t)((uintptr_t)target - at - 5);
        assert(FlushInstructionCache(GetCurrentProcess(), (void*)at, 5));
    };
    jump(kFindPackage, (void*)&FakeFindPackage);
    jump(kSetColor, (void*)&FakeSetColor);
    jump(kGetColor, (void*)&FakeGetColor);
    jump(kSetTextureHash, (void*)&FakeSetTextureHash);
    jump(kStringHash, (void*)&FakeStringHash);
    jump(kGetTextureInfo, (void*)&FakeGetTextureInfo);

    static uint8_t fengStorage;
    g_feng = &fengStorage;
    *(uint8_t**)(uintptr_t)kFEngInstance = g_feng;
}

struct FakeObject {
    alignas(8) uint8_t data[0x100] = {};
    uint8_t bytes[0x100] = {};
    explicit FakeObject(int type) {
        Field<int>(bytes, kFO_Type) = type;
        Field<uint8_t*>(bytes, kFO_Data) = data;
        Field<uint32_t>(bytes, kFO_DataSize) = sizeof(data);
    }
};
static_assert(sizeof(FakeObject) == 0x200, "fake package layout");

static void LinkList(uint8_t* list, std::initializer_list<uint8_t*> objects) {
    Field<uint32_t>(list, 0) = (uint32_t)objects.size();
    uint8_t* previous = nullptr;
    for (uint8_t* obj : objects) {
        if (previous) Field<uint8_t*>(previous, kFO_Next) = obj;
        else Field<uint8_t*>(list, kML_Head) = obj;
        previous = obj;
    }
    Field<uint8_t*>(previous, kFO_Next) = nullptr;
    Field<uint8_t*>(list, kML_Head + 4) = previous;
}

// A package whose whole allocation becomes PAGE_NOACCESS after ReleaseToGuard. Any read or write
// through a saved pointer, including an engine callback, therefore fails the test immediately.
struct FakePackage {
    static constexpr size_t kSize = 0x4000;
    uint8_t* memory = nullptr;
    FakeObject* all[10] = {};
    FakeObject *pkg, *bar, *clone, *group, *car, *arrow, *spike, *heatIcon, *aid0, *aid1;

    FakePackage() {
        memory = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        assert(memory);
        pkg = new (memory + 0x000) FakeObject(0);
        bar = new (memory + 0x200) FakeObject(FE_MultiImage);
        clone = new (memory + 0x400) FakeObject(FE_MultiImage);
        group = new (memory + 0x600) FakeObject(FE_Group);
        car = new (memory + 0x800) FakeObject(FE_Image);
        arrow = new (memory + 0xA00) FakeObject(FE_Image);
        spike = new (memory + 0xC00) FakeObject(FE_Image);
        heatIcon = new (memory + 0xE00) FakeObject(FE_Image);
        aid0 = new (memory + 0x1000) FakeObject(FE_Image);
        aid1 = new (memory + 0x1200) FakeObject(FE_Image);
        FakeObject* objects[] = {pkg, bar, clone, group, car, arrow, spike, heatIcon, aid0, aid1};
        for (unsigned i = 0; i < 10; ++i) {
            assert((uint8_t*)objects[i] + sizeof(FakeObject) <= memory + kSize);
            all[i] = objects[i];
            g_colors[objects[i]->bytes] = 0;
        }
        Field<uintptr_t>(bar->bytes, 0) = kVtblMultiImage;
        LinkList(pkg->bytes + kPK_Objects, {bar->bytes, clone->bytes, group->bytes});
        LinkList(group->bytes + kFG_Children,
                 {car->bytes, arrow->bytes, spike->bytes, heatIcon->bytes, aid0->bytes, aid1->bytes});
        Field<float>(car->data, kOD_SizeX) = 20.0f;
        Field<float>(car->data, kOD_SizeY) = 10.0f;
        Field<float>(arrow->data, kOD_SizeX) = 4.0f;
        Field<float>(arrow->data, kOD_SizeY) = 4.0f;
        Field<uint32_t>(car->bytes, kFO_Handle) = 0x11111111;
        Field<uint32_t>(arrow->bytes, kFO_Handle) = 0x22222222;
    }

    void ReleaseToGuard() {
        if (!memory) return;
        if (!pkg) {
            assert(VirtualFree(memory, 0, MEM_RELEASE));
            memory = nullptr;
            return;
        }
        for (FakeObject* obj : all)
            if (obj) g_colors.erase(obj->bytes);
        uint8_t* address = memory;
        assert(VirtualFree(address, 0, MEM_RELEASE));
        void* guard = VirtualAlloc(address, kSize, MEM_RESERVE, PAGE_NOACCESS);
        assert(guard == address);
        memory = (uint8_t*)guard;
        pkg = nullptr;
    }

    ~FakePackage() { ReleaseToGuard(); }
};

struct FakeMeter {
    uint8_t bytes[0x60] = {};
};

static void InitMeter(FakeMeter& meter, FakePackage& package, bool withIcons = true) {
    Field<const char*>(meter.bytes, kSB_Package) = "HUD_Race.fng";
    Field<uint8_t*>(meter.bytes, kSB_Bar) = package.bar->bytes;
    Field<uint8_t*>(meter.bytes, kSB_Icon) = withIcons ? package.group->bytes : nullptr;
    Field<float>(meter.bytes, kSB_Iface + 8) = 0.25f;
}

static void SavePackage(FakeMeter& meter, FakePackage& package) {
    s = {};
    InitMeter(meter, package);
    g_currentPackage = package.pkg->bytes;
    s.meter = meter.bytes;
    s.bar = package.bar->bytes;
    s.list = package.pkg->bytes + kPK_Objects;
    s.pkg = package.pkg->bytes;
    s.pkgName = "HUD_Race.fng";
    s.clone = package.clone->bytes;
    s.iconList = package.group->bytes + kFG_Children;
    s.spike = package.spike->bytes;
    s.heatIcon = package.heatIcon->bytes;
    s.aid[0] = package.aid0->bytes;
    s.aid[1] = package.aid1->bytes;
    s.icon.push_back({package.car->bytes, 0x11111111, 0xFFA8A8A8});
    s.arrow = {package.arrow->bytes, 0x22222222, 0xFF102030};
    s.barColor = 0xFFE01E14;
    s.minAngle = 175.0f;
    s.applied = true;

    g_colors[package.bar->bytes] = 0xFF000001;
    g_colors[package.clone->bytes] = 0xFF000002;
    g_colors[package.car->bytes] = 0xFF000003;
    g_colors[package.arrow->bytes] = 0xFF000004;
    g_colors[package.spike->bytes] = 0xFF000005;
    g_colors[package.heatIcon->bytes] = 0xFF000006;
    g_colors[package.aid0->bytes] = 0xFF000007;
    g_colors[package.aid1->bytes] = 0xFF000008;
    Field<uint32_t>(package.car->bytes, kFO_Handle) = 0xDEADBEEF;
    Field<float>(package.bar->data, kMID_Rot) = 99.0f;
}

static void ResetCalls() { g_colorCalls = g_textureCalls = 0; }

static void AssertCleared() {
    assert(!s.meter && !s.bar && !s.list && !s.pkg && s.pkgName.empty());
    assert(!s.clone && !s.iconList && !s.spike && !s.heatIcon);
    assert(!s.aid[0] && !s.aid[1] && !s.arrow.img && s.icon.empty());
    assert(!s.applied && !s.failed);
}

static void TestValidRestore() {
    FakePackage package;
    FakeMeter meter;
    SavePackage(meter, package);
    assert(SavedHudAlive());
    ResetCalls();
    Restore(0.25f);
    assert(g_colorCalls == 8 && g_textureCalls == 1);
    assert(g_colors[package.bar->bytes] == s.barColor);
    assert(g_colors[package.car->bytes] == 0xFFA8A8A8);
    assert(g_colors[package.arrow->bytes] == 0xFF102030);
    assert(g_colors[package.clone->bytes] == WithAlpha(kHeatColor, 0.0f));
    assert(g_colors[package.spike->bytes] == 0 && g_colors[package.heatIcon->bytes] == 0);
    assert(g_colors[package.aid0->bytes] == 0 && g_colors[package.aid1->bytes] == 0);
    assert(Field<uint32_t>(package.car->bytes, kFO_Handle) == 0x11111111);
    assert(Field<float>(package.bar->data, kMID_Rot) == 131.25f);
    assert(!s.applied && s.pkg == package.pkg->bytes && s.bar == package.bar->bytes);
    ResetCalls();
    Restore(0.25f); // a completed restore remains a no-op
    assert(g_colorCalls == 0 && g_textureCalls == 0);
    s = {};
}

static void TestMissingOptionalOverlay() {
    FakePackage package;
    FakeMeter meter;
    SavePackage(meter, package);
    Field<uint8_t*>(package.bar->bytes, kFO_Next) = package.group->bytes; // clone left its list
    ResetCalls();
    Restore(0.25f);
    assert(g_colorCalls == 7 && g_textureCalls == 1 && !s.clone && !s.applied);
    assert(s.pkg == package.pkg->bytes && s.bar == package.bar->bytes);
    assert(g_colors[package.bar->bytes] == s.barColor);
    assert(g_colors[package.car->bytes] == 0xFFA8A8A8);
    assert(g_colors[package.arrow->bytes] == 0xFF102030);
    assert(g_colors[package.clone->bytes] == 0xFF000002); // skipped, not dereferenced
    s = {};
}

static void TestStalePackage(bool replaced) {
    FakePackage oldPackage;
    FakeMeter oldMeter;
    SavePackage(oldMeter, oldPackage);
    FakePackage replacement;
    FakeMeter newMeter;
    InitMeter(newMeter, replacement, false);
    g_currentPackage = replaced ? replacement.pkg->bytes : nullptr;
    oldPackage.ReleaseToGuard();

    ResetCalls();
    Restore(0.25f);
    assert(g_colorCalls == 0 && g_textureCalls == 0);
    AssertCleared();

    // Clearing meter/bar allows the real Setup path to adopt the replacement package.
    g_currentPackage = replacement.pkg->bytes;
    Setup(newMeter.bytes);
    assert(!s.failed && s.pkg == replacement.pkg->bytes && s.bar == replacement.bar->bytes);
    assert(s.list == replacement.pkg->bytes + kPK_Objects && !s.applied);
    s = {};
    g_currentPackage = nullptr;
}

static void TestInvalidOwnership() {
    for (int mode = 0; mode < 5; ++mode) {
        FakePackage package;
        FakeMeter meter;
        SavePackage(meter, package);
        void* guard = nullptr;
        if (mode == 0) s.list = (uint8_t*)(uintptr_t)kFEngInstance; // replaced/stale list
        if (mode == 1) Field<uint8_t*>(package.car->bytes, kFO_Next) = package.spike->bytes; // detached arrow
        if (mode == 2) Field<uintptr_t>(package.bar->bytes, 0) = 0; // replaced bar vtable
        if (mode >= 3) {
            guard = VirtualAlloc(nullptr, 0x1000, MEM_RESERVE, PAGE_NOACCESS);
            assert(guard);
            if (mode == 3) s.bar = (uint8_t*)guard; // freed bar in an otherwise live package
            else s.arrow.img = (uint8_t*)guard;     // freed required icon
        }
        ResetCalls();
        Restore(0.25f);
        assert(g_colorCalls == 0 && g_textureCalls == 0);
        AssertCleared();
        if (guard) assert(VirtualFree(guard, 0, MEM_RELEASE));
        s = {};
    }
}

static void TestPauseStillHidesLiveHud() {
    FakePackage package;
    FakeMeter meter;
    SavePackage(meter, package);
    *(volatile float*)(uintptr_t)kSimTime = 1.0f;
    g_now = 1.0;
    Hud_Frame(); // establish the moving-time baseline
    assert(g_colorCalls == 0);
    g_now = 1.2;
    ResetCalls();
    Hud_Frame();
    assert(g_colorCalls == 7 && g_textureCalls == 0 && s.applied);
    assert(g_colors[package.bar->bytes] == 0 && g_colors[package.clone->bytes] == 0);
    assert(g_colors[package.car->bytes] == 0 && g_colors[package.spike->bytes] == 0);
    assert(g_colors[package.heatIcon->bytes] == 0 && g_colors[package.aid0->bytes] == 0);
    assert(g_colors[package.aid1->bytes] == 0 && g_colors[package.arrow->bytes] == 0xFF000004);
    s = {};
}

int main() {
    InstallEngineStubs();
    g_cfg = Config{};
    TestValidRestore();
    TestMissingOptionalOverlay();
    TestStalePackage(false);
    TestStalePackage(true);
    TestInvalidOwnership();
    TestPauseStillHidesLiveHud();
    puts("HUD lifetime tests passed");
}
