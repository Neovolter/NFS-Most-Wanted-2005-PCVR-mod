// Focused, headless tests for the UI's HWND hook lifecycle and preview interaction guards.
// ui.cpp is included directly so its internal lifecycle helpers can be exercised without a D3D device.
#include "../src/common.h"
#include <d3d9.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include "imgui.h"

static HWND g_failSetHwnd = nullptr;
static LONG_PTR WINAPI TestSetWindowLongPtrA(HWND hwnd, int index, LONG_PTR value) {
    if (hwnd == g_failSetHwnd) {
        SetLastError(ERROR_ACCESS_DENIED);
        return 0;
    }
    return ::SetWindowLongPtrA(hwnd, index, value);
}
#undef SetWindowLongPtrA
#define SetWindowLongPtrA TestSetWindowLongPtrA
#include "../src/ui.cpp"
#undef SetWindowLongPtrA
#define SetWindowLongPtrA SetWindowLongA

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return false; \
} } while (0)
#define CHECK_HWND(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return nullptr; \
} } while (0)

Config g_cfg;
static int g_logCount = 0;
static int g_popTiresCount = 0;
void Log(const char*, ...) { ++g_logCount; }
void Note(const std::string&) {}
double Now() { return 1.0; }
const char* GameDir() { return ""; }
const char* ModDir() { return ""; }
const char* IniPath() { return ""; }
void ConfigFile(const char* name, char* out, bool) {
    std::snprintf(out, 260, "%s", name ? name : "");
}
std::vector<IniWrite> g_savedWrites;
void IniSave_Queue(const std::vector<IniWrite>& writes) {
    g_savedWrites.insert(g_savedWrites.end(), writes.begin(), writes.end());
}
void IniSave_Flush() {}
InputSnapshot Input_Get() { return {}; }
void Input_BeginCapture() {}
void Input_CancelCapture() {}
void Input_SetTyping(bool) {}
bool Input_Captured(std::string*, int*) { return false; }
void Input_SetBinding(std::string& field, const std::string& value) { field = value; }
EngineStatus Game_Engine() { return {}; }
HudStatus Game_Hud() { return {}; }
void* Game_PlayerInterface(void*) { return nullptr; }
void Game_SetMenuOpen(bool) {}
void Game_PopTires() { ++g_popTiresCount; }
void Game_PlayMoment(uint32_t) {}
bool Telemetry_Shown() { return false; }
void Telemetry_Frame(bool) {}
void Telemetry_Draw(IDirect3DDevice9*, int, int) {}
std::vector<std::string> Cars_PlayerModels() { return {}; }
std::string Cars_DisplayName(const std::string& model) { return model; }
const CarCharacter& Cars_Character() { static CarCharacter value{}; return value; }
float Physics_DefaultEngineSmokeBack() { return 0.5f; }
void Physics_Frame() {}
void Physics_DropCar() {}
const char* Physics_Car() { return ""; }
const char* Physics_CarGroup() { return ""; }
bool Physics_OwnSettings() { return false; }
const CarCharacter& Physics_Character() { static CarCharacter value{}; return value; }
std::string Physics_Section() { return {}; }
void Physics_UseShared() {}
void Physics_UseOwn() {}
void Physics_UseGroup(const std::string&) {}
static std::vector<std::string> g_testGroups;
std::vector<std::string> Physics_Groups() { return g_testGroups; }
std::vector<std::string> Physics_GroupCars(const std::string&) { return {}; }
std::string Physics_NewGroup() { return {}; }
float Physics_GroupValue(const std::string&, const float*) { return 0.0f; }
void Physics_SetGroupValue(const std::string&, const float*, float) {}
const char* Physics_RenameGroup(const std::string&, const std::string&) { return ""; }
bool Physics_CarHasOwn(const std::string&) { return false; }
void Physics_DeleteGroup(const std::string&) {}
std::string Physics_ProfileDir() { return {}; }
std::string Physics_ExportGroup(const std::string&) { return {}; }
std::string Physics_ExportCar(const std::string&) { return {}; }
std::vector<PhysicsProfile> Physics_Profiles() { return {}; }
std::string Physics_ImportProfile(const std::string&) { return {}; }
void Physics_SetInGroup(const std::string&, const std::string&, bool) {}
bool Physics_IsPerCar(const void*) { return false; }
void Physics_EraseOldKeys(std::vector<IniWrite>*) {}
namespace draw2d {
float TextWidth(const char*) { return 0.0f; }
void Quad(float, float, float, float, D3DCOLOR) {}
void Text(float, float, const char*, D3DCOLOR) {}
void BuildFont(Font&, int) {}
void UseFont(const Font&) {}
void ShadowText(float, float, const char*, D3DCOLOR, float) {}
void Flush(IDirect3DDevice9*, int, int) {}
}

