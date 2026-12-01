// Exercise the production profile paths without installing hooks or accessing game memory.
#include "../src/physics.cpp"
#include <assert.h>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

Config g_cfg;
static char root[MAX_PATH], ini[MAX_PATH];
static char buf[64];
void Log(const char*, ...) {}
double Now() { assert(false && "profiles must not simulate the game"); return 0; }
void* Game_PlayerInterface(void*) { assert(false); return nullptr; }
InputSnapshot Input_Get() { assert(false); return {}; }
CarCharacter Cars_Character(const char*, float, bool) { assert(false); return {}; }
bool LegacyGripBalance(const char*, const char*, float*, float*) { return false; }
bool Telemetry_Shown() { return false; }
float ParseFloat(const std::string& text, float def) {
    const char* begin = text.c_str();
    char* end = nullptr;
    errno = 0;
    float value = strtof(begin, &end);
    while (end && end < begin + text.size() && std::isspace(static_cast<unsigned char>(*end))) ++end;
    if (end == begin || errno == ERANGE || !std::isfinite(value) || end != begin + text.size()) return def;
    return value;
}
const char* ModDir() { return root; }
const char* IniPath() { return ini; }
void IniSave_Flush() {}
void IniSave_Queue(const std::vector<IniWrite>& writes) {
    for (const auto& w : writes)
        assert(WritePrivateProfileStringA(w.section.c_str(), w.key.empty() ? nullptr : w.key.c_str(),
                                         w.erase || w.key.empty() ? nullptr : w.value.c_str(), w.file.c_str()));
}

