# AGENTS.md — vGPU 2D/3D Benchmarking & Performance Optimization Guide

This file governs multi-session agent work for **benchmarking and optimizing `vgpu3d`** across **GDI, Win32, OpenGL, Vulkan, DirectX (D2D/D3D9/D3D11/D3D12), and OpenCL** workloads (both 2D and 3D, console and RDP).

Read `AGENT-NOTES.md`, `README.md`, and the newest sections of `docs/STATUS.md` before making any architectural changes. All ground rules in `AGENT-NOTES.md` apply here.

---

## 1. Mission & Success Criteria

1. **Build a reproducible 2D + 3D + RDP vGPU benchmark suite** that measures both **speed** (throughput, FPS, frame-time `p50`/`p95`/`p99`) and **efficiency** (guest CPU %, host QEMU + `virgl_render_server` CPU %, host GPU utilization, BAR/shmem usage, frames-per-CPU-core).
2. **Capture a clean, verified baseline** on the current release build (console + RDP) with mid-run visual verification screenshots.
3. **Systematically optimize the driver stack** (KMD `viogpu3d.sys`, Mesa Venus `vulkan_virtio.dll`, Triton UMD `vgpu_d3d11.dll`, DXVK `dxvk_d3d11.dll` / `dxvk_dxgi.dll`) using a strict **profile → hypothesize → implement → measure → verify** loop.
4. **Zero regressions:** Every kept optimization must pass functional correctness, visual screenshot verification, and multi-cycle RDP stability with zero `dwm.exe`, `WUDFHost.exe`, or shell crashes.

---

## 2. Hard Constraints & Repo Hygiene

- **GPU isolation:** The VM must ONLY use its assigned VirtIO-GPU Venus render node (e.g. host iGPU). **Never** attach, probe, or disturb other host GPUs.
- **No personal data in git:** Never commit hostnames, IP addresses, usernames, passwords, SSH keys, MACs, UUIDs, local home paths, or private project filenames. Use environment variables (`VGPU_VM`, `VGPU_RDP_HOST`, `VGPU_SSH`, etc.). Check with `git grep` before any commit.
- **Branch discipline:**
  - Keep `fix/rdp-hardware-accel` clean for the upstream RDP PR.
  - Do all benchmarking and optimization work on a dedicated branch (e.g. `perf/benchmark-and-optimize`) branched from `fix/rdp-hardware-accel` (or `main`).
  - Commit only when explicitly asked; never push unprompted.
- **ABI & patch sync (from `AGENT-NOTES.md`):**
  - Keep `src/kmd3d/viogpu/shared/viogpum.h` and `upstream/triton/mesa/src/virtio/virtio-gpu/wddm_hw.h` identical (except `static __inline` vs `static inline`).
  - Keep `patches/triton-mesa-vgpu-m1.patch` and `patches/dxvk-vgpu.patch` in sync with `upstream/triton/mesa` and `upstream/dxvk` (`git diff --abbrev=8` for DXVK).
  - Never modify AI-restricted Mesa directories; follow `upstream/triton/mesa/AGENTS.md`.
- **Never leave guest RDP broken:** If a driver test causes RDP instability or crashes, revert/restore a known-good driver before ending the turn.

---

## 3. Build & Deploy Workflow

Cross-compilation runs inside the local `vgpu3d-builder` Docker image mounting the repo at `/workspace/driver`:

```bash
# Always benchmark RELEASE builds (never debug builds)
docker run --rm -u $(id -u):$(id -g) -v "$PWD:/workspace/driver" vgpu3d-builder bash -c '
  build/build_kmd3d.sh release /workspace/driver/src/kmd3d
  VGPU_RELEASE=1 build/build_triton_venus.sh
  build/build_dxvk.sh
  build/build_umd.sh
  build/build_tests.sh
'
```

- After any toolchain or Meson option change, delete `out/*-build*` before rebuilding.
- Deploy via `tools/windows/install.ps1` (test-signed catalog via `Inf2Cat.exe`, `pnputil /add-driver ... /install`), bumping `DriverVer` in `vgpu3d.inf` on every test build so Windows loads the new binaries cleanly.
- If a driver hot-swap resets QEMU's virtio-gpu device, start the VM, clear `VgpuBootGuard = 0` (`HKLM:\SYSTEM\CurrentControlSet\Services\VioGpu3D`) if tripped, and verify `Win32_VideoController` reports the expected `DriverVersion` with `Status = OK`.
- Always check whether the user has an active RDP session (`query session`) before rebooting or restarting the display adapter.

---

