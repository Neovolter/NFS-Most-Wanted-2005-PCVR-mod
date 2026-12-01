// Standalone regression tests for the real icon-pack parser and writer.
#include "../src/iconpack.cpp"
#include <assert.h>

#define CHECK(condition)                                                           \
    do {                                                                           \
        if (!(condition)) {                                                        \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__,       \
                    #condition);                                                   \
            return false;                                                          \
        }                                                                          \
    } while (0)

namespace {

const uint64_t kExpectedValidFingerprint = 0x8b31daa8a912d0aeull;  // Pre-fix writer output.

uint64_t Fingerprint(const Bytes& data) {
    uint64_t hash = 1469598103934665603ull;
    for (uint8_t byte : data) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}

bool WriteBytes(const std::string& path, const Bytes& data) {
    FILE* file = fopen(path.c_str(), "wb");
    if (!file) return false;
    bool ok = fwrite(data.data(), 1, data.size(), file) == data.size();
    return fclose(file) == 0 && ok;
}

struct TempGame {
    std::string root;

    TempGame() {
        char name[96];
        snprintf(name, sizeof(name), "build\\iconpack-tests-%lu-%lu",
                 (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount());
        root = std::string(name) + "\\";
        assert(CreateDirectoryA(root.c_str(), nullptr));
        assert(CreateDirectoryA((root + "FRONTEND").c_str(), nullptr));
        assert(CreateDirectoryA((root + "scripts").c_str(), nullptr));
    }

    ~TempGame() {
        DeleteFileA((root + "FRONTEND\\FrontB.lzc").c_str());
        DeleteFileA((root + "scripts\\nfsmw_hud_icons.bin").c_str());
        DeleteFileA((root + "scripts\\nfsmw_hud_icons.bin.tmp").c_str());
        RemoveDirectoryA((root + "FRONTEND").c_str());
        RemoveDirectoryA((root + "scripts").c_str());
        RemoveDirectoryA(root.c_str());
    }

    std::string Source() const { return root + "FRONTEND\\FrontB.lzc"; }
    std::string Output() const { return root + "scripts\\nfsmw_hud_icons.bin"; }
};

Bytes MakeInfo(const char* name, uint32_t hash, uint32_t offset, uint32_t size) {
    Bytes info(124, 0);
    memcpy(info.data() + 0x0C, name, strlen(name));
    Put32(info, 0x24, hash);
    Put32(info, 0x30, offset);
    Put32(info, 0x38, size);
    return info;
}

Bytes MakeValidFront() {
    const uint32_t hashes[] = {0x11111111u, 0x22222222u};
    Bytes header(124, 0);
    memcpy(header.data() + 0x20, "FrontEndTextures.tpk", sizeof("FrontEndTextures.tpk") - 1);

    Bytes hashBytes, infoBytes, formatBytes;
    for (size_t i = 0; i < 2; ++i) {
        Bytes hash(8, 0);
        Put32(hash, 0, hashes[i]);
        hashBytes.insert(hashBytes.end(), hash.begin(), hash.end());
        Bytes info = MakeInfo(kIcons[i], hashes[i], i == 0 ? 0u : 4u, i == 0 ? 4u : 3u);
        infoBytes.insert(infoBytes.end(), info.begin(), info.end());
        Bytes format(32, i == 0 ? 0xA1 : 0xB2);
        formatBytes.insert(formatBytes.end(), format.begin(), format.end());
    }

    Bytes headerBody;
    Chunk(headerBody, 0x33310001, header);
    Chunk(headerBody, 0x33310002, hashBytes);
    Chunk(headerBody, 0x33310004, infoBytes);
    Chunk(headerBody, 0x33310005, formatBytes);

    const uint8_t pixels[] = {1, 2, 3, 4, 5, 6, 7};
    Bytes textureData(0x78 + sizeof(pixels), 0);
    memcpy(textureData.data() + 0x78, pixels, sizeof(pixels));
    Bytes dataHeader(24, 0);
    Put32(dataHeader, 8, 1);
    Put32(dataHeader, 12, 0x33333333u);
    Bytes dataBody;
    Chunk(dataBody, 0x33320001, dataHeader);
    Chunk(dataBody, 0x33320002, textureData);

    Bytes topBody;
    Chunk(topBody, 0xB3310000, headerBody);
    Chunk(topBody, 0xB3320000, dataBody);
    Bytes front;
    Chunk(front, 0xB3300000, topBody);
    return front;
}

struct Chunks {
    size_t top, topSize, header, infos, formats, data;
};

bool LocateChunks(Bytes& front, Chunks* chunks) {
    if (!Find(front, 0, front.size(), 0xB3300000, &chunks->top, &chunks->topSize)) return false;
    size_t topEnd = chunks->top + 8 + (size_t)chunks->topSize;
    uint32_t size;
    if (!Find(front, chunks->top + 8, topEnd, 0xB3310000, &chunks->header, &size)) return false;
    size_t headerEnd = chunks->header + 8 + (size_t)size;
    if (!Find(front, chunks->header + 8, headerEnd, 0x33310004, &chunks->infos, &size)) return false;
    if (!Find(front, chunks->header + 8, headerEnd, 0x33310005, &chunks->formats, &size)) return false;
    if (!Find(front, chunks->top + 8, topEnd, 0xB3320000, &chunks->data, &size)) return false;
    return true;
}

bool ExpectRejected(const Bytes& front, const char* label) {
    fprintf(stderr, "case: %s\n", label);
    TempGame game;
    CHECK(WriteBytes(game.Source(), front));
    std::string error;
    CHECK(!IconPack_Build(game.root, &error));
    CHECK(!error.empty());
    CHECK(GetFileAttributesA(game.Output().c_str()) == INVALID_FILE_ATTRIBUTES);
    return true;
}

bool TestFindZeroProgress() {
    fprintf(stderr, "case: Find zero-progress size\n");
    Bytes data(8, 0);
    Put32(data, 0, 0x12345678u);
    Put32(data, 4, 0xFFFFFFF8u);  // 32-bit off + 8 + size does not advance.
    size_t at = 99;
    uint32_t size = 99;
    CHECK(!Find(data, 0, data.size(), 0x12345678u, &at, &size));
    CHECK(at == 99 && size == 99);
    CHECK(!Find(data, 0, data.size(), 0xDEADBEEFu, &at, &size));
    CHECK(at == 99 && size == 99);
    return true;
}

bool TestFindBounds() {
    Bytes valid;
    Chunk(valid, 0, Bytes{});
    Chunk(valid, 0x2222u, Bytes{1, 2, 3, 4});
    size_t at = 99;
    uint32_t size = 99;
    CHECK(Find(valid, 0, valid.size(), 0x2222u, &at, &size));
    CHECK(at == 8 && size == 4);

    Bytes maximum(32, 0);
    Put32(maximum, 16, 0xABCDu);
    Put32(maximum, 20, UINT32_MAX);
    at = 99;
    size = 99;
    CHECK(!Find(maximum, 16, 32, 0xABCDu, &at, &size));
    CHECK(at == 99 && size == 99);

    Bytes truncated(12, 0);
    Put32(truncated, 0, 0x3333u);
    Put32(truncated, 4, 5);  // Only four payload bytes remain.
    CHECK(!Find(truncated, 0, truncated.size(), 0x3333u, &at, &size));
    truncated.resize(7);
    CHECK(!Find(truncated, 0, truncated.size(), 0x3333u, &at, &size));
    CHECK(!Find(valid, 4, 3, 0x2222u, &at, &size));
    CHECK(!Find(valid, 0, valid.size() + 1, 0x2222u, &at, &size));
    return true;
}

bool TestBuildMalformed() {
    Bytes front = MakeValidFront();
    Chunks chunks;
    CHECK(LocateChunks(front, &chunks));

    Bytes zeroProgress(8, 0);
    Put32(zeroProgress, 0, 0xB3300000u);
    Put32(zeroProgress, 4, 0xFFFFFFF8u);
    CHECK(ExpectRejected(zeroProgress, "top-level zero-progress size"));

    Bytes maximum(32, 0);
    Put32(maximum, 0, 0xB3300000u);
    Put32(maximum, 4, UINT32_MAX);
    memcpy(maximum.data() + 8, "FrontEndTextures.tpk", sizeof("FrontEndTextures.tpk") - 1);
    CHECK(ExpectRejected(maximum, "top-level maximum size"));

    Bytes truncated = front;
    truncated.pop_back();
    CHECK(ExpectRejected(truncated, "truncated top-level payload"));

    Bytes badHeader = front;
    Put32(badHeader, chunks.header + 4, UINT32_MAX);
    CHECK(ExpectRejected(badHeader, "wrapping nested header size"));

    Bytes fewerFormats = front;
    Put32(fewerFormats, chunks.formats + 4, 32);
    CHECK(ExpectRejected(fewerFormats, "two infos but one format"));

    Bytes partialFormat = front;
    Put32(partialFormat, chunks.formats + 4, 63);
    CHECK(ExpectRejected(partialFormat, "format length is not a multiple of 32"));

    Bytes fewerInfos = front;
    Put32(fewerInfos, chunks.infos + 4, 124);
    CHECK(ExpectRejected(fewerInfos, "one info but two formats"));

    Bytes wrappedOffset = front;
    Put32(wrappedOffset, chunks.infos + 8 + 0x30, UINT32_MAX);
    Put32(wrappedOffset, chunks.infos + 8 + 0x38, 8);
    CHECK(ExpectRejected(wrappedOffset, "wrapping texture offset"));

    Bytes wrappedSize = front;
    Put32(wrappedSize, chunks.infos + 8 + 0x38, UINT32_MAX);
    CHECK(ExpectRejected(wrappedSize, "maximum texture size"));

    Bytes shortDataPrefix = front;
    Put32(shortDataPrefix, chunks.data + 4, 0x77);
    CHECK(ExpectRejected(shortDataPrefix, "texture chunk shorter than its data prefix"));

    Bytes trailing = front;
    trailing.insert(trailing.end(), 16, 0xCC);
    Put32(trailing, chunks.top + 4, chunks.topSize + 16);
    Chunks trailingChunks;
    CHECK(LocateChunks(trailing, &trailingChunks));
    Put32(trailing, trailingChunks.infos + 8 + 0x30, 5);
    Put32(trailing, trailingChunks.infos + 8 + 0x38, 4);
    CHECK(ExpectRejected(trailing, "texture range crosses its data chunk"));
    return true;
}

bool TestValidPack() {
    fprintf(stderr, "case: valid pack output\n");
    TempGame game;
    CHECK(WriteBytes(game.Source(), MakeValidFront()));
    std::string error;
    CHECK(IconPack_Build(game.root, &error));
    Bytes output;
    CHECK(ReadFile(game.Output(), output));
    CHECK(output.size() == 1152);
    CHECK(Fingerprint(output) == kExpectedValidFingerprint);
    return true;
}

bool WriteValidOutput(const char* path) {
    TempGame game;
    if (!WriteBytes(game.Source(), MakeValidFront())) return false;
    std::string error;
    if (!IconPack_Build(game.root, &error)) {
        fprintf(stderr, "valid fixture failed: %s\n", error.c_str());
        return false;
    }
    Bytes output;
    if (!ReadFile(game.Output(), output)) return false;
    if (!CopyFileA(game.Output().c_str(), path, FALSE)) return false;
    printf("valid pack: %lu bytes, fnv1a64=%016llx\n", (unsigned long)output.size(),
           (unsigned long long)Fingerprint(output));
    return true;
}

bool RunAll() {
    return TestFindZeroProgress() && TestFindBounds() && TestBuildMalformed() && TestValidPack();
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && strcmp(argv[1], "--run-tests") == 0) return RunAll() ? 0 : 1;
    if (argc == 3 && strcmp(argv[1], "--valid-output") == 0)
        return WriteValidOutput(argv[2]) ? 0 : 1;
    if (argc != 1) {
        fprintf(stderr, "usage: iconpack_tests [--run-tests | --valid-output PATH]\n");
        return 2;
    }

