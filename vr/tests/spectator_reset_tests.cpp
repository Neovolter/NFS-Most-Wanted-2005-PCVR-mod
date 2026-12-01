// Real-D3D9Ex regression: Reset releases the state block, not the reprojection pixel shader.
#include "../src/spectator.cpp"
#include <cassert>
#include <cstdarg>
#include <cstdio>

Config g_cfg;
void Log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    std::putchar('\n');
    va_end(args);
}

static void Good(HRESULT hr) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "D3D failure 0x%08lx\n", hr);
        std::fflush(stderr);
        std::abort();
    }
}

static IDirect3DTexture9* MakeTexture(IDirect3DDevice9* dev) {
    IDirect3DTexture9* texture = nullptr;
    Good(dev->CreateTexture(64, 64, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8,
                            D3DPOOL_DEFAULT, &texture, nullptr));
    D3DLOCKED_RECT lock;
    Good(texture->LockRect(0, &lock, nullptr, D3DLOCK_DISCARD));
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            static_cast<DWORD*>(lock.pBits)[y * (lock.Pitch / 4) + x] = D3DCOLOR_ARGB(255, 40, 100, 180);
    Good(texture->UnlockRect(0));
    return texture;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    constexpr UINT W = 64, H = 64;
    WNDCLASSA wc = {};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = "SpectatorResetTest";
    assert(RegisterClassA(&wc));
    HWND window = CreateWindowA(wc.lpszClassName, "Spectator Reset", WS_OVERLAPPEDWINDOW,
                                0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
    assert(window);
    IDirect3D9Ex* api = nullptr;
    Good(Direct3DCreate9Ex(D3D_SDK_VERSION, &api));
    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = W;
    pp.BackBufferHeight = H;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = window;
    pp.Windowed = TRUE;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9Ex* dev = nullptr;
    Good(api->CreateDeviceEx(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                             &pp, nullptr, &dev));

    g_cfg.spectatorMode[0] = 0;
    s_modeLoaded = false;
    s_mode = SpectatorMode::Smooth;
    IDirect3DTexture9* eye = MakeTexture(dev);
    SpectatorFrame frame = {};
    frame.eye[0] = frame.eye[1] = eye;
    frame.eyeRot[0] = frame.eyeRot[1] = {0, 0, 0, 1};
    frame.eyeTanX = frame.eyeTanY = frame.hmdTanX = frame.hmdTanY = 1;
    frame.bbWidth = W;
    frame.bbHeight = H;
    frame.stereo = true;
    Spectator_Draw(dev, frame);
    assert(s_reproject && s_state);
    IDirect3DPixelShader9* shader = s_reproject;

    Spectator_Reset();
    assert(!s_state && s_reproject == shader && !s_shaderFailed);
    eye->Release();
    eye = nullptr;
    Good(dev->Reset(&pp)); // the old state block must no longer keep a default-pool reference alive

    IDirect3DPixelShader9* bound = nullptr;
    Good(dev->SetPixelShader(shader));
    Good(dev->GetPixelShader(&bound));
    assert(bound == shader);
    bound->Release();
    Good(dev->SetPixelShader(nullptr));

    eye = MakeTexture(dev);
    frame.eye[0] = frame.eye[1] = eye;
    Spectator_Draw(dev, frame);
    assert(s_state && s_reproject == shader); // a fresh state block, the same surviving pixel shader
    eye->Release();
    Spectator_Release();
    assert(!s_state && !s_reproject && !s_shaderFailed);
    dev->Release();
    api->Release();
    DestroyWindow(window);
    std::puts("spectator Reset: state block released, pixel shader survived and was reused after a real Reset");
    return 0;
}
