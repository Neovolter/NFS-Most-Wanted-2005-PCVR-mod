// Standalone regression tests for the production binding parser.
#include "../src/devices.cpp"
#include <stdio.h>
#include <string>
#include <vector>

void Log(const char*, ...) {}

static int checks = 0;
static int failures = 0;

static void Expect(bool condition, const std::string& what) {
    ++checks;
    if (!condition) {
        ++failures;
        fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

static void ExpectKey(const std::string& text, int expected) {
    const int actual = ParseKeyName(text.c_str());
    Expect(actual == expected, "key '" + text + "': expected " + std::to_string(expected) +
                               ", got " + std::to_string(actual));
}

static void ExpectInvalidKey(const std::string& text) {
    ExpectKey(text, 0);
    std::vector<Binding> out;
    std::string err;
    const std::string binding = "key:" + text;
    const bool ok = ParseBindings(binding, out, &err);
    Expect(!ok && out.empty() && !err.empty(), "reject binding '" + binding + "'");
}

static Binding ParseSingle(const std::string& text, bool& ok, std::string& err) {
    std::vector<Binding> out;
    ok = ParseBindings(text, out, &err) && out.size() == 1;
    return ok ? out[0] : Binding{};
}

static void ExpectBinding(const std::string& text, BindKind kind, int joy, int index,
                          int povDir = 0, bool invert = false) {
    bool ok = false;
    std::string err;
    const Binding b = ParseSingle(text, ok, err);
    Expect(ok && err.empty() && b.kind == kind && b.joy == joy && b.index == index &&
           b.povDir == povDir && b.invert == invert,
           "parse '" + text + "'" + (ok ? "" : ": " + err));
}

static void ExpectInvalidBinding(const std::string& text) {
    std::vector<Binding> out;
    std::string err;
    const bool ok = ParseBindings(text, out, &err);
    Expect(!ok && out.empty() && !err.empty(), "reject binding '" + text + "'");
}

static void TestKeys() {
    for (const auto& key : kKeys) {
        ExpectKey(key.name, key.vk);
        std::string lower = key.name;
        for (char& ch : lower) ch = (char)tolower((unsigned char)ch);
        ExpectKey(lower, key.vk);
    }
    for (char ch : std::string("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"))
        ExpectKey(std::string(1, ch), toupper((unsigned char)ch));

    ExpectKey("0x01", 0x01);
    ExpectKey("0x1F", 0x1F);
    ExpectKey("0x20", 0x20);
    ExpectKey("0X41", 0x41);
    ExpectKey("0x5a", 0x5A);
    ExpectKey("0x7F", 0x7F);
    ExpectKey("0xff", 0xFF);
    ExpectKey("0x00000041", 0x41);
    for (int n = 1; n <= 24; ++n) {
        ExpectKey("F" + std::to_string(n), VK_F1 + n - 1);
        ExpectKey("f" + std::to_string(n), VK_F1 + n - 1);
    }
    ExpectKey("F01", VK_F1); // Numeric forms with leading zeroes remain valid.
    ExpectKey("F", 'F');     // A single alphanumeric key remains valid.

    ExpectBinding("key:LSHIFT", BK_KEY, 0, VK_LSHIFT);
    ExpectBinding("KEY:space", BK_KEY, 0, VK_SPACE);
    ExpectBinding("key:a", BK_KEY, 0, 'A');
    ExpectBinding("key:F", BK_KEY, 0, 'F');
    ExpectBinding("key:0X41", BK_KEY, 0, 0x41);
    ExpectBinding("key:f24", BK_KEY, 0, VK_F24);

    Expect(ParseKeyName("0x41 ") == 0, "reject trailing whitespace in a direct key name");
    for (const char* text : {"", "0x", "0X", "0xZZ", "0x41junk", "0x+41",
                             "0x-1", "0x0", "0x00", "0x100", "0xFFFFFFFF",
                             "0x100000000", "0x999999999999999999999999999999999999",
                             "F0", "F25", "F1junk", "F24x", "F-1", "F+1",
                             "F999999999999999999999999999999999999", "A1", "!"})
        ExpectInvalidKey(text);
}

static void TestControls() {
    for (int joy : {0, 7}) {
        for (int axis = 0; axis < 8; ++axis) {
            const std::string name = kAxisNames[axis];
            ExpectBinding("joy" + std::to_string(joy) + ":" + name, BK_AXIS, joy, axis);
            ExpectBinding("JOY" + std::to_string(joy) + ":-" + name,
                          BK_AXIS, joy, axis, 0, true);
        }
        for (int button : {0, 1, 3, 127})
            ExpectBinding("joy" + std::to_string(joy) + ":b" + std::to_string(button),
                          BK_BUTTON, joy, button);
        for (int pov : {0, 3}) {
            static const char* dirs[] = {"up", "right", "down", "left"};
            for (int dir = 0; dir < 4; ++dir)
                ExpectBinding("joy" + std::to_string(joy) + ":pov" + std::to_string(pov) +
                              ":" + dirs[dir], BK_POV, joy, pov, dir);
        }
    }
    ExpectBinding("joy00:b003", BK_BUTTON, 0, 3);
    ExpectBinding("joy0:pov00:UP", BK_POV, 0, 0, 0);

    std::vector<Binding> out;
    std::string err;
    Expect(ParseBindings(" key:LSHIFT ,\tjoy0:b0, joy7:-s1, joy3:pov2:left ", out, &err) &&
           out.size() == 4 && err.empty(), "parse comma-separated bindings with whitespace");
    if (out.size() == 4) {
        Expect(out[0].kind == BK_KEY && out[0].index == VK_LSHIFT, "first list binding");
        Expect(out[1].kind == BK_BUTTON && out[1].index == 0, "second list binding");
        Expect(out[2].kind == BK_AXIS && out[2].index == 7 && out[2].invert, "inverted list binding");
        Expect(out[3].kind == BK_POV && out[3].index == 2 && out[3].povDir == 3, "POV list binding");
    }
    Expect(ParseBindings("key:A,", out, &err) && out.size() == 1, "allow trailing list delimiter");
    Expect(ParseBindings(" , \t, ", out, &err) && out.empty(), "allow empty list entries");

    Binding axis;
    bool ok = false;
    axis = ParseSingle("joy7:-rz", ok, err);
    Expect(ok && BindingName(axis) == "joy7:-rz", "preserve axis inversion and formatting");
    axis = ParseSingle("joy3:pov2:left", ok, err);
    Expect(ok && BindingName(axis) == "joy3:pov2:left", "preserve POV formatting");
}

static void TestMalformedControls() {
    static const char* invalid[] = {
        "key:", "key:UNKNOWN", "key:Ajunk",
        "joy", "joyx:b0", "joy-1:b0", "joy+0:b0", "joy8:b0",
        "joy4294967296:b0", "joy999999999999999999999999999999999999:b0",
        "joy0junk:b0", "joy0b0", "joy0.b0", "joy0 :b0", "joy0::b0",
        "joy0:", "joy0:-", "joy0:--x", "joy0:xjunk", "joy0:x:extra",
        "joy0:b", "joy0:bjunk", "joy0:b-1", "joy0:b+1", "joy0:b128",
        "joy0:b2147483648", "joy0:b4294967295", "joy0:b4294967296",
        "joy0:b999999999999999999999999999999999999", "joy0:b3junk", "joy0:b3:extra",
        "joy0:pov", "joy0:povx:up", "joy0:pov-1:up", "joy0:pov4:up",
        "joy0:pov4294967296:up", "joy0:pov999999999999999999999999999999999999:up",
        "joy0:pov0", "joy0:pov0up", "joy0:pov0junk:up", "joy0:pov0::up",
        "joy0:pov0:diagonal", "joy0:pov0:upjunk", "joy0:pov0:up:right"
    };
    for (const char* text : invalid) ExpectInvalidBinding(text);

    std::vector<Binding> out;
    std::string err;
    const bool ok = ParseBindings("key:A,joy0:b3junk,joy1:x", out, &err);
    Expect(!ok && out.size() == 2 && !err.empty(), "retain valid entries around a malformed entry");
    if (out.size() == 2)
        Expect(out[0].kind == BK_KEY && out[1].kind == BK_AXIS, "mixed-list entry order");
}

int main() {
    TestKeys();
    TestControls();
    TestMalformedControls();
    printf("devices parse tests: %d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