int main() {
    char temp[MAX_PATH];
    assert(GetTempPathA(MAX_PATH, temp));
    assert(GetTempFileNameA(temp, "nfw", 0, root));
    assert(DeleteFileA(root));
    assert(CreateDirectoryA(root, nullptr));
    strcat(root, "\\");
    snprintf(ini, sizeof(ini), "%snfsmw_gameplay.ini", root);
    assert(WritePrivateProfileStringA("Physics", "PremadeGroups", "1", ini));
    assert(WritePrivateProfileStringA("Group.Test", "Cars", "clio", ini));
    assert(WritePrivateProfileStringA("Group.Test", "RealWeight", "0", ini));
    assert(WritePrivateProfileStringA("Group.Bad", "Cars", "badgroup", ini));
    assert(WritePrivateProfileStringA("Group.Bad", "RealWeight", "nan", ini));
    assert(WritePrivateProfileStringA("Group.Bad", "Grip", "1.25junk", ini));
    assert(WritePrivateProfileStringA("Group.Bad", "Character", "inf", ini));
    assert(WritePrivateProfileStringA("Group.Bad", "SuspensionFirmness", "-5", ini));
    assert(WritePrivateProfileStringA("Car.bad", "RealWeight", "NaN", ini));
    assert(WritePrivateProfileStringA("Car.bad", "Grip", "2junk", ini));
    assert(WritePrivateProfileStringA("Car.bad", "SuspensionFirmness", "1.25", ini));
    assert(WritePrivateProfileStringA("Smoke.bad", "Back", "not-a-number", ini));
    assert(WritePrivateProfileStringA("Car.legacy", "Grip", "1", ini));

    int entries = 0;
    const char complete[] = "One\0Two\0";
    ForEachIniString(complete, sizeof(complete), [&](const char* value) {
        assert(std::strcmp(value, entries++ ? "Two" : "One") == 0);
    });
    assert(entries == 2);
    const char truncated[] = {'O', 'n', 'e'};
    ForEachIniString(truncated, sizeof(truncated), [&](const char*) { assert(false); });
    alignas(uintptr_t) uint8_t body[sizeof(uintptr_t)] = {};
    uintptr_t otherVtable[16] = {};
    Field<uintptr_t>(body, 0) = (uintptr_t)otherVtable;
    assert(!IsVehicleBody(body));
    for (uintptr_t vtable : kRBVehicleVtables) {
        Field<uintptr_t>(body, 0) = vtable;
        assert(IsVehicleBody(body));
    }
    assert(Physics_IsPerCar(&g_cfg.realWeight));
    Physics_SetCar("clio");
    assert(g_cfg.realWeight == 0 && Physics_Section() == "Group.Test");
    Physics_SetCar("badgroup");
    assert(g_cfg.realWeight == 1 && g_cfg.grip == 0.75f && g_cfg.character == 0.5f);
    assert(g_cfg.suspFirmness == 0.5f);
    Physics_SetCar("bad");
    assert(g_cfg.realWeight == 1 && g_cfg.grip == 0.75f && g_cfg.suspFirmness == 1.25f);
    assert(g_cfg.engineSmokeBack == 0.0f);
    Physics_SetCar("shared");
    std::string badProfile = Physics_ExportCar("bad");
    assert(GetPrivateProfileIntA("Values", "RealWeight", -1, badProfile.c_str()) == 1);
    assert(GetPrivateProfileStringA("Values", "Grip", "", buf, sizeof(buf), badProfile.c_str()) > 0);
    assert(std::fabs(strtof(buf, nullptr) - 0.75f) < 0.0001f);
    assert(GetPrivateProfileStringA("Values", "SuspensionFirmness", "", buf, sizeof(buf), badProfile.c_str()) > 0);
    assert(std::fabs(strtof(buf, nullptr) - 1.25f) < 0.0001f);
    assert(DeleteFileA(badProfile.c_str()));
    Physics_SetCar("legacy");
    assert(g_cfg.realWeight == 1); // Missing key inherits Shared, not the previous group.
    Physics_SetCar("shared");
    assert(g_cfg.realWeight == 1);
    Physics_SetCar("clio");
    assert(g_cfg.realWeight == 0);
    std::string group = Physics_ExportGroup("Test");
    assert(GetPrivateProfileIntA("Values", "RealWeight", -1, group.c_str()) == 0);
    assert(WritePrivateProfileStringA("Values", "RealWeight", "1", group.c_str()));
    Physics_ImportProfile("Group - Test.ini");
    assert(g_cfg.realWeight == 1);
    g_cfg.realWeight = 0;
    Physics_UseOwn();
    assert(GetPrivateProfileIntA("Car.clio", "RealWeight", -1, ini) == 0);
    std::string car = Physics_ExportCar("clio");
    assert(GetPrivateProfileIntA("Values", "RealWeight", -1, car.c_str()) == 0);
    assert(WritePrivateProfileStringA("Values", "RealWeight", "1", car.c_str()));
    Physics_ImportProfile("Car - clio.ini");
    assert(g_cfg.realWeight == 1);
    Physics_SetCar("shared");
    assert(g_cfg.realWeight == 1);
    Physics_SetCar("clio");
    assert(g_cfg.realWeight == 1); // Imported value survives reloading the car's section.
    Physics_SetCar("shared");
    std::string invalid = ProfileDir() + "Group - Invalid.ini";
    assert(WritePrivateProfileStringA("Profile", "Kind", "Group", invalid.c_str()));
    assert(WritePrivateProfileStringA("Profile", "Name", "Invalid", invalid.c_str()));
    assert(WritePrivateProfileStringA("Values", "Cars", "invalidcar", invalid.c_str()));
    assert(WritePrivateProfileStringA("Values", "RealWeight", "NaN", invalid.c_str()));
    assert(WritePrivateProfileStringA("Values", "Grip", "1.2junk", invalid.c_str()));
    assert(WritePrivateProfileStringA("Values", "Character", "2", invalid.c_str()));
    assert(Physics_ImportProfile("Group - Invalid.ini").find("Imported:") == 0);
    Physics_SetCar("invalidcar");
    assert(g_cfg.realWeight == 1 && g_cfg.grip == 0.75f && g_cfg.character == 1.0f);
    assert(DeleteFileA(invalid.c_str()));
    assert(DeleteFileA(group.c_str()));
    assert(DeleteFileA(car.c_str()));
    assert(RemoveDirectoryA(ProfileDir().c_str()));
    assert(DeleteFileA(ini));
    root[strlen(root) - 1] = 0;
    assert(RemoveDirectoryA(root));
    puts("physics profile regression tests passed");
}