## 4. Phase 1 — Benchmark Suite Architecture (6-API Coverage)

Create a self-contained, automated benchmark harness (e.g. `tools/bench/` on the host + `tools/windows/bench-2d3d.ps1` + native microbenchmarks in `src/umd/vgpu_bench/`) that outputs machine-readable JSON/CSV results per run into `out/bench/<timestamp>-<tag>/` (git-ignored) across **all six APIs**:

### 4.1 GDI (2D Graphics Device Interface)
- **Primitives & fills:** `FillRect`, `PatBlt`, `Polyline`, `Polygon`, `Ellipse`, and `TextOutW` / `DrawTextW` (ops/sec & ms/frame).
- **Blits & alpha:** `BitBlt` (screen-to-screen & memory-DC-to-window), `StretchBlt`, and `AlphaBlend` (`1280x800` & `1920x1080`, ops/sec and MPixels/sec).
- **DIB upload/readback:** `SetDIBitsToDevice` / `StretchDIBits` and `GetDIBits` bandwidth (MB/s) at 64 KB, 1 MB, 4 MB, 16 MB.

### 4.2 Win32 (Windowing, Desktop Composition & RDP Delivery)
- **Window operations:** rapid window move, live resize, `ScrollWindowEx`, `InvalidateRect` + `UpdateWindow` repaint latency (`p50`/`p95`/`p99` ms).
- **DWM compositor stress:** `DwmFlush` pacing and N (4 & 12) concurrent animated Win32/DXGI windows composited by `dwm.exe` simultaneously.
- **Cross-session shared-surface latency:** create + export + open (`OpenSharedResource` / `OpenSharedResource1` / `VIOGPU_RES_RESOLVE_SHARED`) + destroy (`us/op`), same-session and Session N ↔ Session 0.
- **End-to-end RDP delivery:** headless `xfreerdp3` (`Xvfb`) measuring delivered FPS / frame-update latency during 2D Win32 scroll & 3D rotation, plus `WUDFHost.exe` + `dwm.exe` CPU overhead.

### 4.3 OpenGL (Zink + Gallium WGL)
- **Microbenchmarks (`src/umd/gltest` + custom GL bench):**
  - 2D/3D small draw-call rate (`glDrawElements` 1k / 5k / 10k calls/frame).
  - Texture upload (`glTexSubImage2D` / PBO) & readback (`glReadPixels`) bandwidth (MB/s).
  - `SwapBuffers` windowed & fullscreen FPS + frame-time `p50`/`p95`/`p99` + `tearcheck`.
- **Macro:** FurMark 2 (OpenGL), Unigine Valley / Heaven / Superposition (OpenGL) via `tools/windows/bench-release.ps1`.

### 4.4 Vulkan (Venus ICD)
- **Microbenchmarks (`src/umd/vgpulat`, `src/umd/vkcompute`, custom VK bench):**
  - Command buffer submit & timeline semaphore / fence round-trip latency (`us/submit`).
  - Draw-call & descriptor update throughput (1k / 5k / 10k draws/frame).
  - Host-visible `vkMapMemory` / staging buffer upload & readback bandwidth (MB/s) and BAR/shmem churn (`vkmapleak`).
  - WSI swapchain present throughput & frame pacing (`p50`/`p95`/`p99`).
- **Macro:** GravityMark (Vulkan), FurMark 2 (Vulkan).

### 4.5 DirectX (Direct2D, D3D9On12, D3D11, D3D12)
- **Direct2D (2D UI/CAD):** hardware D2D1 render target — lines, paths, rounded rects, DirectWrite text, bitmap blits (ops/sec & FPS).
- **D3D11 (Triton + DXVK) & D3D12 (Triton + vkd3d-proton):**
  - **Swapchain present:** windowed flip-model (`FLIP_DISCARD`) & blt-model (`blttest` / `DISCARD`), VSync off & on, `p50`/`p95`/`p99` + `tearcheck`.
  - **Draw-call rate:** 1k / 5k / 10k small indexed draws/frame (directly models CAD/PCB 3D views like Altium/Fusion).
  - **Dynamic buffer churn:** frequent constant-buffer & vertex-buffer `Map(WRITE_DISCARD)` / `UpdateSubresource` uploads (MB/s & calls/sec).
  - **State & pipeline overhead:** RT switches, blend/depth switches, cold & warm shader/pipeline creation latency.
  - **Fill-rate & geometry throughput:** high-overdraw pixel shader & high-vertex-count mesh (`d3d11test`, `d3d12test`, `readbacktest`).
