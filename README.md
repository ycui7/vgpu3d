<div align="center">

# 🎮 vgpu3d

### Hardware 3D for Windows VMs on QEMU/KVM, on the GPU your host already has

**Vulkan · Direct3D 9 / 10 / 11 / 12 · OpenGL 4.6 · OpenCL 3.0** for Windows 11 guests over `virtio-gpu` (Venus).<br>
No GPU passthrough, no second card, no vGPU licenses. The host keeps its desktop.
**Optimized for integrated GPUs: run the Windows VM on an AMD iGPU and keep your discrete GPU free for LLM inference.**
**A virtual GPU driver that runs smoothly inside a Windows VM — tested on Windows 11 LTSC.**

![Windows 11](https://img.shields.io/badge/guest-Windows%2011%20x64-0078D6?logo=windows11&logoColor=white)
![QEMU/KVM](https://img.shields.io/badge/host-QEMU%2FKVM-FF6600?logo=qemu&logoColor=white)
![Vulkan](https://img.shields.io/badge/Vulkan-1.4-AC162C?logo=vulkan&logoColor=white)
![Direct3D](https://img.shields.io/badge/Direct3D-9%20%7C%2010%20%7C%2011%20%7C%2012-107C10)
![OpenGL](https://img.shields.io/badge/OpenGL-4.6-5586A4?logo=opengl&logoColor=white)
![OpenCL](https://img.shields.io/badge/OpenCL-3.0-ED1C24)
![32-bit too](https://img.shields.io/badge/apps-64%20%2B%2032--bit-informational)
![Release](https://img.shields.io/badge/release-1.0.26361.9095-brightgreen)
![Status](https://img.shields.io/badge/status-working%20prototype-yellow)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

</div>

> **Message from human:**
> I barely understand how any of this graphics stuff works.
> I have absolutely no idea what's going on under the hood.
> **But somehow, against all odds, it works.**

---

## 🔀 Fork differences from upstream

This fork is based on [fastchain/vgpu3d](https://github.com/fastchain/vgpu3d) and differs from the upstream
README below in these areas:

- **Performance (rounds 1 + 2)** — up to 51× faster 3D present paths and 4× faster DWM composition versus the
  upstream baseline (`9004`), and a further +24 % on the D3D11 flip present in round 2 (≈1,116 → 1,384 FPS).
- **Memory-safety / lifetime fixes** — stale mapped-view, handle and sync-object lifetime bugs across KMD, UMD
  and Venus are fixed (the fault class behind intermittent `dwm.exe` / `explorer.exe` / `LogonUI.exe` crashes).
- **Integrated-GPU focus** — the Windows VM runs on an **AMD iGPU**; the discrete GPU stays free for LLM inference.
- **Crash fixes** — RDP reconnect no longer crashes `dwm.exe`, `LogonUI.exe` or `explorer.exe`.
- **RDP frame integrity** — frame tearing over RDP is largely eliminated and windows no longer break up while being moved.
- **Licence** — MITNC-1.1; the upstream repository carries no `LICENSE` file.

### ⚡ Performance vs upstream

Measured with the in-repo 6-API benchmark suite (`src/umd/vgpu_bench/`, 27 metrics), median of 3 trials,
release build `1.0.26361.9079` against the upstream baseline `1.0.26361.9004`.

**Test environment:**

- **Host OS:** Ubuntu Linux 26.04 (kernel 7.0.0-48) — QEMU/KVM
- **Host CPU / GPU:** AMD Ryzen 7 9700X (8-core / 16-thread), integrated RDNA2 GPU (Mesa RADV, Venus), `/dev/dri/renderD128`
- **Guest:** Windows 11 Enterprise LTSC (x64), 24 GiB RAM, `hostmem=4G`, interactive RDP session at 1920×1080, `Scanout = blob`
- **Benchmark binary:** `src/umd/vgpu_bench/vgpu_bench.exe` (`-O2`, release build)

| Benchmark | API | upstream `9004` | `9079` | Gain |
|---|---|---:|---:|---:|
| `win32_dwm_flush` (DWM composition) | Win32 | 32.19 FPS | **125.75 FPS** | 3.9× |
| `d3d11_3d_flip_720p` (Flip present) | D3D11 | 29.67 FPS | **1,193.36 FPS** | 40.2× |
| `d3d11_3d_blt_720p` (Blt present) | D3D11 | 14.97 FPS | **766.47 FPS** | 51.2× |
| `gl_3d_scene_720p` | OpenGL | 15.38 FPS | **324.74 FPS** | 21.1× |
| `d2d_hw_rects_2k` | Direct2D | 31.76 kPrims/s | **542.18 kPrims/s** | 17.1× |
| `d3d11_drawcalls_2k` | D3D11 | 383.87 kDraws/s | **7,341.98 kDraws/s** | 19.1× |
| `d3d11_shared_open_512` | D3D11 | 39,841.68 µs/op | **1,452.50 µs/op** | 27.4× faster |
| `cl_fp32_compute` | OpenCL | 219.62 GFLOPS | **494.00 GFLOPS** | 2.2× |
| full suite wall time | — | 58.8 s | **6.8 s** | 8.6× |

Primary changes (round 1):

| Change | Component | Result |
|---|---|---|
| 125 Hz RDP composition (`DWMFRAMEINTERVAL=8`) | guest registry (`HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations`) | DWM frame interval 31 ms → 8 ms; `win32_dwm_flush` 32 → 125 FPS |
| blt-present pipelining (100 ms window, `vgpuFastRun >= 2`) | UMD `vgpu_triton_backend.c` | `d3d11_3d_blt_720p` 15 → 766 FPS |
| Contiguous row-copy fast path (`RowPitch == width*4` → single copy) | UMD `vgpu_triton_backend.c` | removes per-row copy overhead |
| `DwmComposing()` returns FALSE when `m_DwmEndTime == 0` | KMD `viogpu_adapter.cpp` | blt presents no longer stall on the 15.6 ms BltThread timer |
| 1.5 ms present-fence spin (`GetCompletedValue` before the event wait) | Triton `tritonDxgi.c` | present completes without sleeping on the event |
| `VIRTIO_GPU_FLAG_FENCE` removed from synchronous CtrlQueue commands (`ring_idx == 0` / non-ring) | KMD `viogpu_queue.cpp` | removes QEMU's 10 ms `fence_poll` quantization; `d3d11_3d_flip_720p` 30 → 1,193 FPS |

Full 27-metric tables and method: [docs/BENCHMARKS.md](docs/BENCHMARKS.md).

**Low-performance iGPUs.** Round 1 targets the per-frame overhead that hurts weak integrated GPUs most:
QEMU's 10 ms fence poll no longer gates every frame, blt presents are pipelined instead of serialized,
DWM composition runs at 125 Hz (`DWMFRAMEINTERVAL=8`), and the 1.5 ms present-fence spin removes the
event-wait sleep. On an AMD Ryzen 7 9700X iGPU this turns a 32 FPS desktop and 30 FPS D3D11 present
into 125 FPS DWM and 1,000+ FPS D3D11 present, leaving the discrete GPU untouched for LLM workloads.

#### Round 2 — present-path optimisation (`1.0.26361.9095`)

Round 2 attacks the remaining per-frame overhead in the readback/blt present path used under RDP
(`vgpuBltSource` → coherent staging → KMD `CpuBltTo`). Measured with the same `vgpu_bench` harness
(2 trials, `9095` vs `9090`):

| Benchmark | `9090` | `9095` | Gain |
|---|---:|---:|---:|
| `d3d11_3d_flip_720p` (Flip present) | 1,131.4 / 1,100.9 FPS (mean 1,116.2) | **1,405.95 / 1,362.16 FPS** (mean 1,384.1) | **+24.0 %** |
| `d3d11_3d_flip_3buf_720p` | 1,054.4 FPS | **1,295.1 FPS** | **+22.8 %** |
| `win32_dwm_flush` | 126 FPS | 126 FPS | — |
| `vk_submit_fence_lat` | 23.8–24.5 µs | 22.8–23.2 µs | — |

| Change | Component | Result |
|---|---|---|
| Early `Flush` right after `CopySubresourceRegion` (before `Map`) | UMD `vgpu_triton_backend.c` | GPU copy overlaps the CPU memcpy and KMD present |
| Persistent blt-source staging map + 3-slot staging ring; depth-2 pipelining gated to `AllowFlexibleRefresh` flip-model swapchains (legacy blt stays at depth 1) | UMD `vgpu_triton_backend.c` | removes per-present Map/Unmap cost without tearing the legacy blt path |
| SIMD / contiguous row copies in `CpuBltTo`, SIMD RGBA→BGRA swizzle | KMD `viogpu_allocation.cpp`, `vgpu_wc_copy.h` | cuts the CPU present copy cost |
| Skip the present companion copy when the back buffer is host-linear (AMD RADV); gate off otherwise | Mesa WSI / triton | removes a 3.7 MB GPU copy per frame |

`vkcube` mail-box present is 574 FPS (vs 554 on 9090, +3.6 %); removing its CPU WSI round-trip (shared
D3D11-texture WSI) was probed but showed no gain on Venus, so it was not shipped.

#### Host-native vs VM baseline

Host-native (headless GNOME/Mutter 50.1 on the same Radeon iGPU via RADV): compositor frame-callback rate
59.998 FPS @60 Hz / 119.946 FPS @120 Hz, `vkcube` Vulkan mailbox 4,389 FPS. The guest tracks its configured
refresh exactly (125.0 FPS at `DWMFRAMEINTERVAL=8`), vsync-locks to 125 Hz, and pays ~73 % uncapped 3D
overhead on the equivalent D3D11 flip comparison and ~86 % on the identical `vkcube` app. Small-model LLM
degradation is minor: llama.cpp Qwen3.5-0.8B on Vulkan loses 4.4 % prefill (443.6 → 424.0 tok/s) and 0.75 %
decode (37.2 → 36.9 tok/s); OpenCL compute loses ~5.4 % (550.7 → 520.8 GFLOPS).

---

### 🩹 Crash fixes

The RDP reconnect path used to crash the desktop compositor and XAML UI processes. Fixed in
`1.0.26361.9075`–`9077`:

- **`dwm.exe` fail-fast (`0xc00001ad`) on every RDP mode change / reconnect** — the cached adapter
  handle became stale after the session teardown. Venus now re-enumerates the adapter and recreates the
  `D3DKMT` device (`STATUS_DEVICE_REMOVED`), the UMD retries device creation, and DXVK invalidates its
  process-wide `DxvkInstance` so a fresh Venus instance is built in the same process.
- **`LogonUI.exe` / `explorer.exe` XAML crash (`0xc000027b`) on RDP reconnect** — shared textures
  exported before the session teardown failed to re-open. Venus keeps an export-handle registry
  (res_id/size) that the UMD falls back to when the query fails, and the encoder no longer asserts
  (`0x40000015`) after a fatal device error.
- **Triton ring assertion (`vn_ring.c:130`)** — after a failed submit the renderer marks itself lost
  instead of overflowing the ring.

Verified: 36 consecutive RDP transitions (9 reconnect captures) and 8 alternating RDP/VNC logins
with File Explorer open/close cycles — zero Application crash events, zero TDRs, stable dwm PID.

---

### 🧠 Memory-safety and lifetime fixes (`1.0.26361.9084`–`9090`)

A code audit and crash-dump forensics found a set of stale-pointer / use-after-free / teardown-order bugs
across KMD, UMD and Venus. They caused intermittent `dwm.exe` write access violations (e.g. a null-page
write at `0x240599b0000` in a DXVK mapped buffer) during RDP transitions and partial/stale composited frames:

- **VA-guard race** — two threads faulting on the same UNMAPPED page during an RDP transition: the Venus
  `virtgpu_va_guard_handler` is now serialised on an SRW lock and treats already-repaired committed pages as
  recoverable, so `dwm.exe` no longer dies with `0xc0000005`.
- **Stale mapped-view VA** — `~VioGpuAllocation` now always reserves the dead view range (`MEM_RESERVE`,
  `PAGE_NOACCESS`) for live processes, so a view's VA is never recycled while a process (DXVK/DWM) still holds
  the mapped pointer. Shareable blobs also send `VIOGPU_RES_UNMAP_VIEW` on destroy.
- **Handle / cookie aliasing** — duplicate cookies are rejected and `OpenAllocation` verifies cookie ownership;
  the KMT map is keyed by (handle, process); `AllocationFromHandle`/`CookieMapLookup` return referenced
  allocations; `CloseEntry` no longer unmaps the host blob that other opens still use.
- **Venus device refresh** — an in-place `D3DKMT` device refresh now marks the renderer lost instead of
  keeping stale `ctx.kmt`, drain-fence VA and bo handles.
- **`sim_syncobj` UAF** — sync objects are refcounted / removed and destroy is locked.
- **Leaks on error paths** — KMD allocations are destroyed when RES_INFO / sync / open fails after create.
- **Import mapping** — imported mappable shared blobs use `RES_INFO.UserVa` (instead of `D3DKMTLock` staging
  pages) or fail the map loudly.
- **Teardown drains** — `VioGpuDevice` drains its allocation list; `VioGpuAdapter` drains the pending-create,
  KMT-map, cookie and owner-resource lists; the allocation fast-mutex is no longer held across 10 s host waits.
- **blt-source lifetime** — failed `pfnDeallocateCb` calls are parked and retried; the 3-slot blt ring is
  released only when no present references it.
- **DXVK KMT handle order** — `KmtDeviceHandle` is destroyed after the memory allocator frees its allocations.
- **Boot guard** — no longer bricks the driver after an unclean reset (stale refusal markers are retried).
- **Glyph corruption** — restored the conservative blt-source pipelining gate (`qpf/20` + `vgpuFastRun >= 8`),
  fixing garbled taskbar/tray/flyout text during the first seconds of a fresh RDP session.

Verified with the regression suite (`tests/`, R1–R5 + P1–P2): 24/24 alternating RDP/VNC logins, 0 Application
1000/1001, 0 TDR, 0 `dwm` restarts, 0 new dumps; boot-guard reset-recovery and teardown tests pass.

---

### 🖼 Tearing and frame integrity over RDP

Frame tearing over RDP connections is largely resolved. The present path now flushes and gates each frame
before the copy is sent to the remote session (Triton `tritonPresentFlushAndGate`), so a frame is never
captured mid-update. As a result, windows keep their integrity while being moved or dragged — they no
longer break up during repositioning — and every frame is rendered essentially intact.

Measured with the automated tear check (alternating full-frame colours plus a 32 px sweeping bar,
captured through DWM composition): **49.9 % torn frames before the fix → 0.4 % (3 of 715 frames) after**.

### 📄 Licence

vgpu3d is released under the **MIT + No Capture License (MITNC-1.1)** — an MIT-style permissive
licence that excludes parties that impose asymmetric AI research restrictions or VIP gating.

- Licence text: [LICENSE](LICENSE)
- Upstream licence text: https://github.com/the-shop/mitnc

**Note:** the upstream repository this project was derived from carries no `LICENSE` file; our
changes and new files previously carried MIT SPDX headers and are now licensed under MITNC-1.1.
Third-party components keep their own licences — see [Credits and licences](#-credits-and-licences).

[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

---

## 📖 Original upstream README

## Contents

- [When it's useful](#-when-its-useful)
- [Supported APIs and engines](#-supported-apis-and-engines)
- [Benchmarks](#-benchmarks)
- [Prepare the host](#-prepare-the-host-step-by-step)
- [Install on the guest](#-install-on-the-guest-step-by-step)
- [How it works](#-how-it-works)
- [Limitations](#-limitations)
- [Tearing and picture artifacts](#-tearing-and-picture-artifacts)
- [Building from source](#-building-from-source)
- [Credits and licences](#-credits-and-licences)
- [Changelog](CHANGELOG.md)

---

## 💡 When it's useful

`vgpu3d` is a WDDM driver for the Windows 11 guest. It forwards the guest's graphics work to the
**host's own Vulkan driver** through QEMU's `virtio-gpu` device. The VM gets real GPU acceleration
while the GPU stays shared with the host and with other VMs.

| ✅ Good fit | ❌ Look elsewhere |
|---|---|
| CAD and 3D tools in a Windows VM (Autodesk Fusion: **~60 fps instead of 1.4 fps** on CPU) | Competitive gaming at native-GPU frame rates: use GPU passthrough (VFIO) |
| A smooth, GPU-composited Windows desktop on a Linux workstation | Games with kernel anti-cheat (they usually block VMs anyway) |
| Lighter and older games, emulators, GPU-accelerated apps | CUDA workloads (NVIDIA-only, not possible here) |
| Hosts with only one GPU, or consumer GPUs without SR-IOV | Production machines that need signed drivers and Secure Boot |
| Hosts whose discrete GPU is busy with LLM inference — the VM runs on the AMD iGPU, the dGPU stays free | |
| Several Windows VMs sharing one card | |

**Compared with the usual options on KVM:**

| | **vgpu3d** | Display-only virtio / QXL | GPU passthrough (VFIO) | SR-IOV / NVIDIA vGPU |
|---|---|---|---|---|
| Host keeps using the GPU | ✅ | ✅ | ❌ dedicated to the VM | ✅ |
| Hardware needed | any Venus-capable Vulkan GPU | none | 2nd GPU + IOMMU | data-center GPU, licenses |
| Windows 3D / compute | Vulkan, D3D9–12, GL 4.6, OpenCL 3.0, DirectML | ❌ CPU only (WARP) | everything, native | everything, native |
| VMs per GPU | many | – | one | many |
| Speed | good; CPU-bound on light loads | very slow 3D | native | near native |

---

## 🧩 Supported APIs and engines

The guest sees one adapter, **"vgpu VirtIO GPU 3D (WDDM)"**, and reports the host GPU by name
(e.g. `Virtio-GPU Venus (NVIDIA GeForce RTX 4090)`) with the host GPU's memory as dedicated video memory.
Apps use it automatically, with no per-app setup.

| API | 64-bit | 32-bit | Implementation |
|---|:---:|:---:|---|
| **Vulkan 1.4** | ✅ | ✅ | Mesa **Venus** ICD → host Vulkan driver; ray tracing (pipelines and ray queries) |
| **Direct3D 12** | ✅ | ✅ | Triton D3D12 DDI + **vkd3d-proton** (in-process), **DXR 1.1 ray tracing**, Shader Model 6.6; runs 3DMark Steel Nomad, GravityMark, DirectML |
| **Direct3D 10 / 11** (FL 11_1) | ✅ | ✅ | Triton D3D10/11 DDI + **DXVK** (in-process) |
| **Direct3D 9** | ✅ | ✅ | Windows' **D3D9On12** on our D3D12 driver |
| **OpenGL 4.6** | ✅ | ✅ | Mesa **Zink** (OpenGL on Vulkan) |
| Desktop (DWM) | ✅ | – | GPU-composited through D3D11 |
| **OpenCL 3.0** | ✅ | ❌ | **clvk** (OpenCL on Vulkan, clspv compiler built in) |
| DirectML | ✅ | – | Windows' DirectML.dll on our D3D12 |

**Tested engines and apps:** 3DMark (Steel Nomad), Unigine (Heaven, Valley, Superposition), Tellusim (GravityMark),
FurMark 2, PassMark PerformanceTest, Autodesk Fusion, Steam client, plus the repository's own
D3D9/11/12, Vulkan and OpenGL test programs. Display modes go up to **5120×2160**.

---

## 📊 Benchmarks

Host: NVIDIA **RTX 4090**, Linux, QEMU 11.1. Guest: Windows 11 Pro, 12 vCPUs. Windowed 1080p unless noted.

| Benchmark | API | Result |
|---|---|---|
| **GravityMark 1.89**, 1920×1080 window (release build, mean of 2 runs) | Direct3D 12 | **25105** (~150 fps) |
| | Vulkan | 17249 (~103 fps) |
| | OpenGL | 12684 (~76 fps) |
| | Direct3D 11 | 11516 (~69 fps) |
| **GravityMark 1.89**, 3840×2160 exclusive fullscreen | D3D12 / Vulkan / OpenGL / D3D11 | 12587 / 5539 / 5295 / 4767 (75 / 33 / 32 / 29 fps) |
| **3DMark Steel Nomad** (demo), 4K offscreen | Direct3D 12 | **3084** (~30.8 fps) on a 1080p desktop; 2291–2390 on a 4K desktop |
| **3DMark Solar Bay** (demo), ray tracing, 1440p offscreen | Vulkan | **9085** (34.6 fps) |
| **Unigine Superposition 1.1**, 1080p | Direct3D 11 / OpenGL | 69.8 / 56.4 fps |
| **Unigine Heaven 4.0** (5K desktop) | Direct3D 11 / OpenGL | 82–88 / 67.4 fps |
| **Unigine Heaven 4.0**, exclusive fullscreen | Direct3D 11, 3840×2160 / 1920×1080 | 72.0 / 187.2 fps |
| **Unigine Valley 1.0** (5K desktop) | OpenGL | 67.0 fps |
| **FurMark 2**, 1080p preset | Vulkan / OpenGL | 6772–7072 (~115 fps) / 5607–6321 (~100 fps) |
| **PassMark 11.1** 3D | DX9 / DX10 / DX11 / DX12 | 37 / 198 / 54 / 27 |
| **Autodesk Fusion**, 2.5M triangles, 2560×1080 | Direct3D 11 | **66–69 fps** |
| **clpeak** (OpenCL via clvk) | OpenCL 3.0 | 62–68 TFLOPS fp32, up to 67 TFLOPS fp16, ~600–690 GB/s global memory |
| DirectML element-wise add, 65536 floats | DirectML | passes (1.1 ms) |

**Intel integrated GPU.** Host: Intel **Arc Graphics** (Meteor Lake, Core Ultra 9 185H laptop), Linux, QEMU 11.1,
Mesa ANV with the host patch from [docs/SETUP.md §2.4](docs/SETUP.md#24-intel-hosts-meteor-lake-and-later-cpu-coherent-gpu-memory).
Guest: Windows 11 LTSC 2024, 1920×1200 desktop, display awake. Build 1.0.26359.45520, one run each on an
otherwise idle host.

| Benchmark | API | Result |
|---|---|---|
| **GravityMark 1.89**, 1920×1080 window | Direct3D 12 | 4327 (~26 fps) |
| | Vulkan | 4851 (~29 fps) |
| | OpenGL | **5020** (~30 fps) |
| | Direct3D 11 | 3336 (~20 fps) |
| **GravityMark 1.89**, 3840×2160 exclusive fullscreen | D3D12 / Vulkan / OpenGL / D3D11 | 2653 / 2959 / 2957 / 2405 (16 / 18 / 18 / 14 fps) |
| **Unigine Superposition 1.1**, 1080p | Direct3D 11 / OpenGL | 13.1 / 15.6 fps (score 1746 / 2088) |
| **Unigine Heaven 4.0**, 1080p window | Direct3D 11 / OpenGL | 27.4 / 29.9 fps |
| **Unigine Heaven 4.0**, exclusive fullscreen | Direct3D 11, 3840×2160 / 1920×1080 | 10.5 / 53.1 fps |
| **Unigine Valley 1.0**, 1080p window | OpenGL | 23.8 fps |
| **FurMark 2**, 1080p preset | Vulkan / OpenGL | 1419 (~23 fps) / 1315 (~21 fps) |
| **PassMark 12** 3D Mark | Direct3D 12 | **4268** (Space Battle 14.0, Mandelbrot 15.9, N-Body Gravity 20.0 fps) |
| **clpeak** (OpenCL via clvk) | OpenCL 3.0 | 2.6–4.6 TFLOPS fp32, 9.2 TFLOPS fp16, ~66 GB/s global memory |

Scores of the same build moved by up to 10 % between runs, and by far more when anything else used the host GPU
or the laptop throttled. With the stock host driver instead of the patched one, GPU-heavy scenes are much slower
(GravityMark Vulkan 2.5 instead of 30 fps). clpeak's DirectML section sometimes crashes at start-up on this host
(see CHANGELOG.md).

**Versus the CPU (no driver, Microsoft Basic Display + WARP):**

| | vgpu3d | CPU only |
|---|---|---|
| Autodesk Fusion viewport | 66–69 fps | 1.4 fps (**~45–50× slower**) |
| GravityMark (any API) | runs | refuses to start: no D3D11/12 device, no GL 3+ |
| Unigine Heaven | runs | aborts (out of memory) |

> Every frame crosses the VM boundary and goes through D3D/GL → Vulkan translation, so light scenes
> are CPU-bound and higher desktop resolutions cost more. Heavy GPU scenes scale with the host card.
>
> **How to read the NVIDIA table.** The 3DMark and FurMark rows were measured on 1.0.26340.12530 with the guest display
> awake (3840×2160 desktop unless noted). The other rows are from the November releases and were not taken under
> controlled display conditions: when Windows has turned the guest display off (after 5 idle minutes), windowed
> apps score far higher (GravityMark Direct3D 11: 8165 with the display on, 30230 with it asleep), so compare
> your own runs only at the same desktop resolution and display state.

---

## 🖥️ Prepare the host (step by step)

Full details, with every XML element explained: **[docs/SETUP.md](docs/SETUP.md)**.
Working domain template: **[docs/examples/WIN11_3D.xml](docs/examples/WIN11_3D.xml)**.

**1. Check the software.** You need QEMU ≥ 9.2, libvirt ≥ 9 and virglrenderer ≥ 1.0 built with Venus:

```sh
qemu-system-x86_64 -device virtio-vga-gl,help | grep -E 'blob|hostmem|venus'   # all three listed
ls /usr/libexec/virgl_render_server /usr/lib/*/virgl_render_server 2>/dev/null  # Venus render server
```

**2. Check the GPU.** A Vulkan driver for it must be **installed on the host** (QEMU does not pull one in;
e.g. `vulkan-intel`, `vulkan-radeon`, `mesa-vulkan-drivers`, the NVIDIA driver). It needs 1.3-class features
plus dma-buf export (NVIDIA proprietary and Intel ANV are tested; AMD RADV is a main Venus target):

```sh
vulkaninfo | grep -E 'VK_EXT_external_memory_dma_buf|VK_EXT_image_drm_format_modifier|VK_KHR_external_memory_fd'
```

**3. Let QEMU start the Venus render server.** In `/etc/libvirt/qemu.conf`:

```ini
seccomp_sandbox = 0
```

```sh
sudo systemctl restart libvirtd
```

**4. Give QEMU the render node:**

```sh
sudo usermod -aG render libvirt-qemu      # "qemu" on Fedora/Arch
ls -l /dev/dri/by-path/                   # pick the renderD* of the GPU to use
```

**4a. Intel hosts, Meteor Lake and later:** the GPU no longer shares the CPU's last-level cache, and with the
stock host Vulkan driver guest and GPU do not see each other's writes (the desktop never comes up). Either build
the patched host driver (`tools/host/build-anv.sh`, recommended and much faster) or run QEMU with
`-accel kvm,honor-guest-pat=on`: see [docs/SETUP.md §2.4](docs/SETUP.md#24-intel-hosts-meteor-lake-and-later-cpu-coherent-gpu-memory).

**5. Configure the VM** (start from `docs/examples/WIN11_3D.xml`). The parts that matter:

```xml
<domain type="kvm" xmlns:qemu="http://libvirt.org/schemas/domain/qemu/1.0">
  <memoryBacking><source type="memfd"/><access mode="shared"/></memoryBacking>
  <os firmware="efi">
    <firmware>
      <feature enabled="no"  name="enrolled-keys"/>   <!-- Secure Boot capable, not enforced -->
      <feature enabled="yes" name="secure-boot"/>
    </firmware>
  </os>
  <devices>
    <graphics type="spice" autoport="yes"><listen type="address" address="127.0.0.1"/></graphics>
    <graphics type="egl-headless"><gl rendernode="/dev/dri/renderD128"/></graphics>
    <video><model type="virtio" heads="1" primary="yes"><acceleration accel3d="yes"/></model></video>
  </devices>
  <qemu:commandline>
    <qemu:arg value="-global"/><qemu:arg value="virtio-vga-gl.blob=true"/>
    <qemu:arg value="-global"/><qemu:arg value="virtio-vga-gl.hostmem=4G"/>
    <qemu:arg value="-global"/><qemu:arg value="virtio-vga-gl.venus=true"/>
  </qemu:commandline>
</domain>
```

**6. Start it:**

```sh
sudo virsh define WIN11_3D.xml && sudo virsh start WIN11_3D
sudo tail -f /var/log/libvirt/qemu/WIN11_3D.log     # no "failed to initialize venus renderer"
```

---

## 🪟 Install on the guest (step by step)

**Requirements:** Windows 11 x64, Secure Boot **not enforced** (the driver is test-signed),
about 200 MB of free disk space.

> **Driver signing.** vgpu3d is a free, open-source, community-developed driver and is not signed by
> Microsoft (no Authenticode/WHQL certification). Windows therefore requires driver signature
> enforcement to be disabled — test signing enabled (`bcdedit /set testsigning on`), Secure Boot
> not enforced — for the driver to load. The desktop shows the **Test Mode** watermark while test
> signing is on. A Microsoft-signed build requires a paid certification that this project does not
> fund. Re-enable enforcement with `bcdedit /set testsigning off` after uninstalling.

> **Worried about a trojan or malware?** You have the source — build it yourself, or have your agent
> inspect it. Every binary in the package comes from the code in this repository.

**Turn off Fast Startup / hibernation** in the guest (elevated prompt: `powercfg /hibernate off`). Fast Startup
resumes the guest's graphics driver state from disk, while QEMU and virglrenderer start fresh: host resources
the restored driver expects are gone, and allocations fail after such a "shutdown". Use full shutdowns and restarts.

### With the installer (recommended)

1. **Copy** `vgpu3d-setup-<version>.exe` into the VM.
2. **Save your work.** The display adapter restarts during installation, and apps holding the GPU may close.
3. **Run it** and accept the UAC prompt. Setup checks for Windows 11 x64 and the virtio-gpu adapter, then:
   - turns on **test signing** if it's off. Reboot when asked; installation **continues
     automatically** at the next logon;
   - creates a local code-signing certificate and trusts it;
   - signs the driver, builds its catalog and installs it with `pnputil`.
4. **Reboot if the finish page asks** (usually needed only when switching away from Basic Display).
5. **Check:** Device Manager → Display adapters shows **vgpu VirtIO GPU 3D (WDDM)**, status OK.
   The desktop shows a "Test Mode" watermark.

Silent install: `vgpu3d-setup-<version>.exe /S` (exit code 3010 = reboot needed).
**Uninstall:** *Settings → Apps → Installed apps → vgpu3d virtio-gpu 3D driver*. This removes the driver
(the adapter falls back to Microsoft Basic Display) and the certificate. To turn test signing back
off: `bcdedit /set testsigning off`.

### Manually (from the zip)

```powershell
# elevated PowerShell, inside the unpacked vgpu3d-m1.zip
bcdedit /set testsigning on        # once, then reboot (install.ps1 also offers this)
powershell -ExecutionPolicy Bypass -File .\install.ps1
```

### Verify

| Check | Expected |
|---|---|
| `vulkaninfo --summary` | `Virtio-GPU Venus (<host GPU>)` |
| `dxdiag` → Display | vgpu adapter, Direct3D acceleration enabled |
| any OpenGL app | renderer `zink Vulkan 1.4(Virtio-GPU Venus (<host GPU>))` |

---

## ⚙️ How it works

```
┌── Windows guest ─────────────────────────────────────────────────┐
│                                                                  │
│  D3D12    ──► Triton + vkd3d-proton ────┐                        │
│  D3D9     ──► D3D9On12 ─► D3D12 ────────┤                        │
│  D3D10/11 ──► Triton + DXVK ────────────┤                        │
│  OpenGL   ──► Mesa Zink ────────────────┤                        │
│  OpenCL   ──► clvk ─────────────────────┤                        │
│  Vulkan   ──► vulkan-1 ─────────────────┘                        │
│                                         ▼                        │
│                        Mesa Venus ICD  (vulkan_virtio.dll)       │
│                                         │  D3DKMT                │
│                                         ▼                        │
│                       viogpu3d.sys  (WDDM 2 kernel driver)       │
│                                                                  │
└─────────────────────────────────────────┬────────────────────────┘
                                          │  virtio-gpu: Venus rings + shared memory
┌── Linux host ───────────────────────────▼────────────────────────┐
│                                                                  │
│                    QEMU  virtio-vga-gl  (blob, hostmem, venus)   │
│                                         ▼                        │
│                       virgl_render_server  (Venus decoder)       │
│                                         ▼                        │
│                         host Vulkan driver  ─►  host GPU         │
│                                                                  │
└──────────────────────────────────────────────────────────────────┘
```

- **`viogpu3d.sys`**: a WDDM 2 render and display miniport (GPU virtual memory, monitored fences,
  residency, mode setting), derived from the virtio-win viogpu3d line.
- **Venus**: Mesa's Vulkan-over-virtio driver with a new Windows backend (D3DKMT contexts, shared memory,
  cross-process sharing). Everything else is built on top of it.
- **D3D10/11/12**: a WDDM user-mode driver running DXVK and vkd3d-proton **in-process** behind Triton's DDI layer.
- **OpenGL**: Mesa Zink, registered as the system OpenGL ICD.
- **32-bit apps**: a complete WOW64 set of the user-mode parts on the same kernel driver.
- **Display**: frames reach QEMU through a framebuffer copy, which works on every host, including NVIDIA with egl-headless.

Progress log and design notes: [docs/STATUS.md](docs/STATUS.md).

---

## ⚠️ Limitations

- **Test-signed:** needs test signing, so Secure Boot must be off (not enforced).
- **OpenCL is 64-bit only** (clvk). Do **not** install Microsoft's *OpenCL, OpenGL and Vulkan Compatibility
  Pack*: its Dozen driver and our D3D12 driver call each other, and every Vulkan app deadlocks.
- **No CUDA**: it needs NVIDIA's own driver and hardware in the guest.
- **Driver install/update restarts the adapter.** Apps using the GPU get a "device removed/lost" error and must
  recreate their device (many simply exit); DWM and the desktop keep running.
- Light workloads are CPU-bound, and the desktop costs CPU at very high resolutions.
- Tested on NVIDIA (RTX 4090) and Intel (Arc Graphics, Meteor Lake); AMD hosts are expected to work but are
  untested. Intel hosts from Meteor Lake on need one of the two setups in docs/SETUP.md §2.4; with the stock host
  driver the guest reads GPU memory write-combined (slow CPU readbacks) and GPU writes are slow.
- The VM must not suspend (S3/S4): it does not resume. The example domain disables both.

Full list and troubleshooting: [docs/SETUP.md §8–9](docs/SETUP.md#8-known-limitations).

---

## 🎞️ Tearing and picture artifacts

Frames travel app → Windows' compositor (DWM) → the driver's framebuffer copy → host (QEMU egl-headless) →
SPICE → viewer. What we know about artifacts along that path (measured with the
[`src/umd/tearcheck`](src/umd/tearcheck) programs, which alternate solid red and blue frames and check
what DWM shows and what the driver hands to the host):

| Where | Status |
|---|---|
| Guest framebuffer → host | **Fixed** in 1.0.26313.7767: the next frame overwrote the framebuffer while the host was still reading the previous one (up to ~3 % of frames in fast motion). |
| Modern apps (flip-model D3D11/D3D12: most games, 3DMark, Unigine) | **Clean**: 0 mixed frames, windowed, borderless and exclusive fullscreen. |
| Older windowed D3D apps (legacy *blt-model* swap chains) running **uncapped** | **Mostly fixed** in 1.0.26313.7767: ~1–2 % of frames mixed (was ~17 %). The copy into DWM's window surface could overlap DWM reading it on the host GPU, because DWM composes outside Windows' GPU scheduler; it now waits while DWM composes, which lowers such apps' *uncapped* frame rate (test window ~400 → ~120 fps). Clean with vsync on. |
| Vulkan and OpenGL apps in a window (e.g. GravityMark-Vulkan, FurMark) | **Fixed** in 1.0.26313.15979: they used to end with a GDI blit into the window, which tore in 1–5 % of frames. They now present through a flip-model DXGI swap chain: 0 mixed frames, ~4 % lower GravityMark score. `VGPU_WSI_DXGI=0` (environment) or `HKLM\SOFTWARE\vgpu` `WsiDxgi`=0 (DWORD) restores the GDI path. |
| Host side (QEMU readback, SPICE, viewer) | Not measurable from the guest. Steel Nomad's frames leave the guest clean, yet patches can show in fast motion in virt-manager's console; turning SPICE streaming and image compression off did not change it. |

**What helps today**

- Turn **vsync** on in apps that offer it (blt-model apps are then clean).
- Prefer fullscreen or borderless modes of modern (flip-model) apps.
- If patches show in fast motion, try another viewer, e.g. `remote-viewer spice://127.0.0.1:5900`
  instead of virt-manager's built-in console.

The driver cannot see exactly when DWM starts reading a window, so the blt-model fix waits conservatively
(from each vsync until DWM's frame is done): hence the residual ~1–2 % and the frame-rate cost for uncapped
blt-model apps. Details: [docs/STATUS.md](docs/STATUS.md).

---

## 🔨 Building from source

Everything cross-compiles on Linux: MinGW-w64 (posix), clang/lld (clang-cl for the kernel driver),
meson and ninja, plus the WDK/SDK headers in `toolchain/`. NSIS (`makensis`) is needed for the installer.

```sh
build/package_kmd3d.sh release     # kernel driver + 64/32-bit UMDs, Venus, Zink -> out/vgpu3d-m1.zip
build/build_installer.sh           # NSIS installer -> out/vgpu3d-setup-<version>.exe
build/build_installer.sh --package # both in one go
```

The individual builds are `build_kmd3d.sh`, `build_umd.sh [32]`, `build_dxvk.sh [32]`,
`build_vkd3d.sh [32]`, `build_triton_venus.sh [32]` and `build_gl.sh [32]`. OpenCL: `build_clvk.sh` (clvk with an
LLVM/clspv cross-build, ~10 min on 32 cores) and `build_opencl_loader.sh [32]` (Khronos `OpenCL.dll`).

| Path | Contents |
|---|---|
| `src/kmd3d/viogpu/` | WDDM kernel driver; `src/kmd3d-inf/` has the INF and Vulkan ICD manifests |
| `src/umd3d/` | D3D10/11/12 user-mode driver backend (Triton DDI → DXVK / vkd3d-proton) |
| `src/installer/` | NSIS installer script |
| `src/umd/` | guest test programs (`d3d9test`, `d3d11test`, `d3d12test`, `blttest`, `gltest`, `vkcompute`, `rttest`, `dxrtest`, …) |
| `patches/` | our changes to Mesa, Triton, DXVK, vkd3d-proton and clvk |
| `build/` | cross-build, packaging and installer scripts |
| `tools/windows/` | guest scripts: install/uninstall, test rounds, benchmark runners |
| `docs/` | setup manual, progress log, design notes |

---

## 📜 Credits and licences

vgpu3d stands on the work of many projects. Thank you to their authors and contributors. The driver package
contains code from the projects in the first table; check each licence before redistributing binaries.

This fork is based on the upstream project ([fastchain/vgpu3d](https://github.com/fastchain/vgpu3d)) with help from Gemini Neon and DeepSeek V4.1 Flash 1214.

**Shipped in the driver package**

| Component | Used for | Authors | Licence |
|---|---|---|---|
| virtio-win / kvm-guest-drivers-windows | Base of the WDDM kernel driver (`viogpu3d.sys`) and its virtio layer | Red Hat, Inc. and contributors | BSD-3-Clause |
| Triton / Neptune (KMD fork) | D3D10/11/12 DDI layer, Venus transport for Windows, resolution service (`vgpusrv.exe`, `viogpuap.exe`), WDDM 3D groundwork | osy / Turing Software LLC and contributors | MIT (Mesa side), BSD-3-Clause (kernel side) |
| Mesa | **Venus** Vulkan driver, **Zink** OpenGL, Gallium WGL | The Mesa contributors (Venus: Google and others; Zink: Collabora and others) | MIT (some files other permissive licences, see `mesa/licenses`) |
| DXVK (with dxbc-spirv, libdisplay-info) | Direct3D 10/11 on Vulkan, in-process | Philip Rebohle, Joshua Ashton, Robin Kertels, Jeffrey Ellison and contributors | zlib (dxbc-spirv, libdisplay-info: MIT) |
| vkd3d-proton (with dxil-spirv) | Direct3D 12 on Vulkan | Hans-Kristian Arntzen, Philip Rebohle, Joshua Ashton (Valve) and contributors; based on Wine's vkd3d (Józef Kucia and others) | LGPL-2.1-or-later (dxil-spirv: MIT) |
| clvk | OpenCL 3.0 on Vulkan | Kévin Petit and contributors | Apache-2.0 |
| clspv, LLVM | OpenCL C → SPIR-V compiler inside clvk | Google and contributors; the LLVM project | Apache-2.0; Apache-2.0 WITH LLVM-exception |
| SPIRV-Tools, SPIRV-Headers, SPIRV-LLVM-Translator | SPIR-V handling inside clvk/clspv | The Khronos Group and contributors | Apache-2.0; MIT-style (Khronos); LLVM Release License (NCSA) |
| OpenCL ICD Loader, OpenCL-Headers | `OpenCL.dll` the installer puts in System32 | The Khronos Group | Apache-2.0 |
| Vulkan-Headers | Vulkan API headers | The Khronos Group | Apache-2.0 OR MIT |
| MinGW-w64 runtime, GCC runtime libraries | Statically linked C/C++ runtime of the user-mode DLLs and tools | The MinGW-w64 project; the GCC project | ZPL-2.1 / MIT / public domain (MinGW-w64); GPL-3.0 with the GCC Runtime Library Exception |
| `Inf2Cat.exe` and its helper DLLs (Windows Driver Kit) | Building the driver catalog inside the guest during installation | Microsoft | Microsoft WDK licence terms |

**Used to build, test or run it (not in the package)**

| Component | Used for | Authors | Licence |
|---|---|---|---|
| QEMU, virglrenderer | Host side: virtio-gpu device, Venus and virgl renderers | The QEMU and virglrenderer contributors | GPL-2.0 (QEMU), MIT (virglrenderer) |
| Windows SDK and WDK headers/libraries | Compiling the kernel and user-mode drivers | Microsoft | Microsoft SDK/WDK licence terms |
| LLVM/clang (clang-cl, lld), MinGW-w64 GCC, Meson, Ninja, Python | Cross-compilers and build tools | Their respective projects | Apache-2.0 WITH LLVM-exception; GPL-3.0; Apache-2.0; Apache-2.0; PSF |
| NSIS | The Windows installer | NSIS contributors | zlib/libpng |
| RenderDoc | Frame-capture debugging | Baldur Karlsson and contributors | MIT |
| Yttrium | Studied for ideas (scheduler-ordered Venus work, paging node, clock calibration, Fast Startup note); no code copied | arehnman and contributors | BSD-3-Clause, MPL-2.0 for its viogpu3d changes |
| VirtualBox | Reference only (kept in `upstream/vbox`); no code used | Oracle and contributors | GPL-3.0 |

Our own code (the vgpu changes, the installer, tools and tests) is licensed under MITNC-1.1 (see [LICENSE](LICENSE)). Our patches to Mesa, Triton, DXVK, vkd3d-proton and
clvk are in [`patches/`](patches/).
