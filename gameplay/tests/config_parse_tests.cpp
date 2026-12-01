// Exercise production numeric parsing and clutch/grip configuration without the game.
// Including common.cpp lets the static INI readers use an isolated temporary file.
#include "../src/common.cpp"
#include <assert.h>
#include <stdio.h>

static char testIni[MAX_PATH];

static void ResetIni() {
    FILE* file = fopen(testIni, "wb");
    assert(file);
    assert(fclose(file) == 0);
}

static void Put(const char* section, const char* key, const char* value) {
    assert(WritePrivateProfileStringA(section, key, value, testIni));
}

static void Near(const char* what, float got, float expected) {
    if (fabsf(got - expected) > 0.000001f)
        fprintf(stderr, "%s: got %.9g, expected %.9g\n", what, got, expected);
    assert(fabsf(got - expected) <= 0.000001f);
}

static void FloatValue(const std::string& text, float expected) {
    float got = ParseFloat(text, 37.25f);
    if (got != expected)
        fprintf(stderr, "ParseFloat(\"%s\"): got %.9g, expected %.9g\n", text.c_str(), got, expected);
    assert(got == expected);
}

static void IntValue(const std::string& text, int expected) {
    int got = ParseInt(text, 37);
    if (got != expected)
        fprintf(stderr, "ParseInt(\"%s\"): got %d, expected %d\n", text.c_str(), got, expected);
    assert(got == expected);
}

static void TestParseHelpers() {
    FloatValue("1.25", 1.25f);
    FloatValue(" \t+1.25e2\r\n", 125.0f);
    FloatValue("-2.5", -2.5f);
    FloatValue(".5", 0.5f);
    FloatValue("0", 0.0f);
    IntValue("42", 42);
    IntValue(" \t-2147483648\r\n", std::numeric_limits<int>::min());
    IntValue("+2147483647", std::numeric_limits<int>::max());
    IntValue("0012", 12);
    IntValue("0", 0);

    for (const char* bad : {"", " \t\r\n", "junk", "1.25junk", "1 2", "1.2.3", ".", "e10",
                            "nan", "-NAN(payload)", "inf", "-Infinity", "3.5e38", "1e10000", "1e-10000"})
        FloatValue(bad, 37.25f);
    for (const char* bad : {"", " \t\r\n", "junk", "12px", "1 2", "1.5", "0x10", "--1",
                            "2147483648", "-2147483649", "999999999999999999999999999999"})
        IntValue(bad, 37);

    // A conversion stopping at an embedded NUL has not consumed the std::string.
    FloatValue(std::string("1.5\0junk", 8), 37.25f);
    FloatValue(std::string("1.5\0", 4), 37.25f);
    IntValue(std::string("12\0junk", 7), 37);
    IntValue(std::string("12\0", 3), 37);

    // A stale errno from an earlier conversion must not reject a valid value.
    errno = ERANGE;
    FloatValue("2.5", 2.5f);
    errno = ERANGE;
    IntValue("25", 25);
}

static void TestIniReaders() {
    ResetIni();
    assert(ReadFloat("Clutch", "Deadzone", 0.125f) == 0.125f);
    assert(ReadInt("Engine", "LogPhysics", -7) == -7);

    for (const char* bad : {"", "junk", "0.25tail", "0.1 2", "nan", "inf", "1e10000"}) {
        Put("Clutch", "Deadzone", bad);
        assert(ReadFloat("Clutch", "Deadzone", 0.125f) == 0.125f);
    }
    for (const char* bad : {"", "junk", "12tail", "1 2", "2147483648", "-2147483649"}) {
        Put("Engine", "LogPhysics", bad);
        assert(ReadInt("Engine", "LogPhysics", -7) == -7);
    }
    Put("Clutch", "Deadzone", "0.25 ; existing inline comment");
    Put("Engine", "LogPhysics", "-12 ; existing inline comment");
    assert(ReadFloat("Clutch", "Deadzone", 0.125f) == 0.25f);
    assert(ReadInt("Engine", "LogPhysics", -7) == -12);
}