struct WindowCalls { int count = 0; };
static LRESULT CALLBACK OriginalA(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_APP) {
        auto* calls = reinterpret_cast<WindowCalls*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        if (calls) ++calls->count;
        return 11;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
static LRESULT CALLBACK OriginalB(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_APP) {
        auto* calls = reinterpret_cast<WindowCalls*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        if (calls) ++calls->count;
        return 22;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HWND MakeMessageWindow(const char* name, WNDPROC proc, WindowCalls& calls) {
    WNDCLASSA wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = name;
    CHECK_HWND(RegisterClassA(&wc) != 0);
    HWND hwnd = CreateWindowExA(0, name, "", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    CHECK_HWND(hwnd != nullptr);
    SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&calls));
    return hwnd;
}

static bool TestWindowLifecycle() {
    CHECK(s_im.hookedWnd == nullptr);
    for (const auto& hook : s_mouseHooks) CHECK(hook.hwnd == nullptr);

    WindowCalls callsA, callsB, callsC;
    HWND a = MakeMessageWindow("UiLifecycleTestA", OriginalA, callsA);
    HWND b = MakeMessageWindow("UiLifecycleTestB", OriginalB, callsB);
    HWND c = MakeMessageWindow("UiLifecycleTestC", OriginalA, callsC);
    WNDPROC originalA = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(a, GWLP_WNDPROC));
    WNDPROC originalB = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(b, GWLP_WNDPROC));
    CHECK(originalA && originalB && originalA != originalB);

    HookMouseWindow(a);
    CHECK(s_im.hookedWnd == a);
    CHECK(FindMouseHook(a) && FindMouseHook(a)->origProc == originalA);
    CHECK(SendMessageA(a, WM_APP, 0, 0) == 11);
    CHECK(callsA.count == 1 && callsB.count == 0);

    HookMouseWindow(b);
    CHECK(s_im.hookedWnd == b);
    CHECK(GetWindowLongPtrA(a, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(originalA));
    CHECK(GetWindowLongPtrA(b, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&MenuWndProc));
    CHECK(SendMessageA(b, WM_APP, 0, 0) == 22);
    CHECK(callsB.count == 1);

    // A failed install must leave both windows on their original procedures.
    g_failSetHwnd = a;
    HookMouseWindow(a);
    CHECK(s_im.hookedWnd == nullptr);
    CHECK(GetWindowLongPtrA(b, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(originalB));
    CHECK(GetWindowLongPtrA(a, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(originalA));
    CHECK(!FindMouseHook(a));
    g_failSetHwnd = nullptr;

    HookMouseWindow(a);
    CHECK(s_im.hookedWnd == a);
    CHECK(GetWindowLongPtrA(b, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(originalB));
    CHECK(SendMessageA(a, WM_APP, 0, 0) == 11);
    CHECK(SendMessageA(b, WM_APP, 0, 0) == 22);
    CHECK(callsA.count == 2 && callsB.count == 2);

    // If restoring the old hook fails, keep it active and abandon the reserved new hook.
    g_failSetHwnd = a;
    HookMouseWindow(b);
    CHECK(s_im.hookedWnd == a);
    CHECK(GetWindowLongPtrA(a, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&MenuWndProc));
    CHECK(GetWindowLongPtrA(b, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(originalB));
    CHECK(!FindMouseHook(b));
    g_failSetHwnd = nullptr;

    // An untracked MenuWndProc must not be chained recursively.
    CHECK(SetWindowLongPtr(c, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&MenuWndProc)) != 0);
    HookMouseWindow(c);
    CHECK(s_im.hookedWnd == a);
    CHECK(GetWindowLongPtrA(c, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&MenuWndProc));
    CHECK(SendMessageA(c, WM_APP, 0, 0) == 0);
    CHECK(callsC.count == 0);
    CHECK(SetWindowLongPtr(c, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(OriginalA)) != 0);

    CHECK(RestoreMouseWindow(a));
    CHECK(GetWindowLongPtrA(a, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(originalA));
    s_im.hookedWnd = nullptr;
    for (const auto& hook : s_mouseHooks) CHECK(hook.hwnd == nullptr);

    DestroyWindow(a);
    DestroyWindow(b);
    DestroyWindow(c);
    UnregisterClassA("UiLifecycleTestA", GetModuleHandleA(nullptr));
    UnregisterClassA("UiLifecycleTestB", GetModuleHandleA(nullptr));
    UnregisterClassA("UiLifecycleTestC", GetModuleHandleA(nullptr));
    return true;
}

struct PageLayout {
    ImVec2 start;
    float fullW = 0.0f;
    float rowH = 0.0f;
    float valueW = 0.0f;
    float spacing = 0.0f;
};
struct WidgetLayout {
    ImVec2 start;
    ImVec2 lastMin, lastMax;
    float frameH = 0.0f;
    float width = 0.0f;
    float spacing = 0.0f;
    float spacingX = 0.0f;
};

static int PageItem(int page, const char* key) {
    for (int i = page + 1; i < kNumItems && kItems[i].kind != PAGE; ++i)
        if (kItems[i].key && std::strcmp(kItems[i].key, key) == 0) return i;
    return -1;
}
static int PageByKey(const char* key) {
    for (int i = 0; i < kNumItems; ++i)
        if (kItems[i].kind == PAGE && std::strcmp(kItems[i].label, key) == 0) return i;
    return -1;
}
static int FirstPageKind(int page, Kind kind) {
    for (int i = page + 1; i < kNumItems && kItems[i].kind != PAGE; ++i)
        if (kItems[i].kind == kind) return i;
    return -1;
}
static PageLayout RenderPage(int page, bool focused, bool preview) {
    PageLayout layout;
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(640, 500), ImGuiCond_Always);
    ImGui::Begin("LifecyclePage", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    layout.start = ImGui::GetCursorScreenPos();
    layout.fullW = ImGui::GetContentRegionAvail().x;
    layout.spacing = ImGui::GetStyle().ItemSpacing.y;
    layout.rowH = roundf(ImGui::GetFrameHeight() + 8.0f);
    layout.valueW = roundf(layout.fullW * 0.4f);
    s_im.lastSel = s_menu.sel;
    s_im.lastPage = page;
    DrawPage(page, focused, preview, 1.0f);
    ImGui::End();
    ImGui::Render();
    return layout;
}
static void ClickPageAt(const PageLayout& layout, int page, bool focused, bool preview, ImVec2 point) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(point.x, point.y);
    ImGui::NewFrame();
    RenderPage(page, focused, preview);
    io.AddMouseButtonEvent(0, true);
    ImGui::NewFrame();
    RenderPage(page, focused, preview);
    io.AddMouseButtonEvent(0, false);
    ImGui::NewFrame();
    RenderPage(page, focused, preview);
}
static ImVec2 RowPoint(const PageLayout& layout, int page, int target) {
    int row = 0;
    for (int i = page + 1; i < target; ++i)
        if (kItems[i].kind != HEADER) ++row;
    return ImVec2(layout.start.x + layout.rowH * 0.5f,
                  layout.start.y + row * (layout.rowH + layout.spacing) + layout.rowH * 0.5f);
}
static ImVec2 ResetPoint(const PageLayout& layout, int page, int target) {
    ImVec2 row = RowPoint(layout, page, target);
    float frameH = ImGui::GetFrameHeight();
    row.x = layout.start.x + layout.fullW - layout.valueW - 12.0f - frameH * 0.5f;
    return row;
}
static ImVec2 SliderPoint(const PageLayout& layout, int page, int target, float fraction) {
    ImVec2 row = RowPoint(layout, page, target);
    row.x = layout.start.x + layout.fullW - layout.valueW - 6.0f + layout.valueW * fraction;
    return row;
}
static ImVec2 TogglePoint(const PageLayout& layout, int page, int target) {
    ImVec2 row = RowPoint(layout, page, target);
    row.x = layout.start.x + layout.fullW - layout.valueW - 6.0f + ImGui::GetFrameHeight() * 0.76f;
    return row;
}
static ImVec2 LinkPoint(const PageLayout& layout, int page, int target) {
    ImVec2 row = RowPoint(layout, page, target);
    row.x = layout.start.x + layout.fullW - layout.valueW - 6.0f + layout.valueW * 0.2f;
    return row;
}

static WidgetLayout RenderWidget(int index, bool readOnly) {
    WidgetLayout layout;
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(420, 120), ImGuiCond_Always);
    ImGui::Begin("LifecycleWidget", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    layout.start = ImGui::GetCursorScreenPos();
    layout.width = ImGui::GetContentRegionAvail().x;
    layout.spacing = ImGui::GetStyle().ItemSpacing.y;
    layout.spacingX = ImGui::GetStyle().ItemSpacing.x;
    layout.frameH = ImGui::GetFrameHeight();
    ValueWidget(index, layout.width, 1.0f, readOnly);
    layout.lastMin = ImGui::GetItemRectMin();
    layout.lastMax = ImGui::GetItemRectMax();
    ImGui::End();
    ImGui::Render();
    return layout;
}
static void ClickWidgetAt(const WidgetLayout& layout, int index, bool readOnly, ImVec2 point) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(point.x, point.y);
    ImGui::NewFrame();
    RenderWidget(index, readOnly);
    io.AddMouseButtonEvent(0, true);
    ImGui::NewFrame();
    RenderWidget(index, readOnly);
    io.AddMouseButtonEvent(0, false);
    ImGui::NewFrame();
    RenderWidget(index, readOnly);
}

static bool TestNavigation() {
    for (int i = 0; i < kNumItems; ++i) {
        if (kItems[i].kind != LINK) continue;
        bool found = false;
        for (int j = 0; j < kNumItems; ++j)
            if (kItems[j].kind == PAGE && std::strcmp(kItems[j].label, kItems[i].section) == 0) found = true;
        CHECK(found);
    }

    const int vr = PageByKey("VR");
    CHECK(vr > 0);
    for (const char* child : {"ADJUST DASHBOARD", "TRIANGLE EDITOR"}) {
        s_menu = {};
        SetPage("VR");
        SetPage(child);
        CHECK(s_menu.page == PageByKey(child));
        GoBack();
        CHECK(s_menu.page == vr);
        int incoming = -1;
        for (int row : PageRows())
            if (kItems[row].kind == LINK && std::strcmp(kItems[row].section, child) == 0) incoming = row;
        CHECK(incoming > vr && s_menu.sel == incoming);
    }
    s_menu = {};
    SetPage("VR");
    GoBack();
    CHECK(s_menu.page == 0);
    int vrLink = -1;
    for (int row : PageRows())
        if (kItems[row].kind == LINK && std::strcmp(kItems[row].section, "VR") == 0) vrLink = row;
    CHECK(vrLink > 0 && s_menu.sel == vrLink);

    s_menu = {};
    SetPage("PHYSICS");
    SetPage("GROUPS");
    GoBack();
    CHECK(s_menu.page == PageByKey("PHYSICS"));
    GoBack();
    CHECK(s_menu.page == 0);
    return true;
}

static bool TestModalStateNavigation() {
    const int controls = PageByKey("CONTROLS");
    const int bind = PageItem(controls, "Accelerate");
    const int vr = PageByKey("VR");
    s_menu = {};
    int vrLink = -1;
    for (int row : PageRows())
        if (kItems[row].kind == LINK && std::strcmp(kItems[row].section, "VR") == 0) vrLink = row;
    CHECK(controls >= 0 && bind > controls && vr > 0 && vrLink > 0);

    for (const char* child : {"ADJUST DASHBOARD", "TRIANGLE EDITOR"}) {
        s_menu = {};
        s_menu.open = true;
        s_menu.page = controls;
        s_menu.sel = bind;
        Change(bind, +1);
        CHECK(s_menu.capture == bind);

        Change(vrLink, +1);
        CHECK(s_menu.page == vr);
        CHECK(s_menu.capture == -1);

        int childLink = -1;
        for (int row : PageRows())
            if (kItems[row].kind == LINK && std::strcmp(kItems[row].section, child) == 0) childLink = row;
        CHECK(childLink > vr);
        Change(childLink, +1);
        CHECK(s_menu.page == PageByKey(child));

        InputSnapshot in;
        UpdateMenu(in, true);
        in.menuNav[2] = 1;
        UpdateMenu(in, true);
        CHECK(s_menu.page == vr);
    }

    const int groups = PageByKey("GROUPS");
    const int rename = PageItem(groups, "GroupRename");
    CHECK(groups >= 0 && rename > groups);
    g_testGroups = {"TestGroup"};
    g_cfg.classicMenu = false;
    s_menu = {};
    s_menu.open = true;
    s_menu.page = groups;
    s_menu.sel = rename;
    s_menu.group = "TestGroup";
    Change(rename, +1);
    CHECK(s_menu.renaming == rename && s_typed.active);

    Change(vrLink, +1);
    CHECK(s_menu.page == vr);
    CHECK(s_menu.renaming == -1 && !s_typed.active);
    g_testGroups.clear();
    return true;
}

// The mirrors' reflection shader switch: F4 > VR has a row for [VR] MirrorShaders, the same key the
// mod's ini ships, and it is one of the rows a page reset leaves alone: it says how the game is
// played rather than a taste, and a VR build that cannot patch the game would otherwise rewrite the
// player's setting. It is still in [VR]'s default list, the value the running mod provides, so the
// row's own reset arrow has somewhere to go.
static bool TestMirrorShadersRow() {
    const int vr = PageByKey("VR");
    const int row = PageItem(vr, "MirrorShaders");
    CHECK(row > vr);
    CHECK(std::strcmp(kExt[VR_MIRRORSHADERS].key, "MirrorShaders") == 0);
    CHECK(kExt[VR_MIRRORSHADERS].mod == MOD_VR);
    CHECK(kExt[VR_MIRRORSHADERS].def == 1.0f);
    CHECK(std::strcmp(kExt[VR_REARVIEWEVERY].key, "RearViewEvery") == 0);
    CHECK(kExt[VR_REARVIEWEVERY].def == 2.0f);
    CHECK(ExtIndex(kItems[row].value) == VR_MIRRORSHADERS);
    CHECK(KeptOnReset(kItems[row]));
    // Closing the menu saves every setting whose row is on some page. If the running mod did not
    // hand over has only the menu's placeholder (here: the shipped default), so it must not be
    // written: a VR build without the patch would read 1 back as the player having asked for it.
    g_savedWrites.clear();
    Save();
    bool written = false;
    for (const IniWrite& w : g_savedWrites)
        if (std::strcmp(w.key.c_str(), "MirrorShaders") == 0) written = true;
    CHECK(!written);
    return true;
}
static bool TestPreviewReadOnly() {
    const int engine = PageByKey("ENGINE");
    const int wear = PageItem(engine, "EngineWear");
    const int heat = PageItem(engine, "HeatUp");
    const int reset = FirstPageKind(engine, RESET);
    CHECK(engine >= 0 && wear > engine && heat > wear && reset > engine);
    for (int i = engine + 1; i < reset; ++i) CHECK(kItems[i].kind != HEADER);

    int category = -1;
    for (int i = 1; i < engine && kItems[i].kind != PAGE; ++i)
        if (kItems[i].kind == LINK && std::strcmp(kItems[i].section, "ENGINE") == 0) category = i;
    CHECK(category > 0);
    const Config defaults;
    g_cfg = defaults;
    g_cfg.heatUp = defaults.heatUp + 0.2f;
    const float customHeat = g_cfg.heatUp;
    s_menu = {};
    s_menu.page = engine;
    s_menu.sel = category; // The main-page category, which must remain selected.
    s_menu.dirty = false;

    ImGui::NewFrame();
    PageLayout layout = RenderPage(engine, false, true);
    ImVec2 row = RowPoint(layout, engine, wear);
    ClickPageAt(layout, engine, false, true, row);
    CHECK(s_menu.sel == category);

    ImVec2 toggle = TogglePoint(layout, engine, wear);
    ClickPageAt(layout, engine, false, true, toggle);
    CHECK(g_cfg.engineWear == defaults.engineWear);
    CHECK(!s_menu.dirty);

    ClickPageAt(layout, engine, false, true, SliderPoint(layout, engine, heat, 0.9f));
    CHECK(g_cfg.heatUp == customHeat);
    CHECK(!s_menu.dirty);

    ClickPageAt(layout, engine, false, true, ResetPoint(layout, engine, wear));
    CHECK(g_cfg.engineWear == defaults.engineWear);
    CHECK(!s_menu.dirty);

    const int back = engine + 1;
    ClickPageAt(layout, engine, false, true, LinkPoint(layout, engine, back));
    CHECK(s_menu.page == engine);
    CHECK(s_menu.sel == category);
    CHECK(!s_menu.dirty);

    // Opening the same page must retain all normal controls.
    s_menu.sel = category;
    ClickPageAt(layout, engine, true, false, toggle);
    CHECK(g_cfg.engineWear != defaults.engineWear);
    CHECK(s_menu.sel == wear);
    CHECK(s_menu.dirty);

    ClickPageAt(layout, engine, true, false, SliderPoint(layout, engine, heat, 0.9f));
    CHECK(g_cfg.heatUp != customHeat);
    CHECK(s_menu.sel == heat);

    ClickPageAt(layout, engine, true, false, ResetPoint(layout, engine, wear));
    CHECK(g_cfg.engineWear == defaults.engineWear);

    ClickPageAt(layout, engine, true, false, LinkPoint(layout, engine, back));
    CHECK(s_menu.page == 0);
    CHECK(s_menu.sel == category);

    const int action = PageItem(PageByKey("MENU AND TESTING"), "PopTires");
    const int bind = PageItem(PageByKey("CONTROLS"), "Accelerate");
    CHECK(action > 0 && bind > 0);
    s_menu = {};
    s_menu.page = 0;
    s_menu.sel = action;
    g_popTiresCount = 0;

    ImGui::NewFrame();
    WidgetLayout widget = RenderWidget(action, true);
    CHECK(widget.lastMax.x > widget.lastMin.x);
    ClickWidgetAt(widget, action, true, ImVec2((widget.lastMin.x + widget.lastMax.x) * 0.5f,
                                              (widget.lastMin.y + widget.lastMax.y) * 0.5f));
    CHECK(s_menu.page == 0);
    CHECK(!s_menu.dirty);
    CHECK(g_popTiresCount == 0);
    ClickWidgetAt(widget, action, false, ImVec2((widget.lastMin.x + widget.lastMax.x) * 0.5f,
                                               (widget.lastMin.y + widget.lastMax.y) * 0.5f));
    CHECK(g_popTiresCount == 1);

    s_menu = {};
    g_cfg.throttle = "test-throttle";
    const std::string boundThrottle = g_cfg.throttle;
    ImGui::NewFrame();
    widget = RenderWidget(bind, true);
    float clearW = widget.frameH;
    ImVec2 bindButton(widget.start.x + (widget.width - clearW - widget.spacingX) * 0.5f,
                      widget.start.y + widget.frameH * 0.5f);
    ClickWidgetAt(widget, bind, true, bindButton);
    CHECK(s_menu.capture == -1);
    CHECK(g_cfg.throttle == boundThrottle);
    CHECK(!s_menu.dirty);

    ImGui::NewFrame();
    widget = RenderWidget(bind, false);
    ClickWidgetAt(widget, bind, false, bindButton);
    CHECK(s_menu.capture == bind);
    ImGui::NewFrame();
    widget = RenderWidget(bind, false);
    ImVec2 clearButton((widget.lastMin.x + widget.lastMax.x) * 0.5f,
                       (widget.lastMin.y + widget.lastMax.y) * 0.5f);
    ClickWidgetAt(widget, bind, false, clearButton);
    CHECK(g_cfg.throttle == boundThrottle);
    s_menu.capture = -1;
    ImGui::NewFrame();
    widget = RenderWidget(bind, false);
    ClickWidgetAt(widget, bind, false, clearButton);
    CHECK(g_cfg.throttle != boundThrottle);
    CHECK(s_menu.dirty);
    return true;
}

int main() {
    if (!TestWindowLifecycle()) return 1;
    std::puts("PASS HWND hook ownership, switching, failures, and self-chain guard");

    if (!TestNavigation()) return 2;
    std::puts("PASS menu link integrity and deterministic back navigation");

    if (!TestModalStateNavigation()) return 3;
    std::puts("PASS page navigation cancels binding capture and rename state");

    if (!TestMirrorShadersRow()) return 3;
    std::puts("PASS the mirrors' reflection shader switch and its page reset");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    ImFont* font = io.Fonts->AddFontDefault();
    io.Fonts->Build();
    ImGui::StyleColorsDark();
    s_im.small = s_im.body = s_im.title = font;

    if (!TestPreviewReadOnly()) return 2;
    std::puts("PASS preview read-only controls and opened-page interaction");
    ImGui::DestroyContext();
    return 0;
}
