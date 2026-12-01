#include "../src/telemetry.cpp"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

Config g_cfg;
double Now() { return 0; }
void Log(const char*, ...) {}

struct Suspension { void** vt; };
static Suspension suspension;
static float loads[4];
static bool grounded[4];

static unsigned THISCALL NumWheels(void*) { return 4; }
static bool THISCALL WheelOnGround(void*, unsigned i) { return grounded[i]; }
static float THISCALL WheelLoad(void*, unsigned i) { return loads[i]; }

int main() {
    void* vt[32] = {};
    vt[2] = (void*)&NumWheels;
    vt[6] = (void*)&WheelLoad;
    vt[9] = (void*)&WheelOnGround;
    suspension.vt = vt;
    memset(grounded, 1, sizeof(grounded));

    Telemetry t = {};
    loads[0] = NAN;
    loads[1] = INFINITY;
    SampleWheelLoads(&suspension, t);
    assert(t.frontOnGround == 2);
    assert(t.frontLoadEach[0] == 0.0f && t.frontLoadEach[1] == 0.0f);
    assert(isfinite(t.frontLoad) && t.frontLoad == 0.0f);

    t = {};
    loads[0] = 4000;
    loads[1] = 5000;
    SampleWheelLoads(&suspension, t);
    assert(t.frontLoadEach[0] == 4000 && t.frontLoadEach[1] == 5000 && t.frontLoad == 9000);

    t = {};
    loads[0] = -100;
    grounded[1] = false;
    SampleWheelLoads(&suspension, t);
    assert(t.frontOnGround == 1 && t.frontLoadEach[0] == 0.0f && t.frontLoad == 0.0f);
    puts("telemetry tests passed");
}