static void TestLoadConfigNumbers() {
    ResetIni();
    Put("General", "Enabled", "0tail");
    Put("General", "LogInputs", "1tail");
    Put("Clutch", "Released", "junk");
    Put("Clutch", "Deadzone", "0.2tail");
    Put("Clutch", "Strength", "0.75tail");
    Put("Shifter", "RequireClutch", "junk");
    Put("Physics", "LogPhysics", "2tail");
    g_cfg = Config{};
    LoadConfig();
    assert(g_cfg.enabled && !g_cfg.logInputs); // malformed values use defaults, not atoi's zero
    assert(g_cfg.clutchReleased == -1);
    Near("malformed Deadzone default", g_cfg.deadzone, 0.04f);
    Near("malformed Strength default", g_cfg.strength, 1.0f);
    assert(g_cfg.requireClutch && g_cfg.logPhysics == 0);

    ResetIni();
    Put("General", "Enabled", "0");
    Put("General", "LogInputs", "1");
    Put("Clutch", "Released", "-123");
    Put("Clutch", "Deadzone", "0.25");
    Put("Clutch", "Strength", "1.5");
    Put("Shifter", "RequireClutch", "0");
    Put("Physics", "LogPhysics", "2");
    g_cfg = Config{};
    LoadConfig();
    assert(!g_cfg.enabled && g_cfg.logInputs);
    assert(g_cfg.clutchReleased == -123);
    assert(g_cfg.deadzone == 0.25f && g_cfg.strength == 1.5f);
    assert(!g_cfg.requireClutch && g_cfg.logPhysics == 2);
}

static void TestLegacyGripBalance() {
    float grip = 0.8f, balance = 0.1f;
    ResetIni();
    assert(!LegacyGripBalance("Physics", testIni, &grip, &balance));
    Near("empty legacy grip", grip, 0.8f);
    Near("empty legacy balance", balance, 0.1f);

    Put("Physics", "FrontGrip", "1.4");
    Put("Physics", "RearGrip", "1.0");
    grip = 0.8f; balance = 0.0f;
    assert(LegacyGripBalance("Physics", testIni, &grip, &balance));
    Near("legacy grip", grip, 0.96f);
    Near("legacy balance", balance, 0.4f / 2.4f);

    ResetIni();
    Put("Physics", "GripBalance", "0.2");
    Put("Physics", "FrontGrip", "1.4");
    grip = 0.8f; balance = 0.1f;
    assert(!LegacyGripBalance("Physics", testIni, &grip, &balance));
    Near("modern legacy grip", grip, 0.8f);
    Near("modern legacy balance", balance, 0.1f); // explicit modern key wins

    ResetIni();
    Put("Physics", "FrontGrip", "1.2");
    grip = 1.0f; balance = 0.0f;
    assert(LegacyGripBalance("Physics", testIni, &grip, &balance));
    Near("single legacy grip", grip, 1.1f);
    Near("single legacy balance", balance, 0.2f / 2.2f);

    for (const char* bad : {"", "junk", "1.2tail", "nan", "inf", "1e10000"}) {
        ResetIni();
        Put("Physics", "FrontGrip", bad);
        Put("Physics", "RearGrip", "0.8");
        grip = 1.0f; balance = 0.0f;
        assert(LegacyGripBalance("Physics", testIni, &grip, &balance));
        Near("malformed legacy front grip", grip, 0.9f); // malformed front falls back to 1.0
        Near("malformed legacy front balance", balance, 0.2f / 1.8f);
    }
    ResetIni();
    Put("Physics", "FrontGrip", "1.2");
    Put("Physics", "RearGrip", "nan");
    grip = 1.0f; balance = 0.0f;
    assert(LegacyGripBalance("Physics", testIni, &grip, &balance));
    Near("malformed legacy rear grip", grip, 1.1f);
    Near("malformed legacy rear balance", balance, 0.2f / 2.2f);

    ResetIni();
    Put("Physics", "FrontGrip", "2");
    Put("Physics", "RearGrip", "0.5");
    grip = 0.8f; balance = 0.0f;
    assert(LegacyGripBalance("Physics", testIni, &grip, &balance));
    Near("clamped legacy grip", grip, 0.8f);
    Near("clamped legacy balance", balance, 0.5f);
}