- **D3D9 (D3D9On12):** `d3d9test` windowed & fullscreen FPS + frame pacing.
- **Macro / Real-World:** Unigine Heaven/Superposition (D3D11), GravityMark (D3D11/D3D12), 3DMark Steel Nomad (D3D12), and real-world 3D CAD viewport test inside RDP.

### 4.6 OpenCL (`clvk` ICD)
- **Microbenchmarks (`src/umd/cltest` + custom CL bench / `clpeak`):**
  - Host-to-device (`clEnqueueWriteBuffer`), device-to-host (`clEnqueueReadBuffer`), and device-to-device (`clEnqueueCopyBuffer`) bandwidth (GB/s) across 64 KB – 64 MB.
  - Kernel launch latency (`clEnqueueNDRangeKernel` + `clFinish`, `us/launch`) & batched queue throughput.
  - Compute throughput: FP32 (GFLOPS), FP16 / INT32 (GOPS), global memory bandwidth (GB/s).

### 4.7 Efficiency & Health Telemetry (Collected on EVERY Run)
For each benchmark workload, record:
- **Speed:** `fps_avg`, `fps_1pct_low`, `frametime_p50_ms`, `frametime_p95_ms`, `frametime_p99_ms`, `throughput_mbs` or `draws_per_sec`.
- **Efficiency:**
  - Guest CPU % (total, benchmark process, `dwm.exe`, `WUDFHost.exe`)
  - Host CPU % (`qemu-system-x86_64`, sum of `virgl_render_server` workers)
  - Host GPU busy % and VRAM/GTT used (`/sys/class/drm/<card>/device/gpu_busy_percent`, `mem_info_vram_used`, `mem_info_gtt_used`)
  - Derived metric: **Work per CPU-core** (e.g. `FPS / (guest_cpu_cores + host_cpu_cores)`).
- **Resource Health:**
  - `VIOGPU_SHMEM_INFO` (`UsedBytes` before/peak/after — detect BAR leaks)
  - Guest handle counts & host `virgl_render_server` worker count (detect handle/context leaks)
  - Application & System Event Log crash count (`Id=1000`, `10111`, `10120`, `4101` — must be **0**).
- **Visual Proof:** Mid-run screenshot (guest `shot.ps1` and/or RDP `ffmpeg x11grab`) verifying non-black, uncorrupted rendered output.

---

## 5. Phase 2 — Benchmark Hygiene (Mandatory Pre-Flight)

Before EVERY baseline or comparison measurement:
1. **Clean environment:** Verify no debug/tracing env vars exist in guest system or user environment: `^(VN_|MESA|ZINK|DXVK|GALLIUM|VGPU)` (especially `DXVK_LOG_LEVEL`, `VN_DEBUG`, `VN_PERF`, `VGPU_TRACE_*`). Disable `LocalDumps` during timed runs.
2. **Fixed configuration:**
   - Identical desktop resolution (record exact `WxH` in JSON).
   - Identical scanout & RDP policy (`Scanout`, `bEnumerateHWBeforeSW`, `fEnableWddmDriver`).
   - Display awake (prevent Windows 5-minute idle display-off, which skews DWM composition scores).
   - No Windows Update, Defender scan, or user input during the run.
3. **Statistical rigor:**
   - Warm-up pass (discarded) + minimum **3 trials** per workload.
   - Report **median** and **min/max (or IQR)**. Only treat changes >3% (and outside noise band) as real.
4. **Record full metadata:** Git commit SHA, `DriverVersion`, host kernel/Mesa/QEMU versions, VM vCPU/RAM/`hostmem`, session type (`console` vs `rdp`), resolution.

---

## 6. Phase 3 — Profiling & Optimization Loop

Work strictly **one hypothesis at a time** so every gain is attributable and reversible:

```
1. Measure Baseline  -->  2. Profile Bottleneck  -->  3. Form Single Hypothesis
        ^                                                        |
        |                                                        v
6. Record & Keep/Drop <--  5. Re-benchmark + Verify  <--  4. Implement Minimal Change
```

### Priority Optimization Targets to Profile First
1. **KMD Lock & Lookup Contention (`src/kmd3d/viogpu/`):**
   - `m_CookieMapList` and `m_KmtMapList` in `VioGpuAdapter` are linear `LIST_ENTRY` scans under `m_PendingCreateLock` spinlock — profile contention under high allocation/draw-call workloads and replace with a fixed-bucket hash table if hot.
   - Audit `CtrlQueue::CtxResourceSync()` call sites: keep synchronous control-queue attach for cross-process/import opens where required, and avoid unnecessary sync waits on private/non-shared allocations.
   - Profile `ShmemAlloc` bitmap search and `MmMapLockedPagesSpecifyCache` churn under dynamic buffer workloads.
