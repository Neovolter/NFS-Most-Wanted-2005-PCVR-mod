# Testing brief — VR perf features (EyeMsaa + AdaptiveResolution)

**Code under test:** the current working tree on branch `arena/0ef3b5f1-nfs-most-wanted-2005-pcvr-mod`.
The two features are already implemented and **default-off** (shipped behaviour unchanged):
- `[VR] EyeMsaa` — caps MSAA on the eye/render target (`-1` inherit, `0` off, `2/4/8/16`). Applied at device (re)creation only; never adds MSAA.
- `[VR] AdaptiveResolution` — experimental; when the per-eye frame stays over the headset's frame budget, lowers `ResolutionScale` toward `AdaptiveMinScale`, recovers when headroom returns. Only acts with `Resolution=auto`.

**Acceptance bar (from the user):** default config must show **zero** visual/perf change; any quality trade happens only when the user explicitly opts in.

---

## 1. Environment (Windows 11 Pro 26H2)

- Visual Studio 2022 **Build Tools** (MSVC) + Windows SDK. `vr/build.cmd` auto-detects `vcvars32/64.bat`.
- Needle: git, 7-Zip/PowerShell.
- Game: **NFS Most Wanted 2005, speed.exe v1.3** (the mod hard-requires v1.3).
- **SunSet** shader mod installed — this is the heavy-shader workload the features are meant to help with; install it so the perf path is actually exercised.
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (`dinput8.dll`) for loading the mod.
- If the OS blocks the old game (admin / fullscreen-optimization quirks), run speed.exe as admin and set compatibility if needed — this is base setup, independent of the new code.

## 2. Curated toolchain (headless, no physical headset)

From the suggested list, the ones that actually fit Windows 11 26H2 and this task:

1. **elliotttate/OpenXR-Simulator** — *primary, required.* Registers as the active OpenXR runtime so the mod's 64-bit bridge (`nfsmw_vr_host.exe`) connects to a **simulated HMD**. This is what makes the whole VR path (and therefore `AdaptiveResolution`, which needs a headset frame budget from `Xr_DisplayHz()`) runnable without hardware. Configure it to report a realistic HMD: e.g. **90 Hz** refresh and **per-eye ≈ 1832×1920** (its `Xr_RecommendedSize`). Set the refresh higher (120/144 Hz) to tighten the budget and make `AdaptiveResolution` trigger faster.
2. **sachink1729/NFSMW-RL-Autodrive** — *required for load.* An autopilot that drives the car. Use it to (a) keep the scene rendering continuously, (b) keep SunSet's heavy shaders active, and (c) run long unattended sessions so the sustained-overrun counter (≈0.5 s) can step resolution down and later recover.
3. **s-b-repo/nfsmw-2005-sdk** and **s-b-repo/nfsmw-2005-re** — *optional, deep-debug only.* Use if `AdaptiveResolution` shows aspect/projection distortion: they let you inspect how the game reads resolution and sets its viewport/projection, to confirm the downscale stays aspect-correct.
4. **ox-runtime/ox** — *optional runtime alternative* to OpenXR-Simulator (only one active runtime at a time; the OpenXR loader picks it via the registry). Try only if the simulator misbehaves.
5. **FlexW/puppetxr** — *optional.* Could script headset pose/refresh changes; not needed since the simulator already covers refresh/resolution.

Do **not** need a real headset or manual play.

## 3. Build

From a "x64 Native Tools" or plain `cmd` in `vr/`:

```
cd vr
build.cmd
```

Expected output: `bin\d3d9.dll` (x86), `bin\nfsmw_vr_host.exe` (x64), `bin\nfsmw_crashdump.exe`.
If it fails, capture the full cl/link output — first thing to fix before any testing.

## 4. Deploy

Two install modes (README §Install):
- **ASI Loader (preferred):** copy `bin\d3d9.dll` → rename to **`nfsmw_vr.asi`**; place it and `nfsmw_vr.ini` in the game's `scripts\` folder. Place `bin\nfsmw_vr_host.exe` and `bin\nfsmw_crashdump.exe` **next to `speed.exe`** (the mod `CreateProcess`-launches the host from the game dir). Put `dinput8.dll` (Ultimate ASI Loader) next to `speed.exe`.
- **No loader:** rename `bin\d3d9.dll` → `d3d9.dll` and drop it + `nfsmw_vr.ini` next to `speed.exe`.

Use the **repo's `nfsmw_vr.ini`** (already documents the new keys, all off by default).

## 5. Logs you will read