static void CheckBitePair(float start, float end) {
    assert(std::isfinite(start) && std::isfinite(end));
    assert(start >= 0.0f && start <= 1.0f);
    assert(end >= 0.0f && end < start);
    constexpr float tolerance = 2.0f * std::numeric_limits<float>::epsilon();
    assert(start - end >= 0.02f - tolerance);
}

static void LoadBitePair(const char* startText, const char* endText, float expectedStart, float expectedEnd) {
    ResetIni();
    if (startText) Put("Clutch", "BiteStart", startText);
    if (endText) Put("Clutch", "BiteEnd", endText);
    g_cfg = Config{};
    LoadConfig();
    Near("BiteStart", g_cfg.biteStart, expectedStart);
    Near("BiteEnd", g_cfg.biteEnd, expectedEnd);
    CheckBitePair(g_cfg.biteStart, g_cfg.biteEnd);
}

static void TestBitePair() {
    const Config defaults;
    LoadBitePair(nullptr, nullptr, defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.70", "0.20", 0.70f, 0.20f);

    // Every pair the normal UI can produce (0.05 steps, at least 0.05 apart) is preserved exactly.
    for (int start = 1; start <= 20; ++start) {
        for (int end = 0; end <= 19; ++end) {
            if (end > start - 1) continue;
            char startText[16], endText[16];
            snprintf(startText, sizeof(startText), "%.2f", start * 0.05);
            snprintf(endText, sizeof(endText), "%.2f", end * 0.05);
            LoadBitePair(startText, endText, start / 20.0f, end / 20.0f);
        }
    }

    LoadBitePair("0.95", "0.93", 0.95f, 0.93f); // valid hand-edited minimum decimal span
    LoadBitePair("0.70", "0.68", 0.70f, 0.68f);
    LoadBitePair("0.05", "0", 0.05f, 0.0f);
    LoadBitePair("1", "0.95", 1.0f, 0.95f);
    LoadBitePair("1.1", "0.2", 1.0f, 0.2f); // finite endpoints retain the existing clamping behavior

    LoadBitePair("0.95", "0.99", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.70", "1", defaults.biteStart, defaults.biteEnd); // confirmed hand-edit bug
    LoadBitePair("0.70", "1.1", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("1", "1", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("1", "0.99", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.5", "0.5", defaults.biteStart, defaults.biteEnd); // zero span
    LoadBitePair("0", "0", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.01", "0", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.70", "0.69", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("-0.1", "0.2", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("nan", "0.9", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.9", "inf", 0.9f, defaults.biteEnd);
    LoadBitePair("junk", "junk", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("1e10000", "1e10000", defaults.biteStart, defaults.biteEnd);
    LoadBitePair(nullptr, "1", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("1", nullptr, 1.0f, defaults.biteEnd);
    LoadBitePair(nullptr, "0.75", defaults.biteStart, defaults.biteEnd);
    LoadBitePair("0.75", nullptr, 0.75f, defaults.biteEnd);

    ResetIni();
    g_cfg = Config{};
    g_cfg.biteStart = 0.6f;
    g_cfg.biteEnd = 0.1f;
    LoadConfig();
    Near("inherited BiteStart", g_cfg.biteStart, 0.6f);
    Near("inherited BiteEnd", g_cfg.biteEnd, 0.1f);
    CheckBitePair(g_cfg.biteStart, g_cfg.biteEnd);
}

int main() {
    char temp[MAX_PATH];
    assert(GetTempPathA(MAX_PATH, temp));
    assert(GetTempFileNameA(temp, "gcp", 0, testIni));
    assert(DeleteFileA(testIni));
    strcpy(s_ini, testIni); // keep all test settings away from the game and source INI
    ResetIni();

    TestParseHelpers();
    TestIniReaders();
    TestLoadConfigNumbers();
    TestLegacyGripBalance();
    TestBitePair();

    assert(DeleteFileA(testIni));
    puts("configuration parse regression tests passed");
    return 0;
}