    // The pre-fix zero-progress loop never returns. Keep the standalone test bounded,
    // including when it is run against the vulnerable parser.
    char executable[MAX_PATH];
    assert(GetModuleFileNameA(nullptr, executable, sizeof(executable)) != 0);
    std::string command = std::string("\"") + executable + "\" --run-tests";
    STARTUPINFOA startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    assert(CreateProcessA(executable, &command[0], nullptr, nullptr, TRUE, 0, nullptr,
                          nullptr, &startup, &process));
    CloseHandle(process.hThread);
    DWORD wait = WaitForSingleObject(process.hProcess, 3000);
    if (wait != WAIT_OBJECT_0) {
        if (wait == WAIT_TIMEOUT) {
            TerminateProcess(process.hProcess, 1);
            WaitForSingleObject(process.hProcess, 1000);
            fprintf(stderr, "iconpack regression child timed out\n");
        } else {
            fprintf(stderr, "iconpack regression child wait failed (%lu)\n",
                    (unsigned long)wait);
        }
        CloseHandle(process.hProcess);
        return 1;
    }
    DWORD code = 1;
    assert(GetExitCodeProcess(process.hProcess, &code));
    CloseHandle(process.hProcess);
    if (code != 0) {
        fprintf(stderr, "iconpack regression child failed with exit code %lu\n",
                (unsigned long)code);
        return 1;
    }
    puts("iconpack regression tests passed");
    return 0;
}