2. **Venus Transport & Command Submission (`upstream/triton/mesa/src/virtio/vulkan/`):**
   - Profile `D3DKMTSubmitCommand` / `D3DKMTEscape` frequency per frame (syscalls/frame).
   - Audit ring buffer size, command batching, and feedback-slot polling latency (`vn_ring.c`, `vn_renderer_virtgpu_win32.c`).
   - Check `virtgpu_ioctl_escape` / `D3DKMT` round-trips on hot paths (especially `bo` creation/destruction and sync waits).
3. **2D / Compositor / RDP Present Path (`src/umd3d/`, `tritonDxgi.c`, `tritonResource.c`):**
   - Make `Scanout = "blob"` automatic for remote sessions (`GetSystemMetrics(SM_REMOTESESSION) != 0`) so console sessions keep optimal framebuffer scanout while RDP sessions render directly into shared surfaces with zero extra copy.
   - Profile `vgpuFbPresent` / `vgpuBltSource` CPU copy & `DWM` composition latency (`vgpuPresentStats`, `vgpu_fb_stats`).
   - Investigate DRM format modifier selection (linear vs. tiled/DCC) on AMD RADV for shared surfaces if supported across contexts.
4. **DXVK & Triton DDI Overhead (`upstream/dxvk`, `src/umd3d/`):**
   - Profile draw-call-heavy D3D11 apps (e.g. CAD 3D viewports): Triton DDI wrapper overhead, `Map(DISCARD)` / `UpdateSubresource` staging path, CS thread flush cadence, and persistent shader cache path (`DXVK_SHADER_CACHE_PATH`).
5. **QEMU / Host Configuration Tuning (Documented Separately from Driver Code):**
   - Measure impact of `virtio-vga-gl.hostmem` (`4G` vs `8G`), vCPU topology (cores vs sockets, pinning), and `virgl_render_server` overhead — keep hypervisor tuning clearly separated from guest driver code gains.

### Profiling Tools
- **Host:** `perf top` / `perf record` on `qemu-system-x86_64` and `virgl_render_server`, `/sys/class/drm/<card>/device/gpu_busy_percent`, `pidstat`.
- **Guest:** Windows Performance Recorder (`wpr` / `xperf`), `Get-Counter` CPU/GPU/DWM counters, `vgpulat`, `VIOGPU_SHMEM_INFO`, and temporary driver stats (`vgpuPresentStats`, `vgpu_fb_stats` — always disable before final timed runs).

---

## 7. Phase 4 — Verification & Regression Gates

Before accepting ANY optimization commit:
1. **Functional suite:** Run `tools/windows/suite.ps1` (D3D9/11/12, Vulkan, OpenGL, shared resources) — 100% pass.
2. **RDP stability soak:**
   - 2+ consecutive RDP connect → hold → disconnect → reconnect cycles with `bEnumerateHWBeforeSW = 1` and `fEnableWddmDriver = 1`.
   - Zero `dwm.exe` (`0xc00001ad`), `WUDFHost.exe` (`10111`/`10120`), `Explorer.EXE`, or `vulkan_virtio.dll` crashes.
   - Zero leaked `WUDFHost` processes or stuck `Conn` sessions.
3. **Visual check:** Mid-run screenshots confirm clean rendering (no black screens, no corruption, no regression in `tearcheck`).
4. **Benchmark diff:** Document before/after table (speed + CPU efficiency + `p99` frame time) in `docs/BENCHMARKS.md` (or session report).

---

## 8. Suggested Multi-Agent / Workflow Split

For large optimization rounds (e.g. via `/teamwork` or subagents):
- **Benchmark Harness Agent:** Builds and maintains the 2D/3D/RDP benchmark runner, telemetry collectors, and JSON report comparator.
- **Profiler / Diagnostics Agent:** Runs baseline & profiling captures (host `perf` + guest counters + `VIOGPU_SHMEM_INFO`), identifies top-3 bottlenecks with hard numbers.
- **Driver Optimization Agent(s):** Implements one targeted hypothesis per iteration (KMD, Venus, or UMD/DXVK), keeps `patches/*.patch` and `viogpum.h`/`wddm_hw.h` synced, and compiles release binaries.
- **Verification Agent:** Deploys builds to the Windows VM, executes full benchmark + `suite.ps1` + RDP stability + screenshot verification, and accepts or rejects each change based on data.