- `nfsmw_vr.log` — next to `speed.exe` (the d3d9 proxy). Replaced each launch.
- `nfsmw_vr_host.log` — the 64-bit XR bridge.
- The proxy also calls `OutputDebugStringA`; capture with **DebugView** for live tracing.
- On crash: `nfsmw_vr_crash.log` + a `.dmp` next to `speed.exe`.

Key log strings to grep:
- EyeMsaa applied: `d3d9: eye/render-target MSAA capped to N samples ([VR] EyeMsaa)`
- Adaptive step: `d3d9: adaptive resolution -> 0.95 (eye WxH), frame X.Xms / budget Y.Yms`
- Perf summary: `perf: stereo Z.Z fps, target Y.Y Hz; ... budget overruns N (P.P%) ...`

## 6. Test matrix

Run each with the autopilot driving (SunSet active), ~5 min sessions, logging on.

| ID | Config (nfsmw_vr.ini) | Verify |
|----|------------------------|---------|
| **T0 baseline** | as shipped (EyeMsaa=-1, AdaptiveResolution=0) | Build runs; **no** "MSAA capped" and **no** "adaptive resolution" lines appear; note baseline fps/Hz. |
| **T1 EyeMsaa=0** | `EyeMsaa=0` | Log shows "capped to 0 samples"; image correct; fps >= T0 (MSAA off = cheaper). Restart game to apply. |
| **T2 EyeMsaa=N** | `EyeMsaa=2` then `4` then `8` (separate runs) | Each logs the matching cap; image correct; perf scales with sample count. |
| **T3 Adaptive** | `AdaptiveResolution=1`, `Resolution=auto` | Under sustained load (SunSet + high simulator refresh), log shows `adaptive resolution ->` stepping down toward `AdaptiveMinScale`, then climbing back when load eases. |

To make T3 trigger fast without a weak GPU: set the simulator to **120/144 Hz** (tight budget) and/or raise SunSet quality; or temporarily lower the `kSustain`/`kHysteresis` constants (30/120) in `vr/src/d3d9proxy.cpp` for the test build **(revert before shipping)**.

## 7. Debugging

- Launch `speed.exe`, then **Attach to Process** in VS: pick `speed.exe` (x86). The proxy is in-process, so breakpoints in `vr/src/d3d9proxy.cpp` work:
  - `AdjustPresentParams` — confirm the MSAA cap value and that it's only applied when `eyeMsaa >= 0`.
  - `UpdateAdaptiveResolution` — confirm it early-returns when `adaptiveResolution` is off or `resolution != "auto"`, and that `s_wrap->Reset` is reached only on a sustained miss.
  - `DeviceWrap::Reset` — watch the `real->Reset(pp)` **HRESULT** (logged as `d3d9: Reset -> 0x...`); non-zero is a failure to investigate.
- For the 64-bit host, attach to `nfsmw_vr_host.exe` (x64) and watch `nfsmw_vr_host.log`.
- Keep DebugView open for `OutputDebugStringA` lines.

## 8. Specific risk areas to confirm (from code review)

1. **Adaptive Reset called from inside `Present`** (`ProfFrame` → `UpdateAdaptiveResolution` → `s_wrap->Reset`). Watch for: crashes, "device lost", a frozen/hung game, or the next frame failing to render. The reset path is the same `DeviceWrap::Reset` the game uses for its own resizes, but it is triggered from a different call site here.
2. **Aspect preservation on adaptive downscale** — both eye dimensions scale by the same factor, so the image should get *lower-res, not stretched*. Capture screenshots before/after a step to confirm no distortion.
3. **EyeMsaa vs depth-stencil MSAA mismatch** at `CreateDeviceEx`/Reset — we only ever *lower* the back-buffer MSAA to a count the game already requested (so it's supported for the format). If the game created a depth-stencil at the higher count, device (re)creation could fail; the failed HRESULT in the log is the tell. `EyeMsaa=0` is the safest case to test first.
4. **XR hand-off after an adaptive resize** — after a resolution step the eye textures are recreated at the new size and re-shared with the host. Confirm the headset view does **not** go black and `nfsmw_vr_host.log` stays healthy after several steps.
5. **No-regression proof** — on T0, assert the new code is inert: zero "capped"/"adaptive" log lines and perf within noise of `main`.

## 9. Report back

- Build result (full output if it failed).
- Per-test table: did it run, observed log lines (quote them), fps/Hz, screenshots for T1–T3, any crash dumps.
- Explicit answers to the 5 risk items above.
- If a test fails, include the relevant `nfsmw_vr.log` / `nfsmw_vr_host.log` excerpts and the HRESULT.
