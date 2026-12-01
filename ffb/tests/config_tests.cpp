#include "../src/common.cpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void ExpectFloat(float actual, float expected) {
    uint32_t actualBits, expectedBits;
    memcpy(&actualBits, &actual, sizeof(actualBits));
    memcpy(&expectedBits, &expected, sizeof(expectedBits));
    assert(actualBits == expectedBits);
}

int main() {
    char dir[MAX_PATH], path[MAX_PATH];
    assert(GetTempPathA(MAX_PATH, dir) > 0);
    assert(GetTempFileNameA(dir, "ffb", 0, path));
    FILE* f = fopen(path, "w");
    assert(f);
    fputs("[FFB]\nGood=1.25\nNegative=-0.5\nNaN=nan\nInfinity=inf\nOverflow=1e999\nJunk=garbage\nTrailing=2.5junk\n", f);
    fclose(f);
    strcpy(s_ini, path);
    ExpectFloat(ReadFloat("FFB", "Good", 0.6f), 1.25f);
    ExpectFloat(ReadFloat("FFB", "Negative", 0.6f), -0.5f);
    ExpectFloat(ReadFloat("FFB", "NaN", 0.6f), 0.6f);
    ExpectFloat(ReadFloat("FFB", "Infinity", 0.6f), 0.6f);
    ExpectFloat(ReadFloat("FFB", "Overflow", 0.6f), 0.6f);
    ExpectFloat(ReadFloat("FFB", "Junk", 0.6f), 0.6f);
    ExpectFloat(ReadFloat("FFB", "Trailing", 0.6f), 0.6f);
    ExpectFloat(ReadFloat("FFB", "Missing", 0.6f), 0.6f);
    DeleteFileA(path);
    puts("config tests passed");
}
