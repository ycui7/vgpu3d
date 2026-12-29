# vgpu3d 6-API Performance Benchmarks

Benchmark suite covering **GDI**, **Win32**, **OpenGL (Zink)**, **DirectX (Direct2D + D3D11 via Triton/DXVK)**, **Vulkan (Venus)**, and **OpenCL (Rusticl/Zink)** on Windows 11 guest (`viogpu3d` WDDM2 + VirtIO-GPU Venus) over an AMD RADV host iGPU.

## Test Environment

- **Guest OS:** Windows 11 Enterprise LTSC (x64), 16 GiB RAM, `hostmem=4G`, interactive RDP session (`1920x1129`, `Scanout = "blob"`, `bEnumerateHWBeforeSW = 1`, `fEnableWddmDriver = 1`)
- **Host GPU:** AMD Ryzen 7 9700X integrated RDNA2 GPU (Mesa RADV, `/dev/dri/renderD128`)
- **Benchmark Binary:** `src/umd/vgpu_bench/vgpu_bench.cpp` (`out/bench/vgpu_bench.exe`, `-O2`)
- **Methodology:** 3 consecutive trials per build, debug/trace/logging env vars unset (`DXVK_LOG_LEVEL`, `DXVK_LOG_PATH`, `VN_DEBUG`, `VN_PERF`, `VGPU_TRACE_*`). Reported values are the **median of 3 trials**.

---

## Baseline — Driver `1.0.26361.9004` (Commit `a4cc8e3`)

Raw data: `out/bench/baseline-1.0.26361.9004/` (3 trials, 0 crashes, 0 TDRs).

### Host & Efficiency Telemetry (Median of 3 Trials)

| Metric | Median | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|---:|
| Suite wall time | **58.8 s** | 66.3 s | 58.8 s | 58.1 s |
| Host `qemu-system-x86_64` CPU | **77.1 %** | 87.9 % | 77.1 % | 71.5 % |
| Host `virgl_render_server` CPU | **1.1 %** | — | 1.1 % | 1.1 % |
| Host iGPU busy (avg / max) | **11.7 % / 99 %** | 11.7 / 99 % | 12.1 / 94 % | 5.7 / 99 % |
| Host iGPU peak VRAM / GTT | **1250.8 / 486.3 MiB** | 1044.8 / 486.3 | 1268.8 / 486.8 | 1250.8 / 485.2 |

### 6-API Results (26 Metrics, Median of 3 Trials)

| API | Metric | Median | Unit | p50 (ms) | p95 (ms) | p99 (ms) | Spread |
|---|---|---:|---|---:|---:|---:|---:|
| **GDI** | `gdi_fillrect_256` | **94,679.22** | ops/s | — | — | — | 21.8% |
| **GDI** | `gdi_textout_49ch` | **75,690.49** | ops/s | — | — | — | 3.8% |
| **GDI** | `gdi_bitblt_720p` | **14,891.18** | MPix/s | 0.052 | 0.095 | 0.130 | 16.2% |
| **GDI** | `gdi_alphablend_720p` | **654.98** | MPix/s | 1.376 | 1.560 | 1.709 | 2.4% |
| **GDI** | `gdi_dib_upload_720p` | **52,445.92** | MB/s | 0.061 | 0.089 | 0.115 | 2.8% |
| **Win32** | `win32_move_resize` | **166.62** | ops/s | 6.515 | 8.194 | 8.705 | 7.4% |
| **Win32** | `win32_scroll_720p` | **10,829.78** | ops/s | 0.066 | 0.183 | 0.338 | 57.0% |
| **Win32** | `win32_dwm_flush` | **32.19** | FPS | 31.246 | 31.865 | 32.215 | 0.9% |
| **OpenGL** | `gl_clear_swap_720p` | **15.88** | FPS | 55.543 | 109.860 | 110.476 | 4.1% |
| **OpenGL** | `gl_drawcalls_2k` | **25.19** | kDraws/s | 60.036 | 109.725 | 172.712 | 6.2% |
| **OpenGL** | `gl_tex_upload_4MB` | **1,437.41** | MB/s | 0.780 | 1.102 | 20.909 | 34.1% |
| **OpenGL** | `gl_readpixels_720p` | **632.34** | MB/s | 0.795 | 39.035 | 40.190 | 13.3% |
| **DirectX** | `d2d_hw_rects_2k` | **28.81** | kPrims/s | 65.266 | 82.268 | 94.555 | 3.1% |
| **DirectX** | `d3d11_flip_present_720p` | **29.80** | FPS | 19.886 | 80.087 | 80.951 | 2.2% |
| **DirectX** | `d3d11_blt_present_720p` | **14.70** | FPS | 64.843 | 81.767 | 94.273 | 5.5% |
| **DirectX** | `d3d11_drawcalls_2k` | **255.64** | kDraws/s | 0.116 | 0.310 | 0.756 | 2.6% |
| **DirectX** | `d3d11_staging_readback_720p` | **3,853.38** | MB/s | 0.617 | 0.664 | 1.024 | 34.9% |
| **DirectX** | `d3d11_dynbuf_map_1MB` | **598.50** | MB/s | 1.050 | 2.130 | 31.907 | 17.5% |
| **DirectX** | `d3d11_shared_open_512` | **45,113.71** | us/op | 40.980 | 61.100 | 61.941 | 13.6% |
| **Vulkan** | `vk_submit_fence_lat` | **548.43** | us/submit | 0.539 | 0.557 | 1.025 | 3.2% |
| **Vulkan** | `vk_copy_h2d_4MB` | **7,277.91** | MB/s | 0.540 | 0.583 | 0.663 | 9.7% |
| **Vulkan** | `vk_copy_d2h_4MB` | **7,365.96** | MB/s | 0.539 | 0.562 | 0.576 | 0.5% |
| **OpenCL** | `cl_h2d_16MB` | **24,615.23** | MB/s | 0.614 | 0.808 | 0.836 | 10.0% |
| **OpenCL** | `cl_d2h_16MB` | **25,509.55** | MB/s | 0.579 | 0.789 | 0.806 | 10.0% |
| **OpenCL** | `cl_kernel_launch_lat` | **681.31** | us/launch | 0.571 | 0.647 | 1.129 | 34.1% |
| **OpenCL** | `cl_fp32_compute` | **219.53** | GFLOPS | 10.053 | 10.754 | 10.754 | 6.5% |

## Optimization Log

### Driver `1.0.26361.9006` vs `1.0.26361.9004` (Upgraded 3D Suite, Median of 3 Trials)

Upgraded `vgpu_bench.exe` renders real rotating 3D depth-buffered lit 256-cube scenes (3,072 triangles) in OpenGL (`gl_3d_scene_720p`) and D3D11 (`d3d11_3d_flip_720p`, `d3d11_3d_blt_720p`) plus a visible 2,000-triangle animated grid (`gl_drawcalls_2k`).

**Changes included in `1.0.26361.9006`:**
1. **Venus blob sync & high-res `RES_INFO` retry** (`vn_renderer_virtgpu_win32.c`, `vn_device_memory.c`): removed 4 redundant WDDM2 GPU pipeline drains per blob create/destroy, replaced `vkWaitRingSeqnoMESA` submit+drain with user-space ring-head wait (`vn_ring_wait_seqno`), and replaced raw `Sleep(1)` (15.6 ms tick) with a 100 µs high-resolution waitable timer.
2. **Venus WDDM2 monitored-fence CPU VA fast-path** (`vn_renderer_virtgpu_win32.c`): reads `D3DDDI_MONITORED_FENCE` `FenceValueCPUVirtualAddress` directly in `sim_syncobj` and `virtgpu_ioctl_wait`, avoiding per-submit `CreateEventA` / `DuplicateHandle` / `CloseHandle` churn.
3. **Venus adaptive spin in `vn_relax`** (`vn_common.h`, `vn_common.c`): 300 µs QPC-bounded spin (`YieldProcessor()` + periodic `SwitchToThread()`) before sleeping, avoiding Windows `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`'s ~500 µs minimum timer quantum on fast host GPU round-trips.
4. **KMD $O(1)$ allocation maps & inline DMA body** (`viogpu_adapter.{h,cpp}`, `viogpu_command.{h,cpp}`): replaced linear `m_KmtMapList` / `m_CookieMapList` walks under `m_PendingCreateLock` with 256-bucket hash tables, and added a 256-byte inline DMA body buffer in `VioGpuCommand`.

**Efficiency & Stability:**
- Host `qemu-system-x86_64` CPU dropped from **77.1%** → **55.3%** (-28%)
- Suite wall time dropped from **58.8 s** → **49.3 s** (-16%)
- **0 crashes, 0 TDRs** (`NO_CRASH_OR_TDR_EVENTS`, `vgpu VirtIO GPU 3D (WDDM) 1.0.26361.9006 OK`)

| API | Metric | `9004` | `9006` | Delta | `9004` p99 (ms) | `9006` p99 (ms) |
|---|---|---:|---:|---:|---:|---:|
| **GDI** | `gdi_fillrect_256` | 105,748.04 ops/s | 102,251.37 ops/s | -3.3% | — | — |
| **GDI** | `gdi_textout_49ch` | 71,164.45 ops/s | 65,862.01 ops/s | -7.5% | — | — |
| **GDI** | `gdi_bitblt_720p` | 15,549.31 MPix/s | 14,485.78 MPix/s | -6.8% | 0.092 | 0.116 |
| **GDI** | `gdi_alphablend_720p` | 655.59 MPix/s | 628.39 MPix/s | -4.1% | 1.629 | 1.978 |
| **GDI** | `gdi_dib_upload_720p` | 50,958.47 MB/s | 48,581.28 MB/s | -4.7% | 0.112 | 0.131 |
| **Win32** | `win32_move_resize` | 182.26 ops/s | 186.69 ops/s | +2.4% | 7.603 | 7.042 |
| **Win32** | `win32_scroll_720p` | 11,986.17 ops/s | 12,329.01 ops/s | +2.9% | 0.196 | 0.248 |
| **Win32** | `win32_dwm_flush` | 32.19 FPS | 32.19 FPS | 0.0% | 31.796 | 31.679 |
| **OpenGL** | `gl_3d_scene_720p` | 15.38 FPS | 15.84 FPS | +3.0% | 120.184 | 110.444 |
| **OpenGL** | `gl_drawcalls_2k` | 25.53 kDraws/s | **32.91 kDraws/s** | **+28.9%** | 250.183 | **110.069** |
| **OpenGL** | `gl_tex_upload_4MB` | 1,812.35 MB/s | **3,101.79 MB/s** | **+71.1%** | 19.426 | **9.696** |
| **OpenGL** | `gl_readpixels_720p` | 736.13 MB/s | **771.76 MB/s** | +4.8% | 40.840 | 43.385 |
| **DirectX** | `d2d_hw_rects_2k` | 31.76 kPrims/s | 28.55 kPrims/s | -10.1% | 86.804 | 100.795 |
| **DirectX** | `d3d11_3d_flip_720p` | 29.67 FPS | **31.36 FPS** | **+5.7%** | 80.196 | 80.171 |
| **DirectX** | `d3d11_3d_blt_720p` | 14.97 FPS | 14.62 FPS | -2.3% | 81.680 | 91.987 |
| **DirectX** | `d3d11_drawcalls_2k` | 383.87 kDraws/s | **551.55 kDraws/s** | **+43.7%** | 0.576 | **0.536** |
| **DirectX** | `d3d11_staging_readback_720p` | 5,266.58 MB/s | **5,762.69 MB/s** | **+9.4%** | 1.352 | **0.292** |
| **DirectX** | `d3d11_dynbuf_map_1MB` | 779.52 MB/s | **893.44 MB/s** | **+14.6%** | 9.198 | **2.660** |
| **DirectX** | `d3d11_shared_open_512` | 39,841.68 us/op | **1,337.89 us/op** | **-96.6% (29.8x)** | 50.887 | **2.029** |
| **Vulkan** | `vk_submit_fence_lat` | 570.31 us/submit | **22.20 us/submit** | **-96.1% (25.7x)** | 1.044 | **0.033** |
| **Vulkan** | `vk_copy_h2d_4MB` | 6,739.85 MB/s | **19,039.46 MB/s** | **+182.5% (2.8x)** | 1.030 | **0.232** |
| **Vulkan** | `vk_copy_d2h_4MB` | 7,036.89 MB/s | **17,515.31 MB/s** | **+148.9% (2.5x)** | 1.022 | **0.252** |
| **OpenCL** | `cl_h2d_16MB` | 24,428.08 MB/s | **25,538.54 MB/s** | +4.5% | 0.859 | **0.777** |
| **OpenCL** | `cl_d2h_16MB` | 26,783.44 MB/s | **27,348.74 MB/s** | +2.1% | 0.753 | **0.603** |
| **OpenCL** | `cl_kernel_launch_lat` | 597.41 us/launch | **49.92 us/launch** | **-91.6% (12.0x)** | 0.888 | **0.077** |
| **OpenCL** | `cl_fp32_compute` | 219.62 GFLOPS | 219.94 GFLOPS | +0.1% | 10.436 | 10.512 |

### Driver `1.0.26361.9008` (Full KMD + Venus + Triton UMD + 60 Hz RDP) vs `1.0.26361.9004`

Adds optimized `vgpu_d3d11.dll` (`vgpuBltSource` 100 ms pipelining threshold + `vgpuFastRun >= 2`, contiguous row-copy fast-path, automatic `SM_REMOTESESSION` blob scanout) and `DWMFRAMEINTERVAL = 15` (60 Hz RDP).

- **Suite wall time:** **58.8 s** → **39.1 s** (-33.5%)
- **Stability:** 0 crashes / 0 TDRs during all 3 trials (`vgpu VirtIO GPU 3D (WDDM) 1.0.26361.9008 OK`)

| API | Metric | `9004` | `9008` | Delta | `9004` p99 (ms) | `9008` p99 (ms) |
|---|---|---:|---:|---:|---:|---:|
| **Win32** | `win32_dwm_flush` | 32.19 FPS | **65.41 FPS** | **+103.2% (2.0x)** | 31.796 | **15.626** |
| **OpenGL** | `gl_3d_scene_720p` | 15.38 FPS | **16.61 FPS** | **+8.1%** | 120.184 | **110.073** |
| **OpenGL** | `gl_drawcalls_2k` | 25.53 kDraws/s | **33.74 kDraws/s** | **+32.2%** | 250.183 | **109.716** |
| **OpenGL** | `gl_tex_upload_4MB` | 1,812.35 MB/s | **2,481.75 MB/s** | **+36.9%** | 19.426 | **1.574** |
| **OpenGL** | `gl_readpixels_720p` | 736.13 MB/s | **889.60 MB/s** | **+20.8%** | 40.840 | 39.750 |
| **DirectX** | `d2d_hw_rects_2k` | 31.76 kPrims/s | **41.40 kPrims/s** | **+30.3%** | 86.804 | 94.112 |
| **DirectX** | `d3d11_3d_flip_720p` | 29.67 FPS | **57.66 FPS** | **+94.3% (1.94x)** | 80.196 | **60.132** |
| **DirectX** | `d3d11_3d_blt_720p` | 14.97 FPS | **20.72 FPS** | **+38.4%** | 81.680 | 92.888 |
| **DirectX** | `d3d11_drawcalls_2k` | 383.87 kDraws/s | **554.96 kDraws/s** | **+44.6%** | 0.576 | **0.528** |
| **DirectX** | `d3d11_staging_readback_720p` | 5,266.58 MB/s | **7,849.98 MB/s** | **+49.1%** | 1.352 | **0.301** |
| **DirectX** | `d3d11_dynbuf_map_1MB` | 779.52 MB/s | **855.12 MB/s** | **+9.7%** | 9.198 | **6.526** |
| **DirectX** | `d3d11_shared_open_512` | 39,841.68 us/op | **4,591.86 us/op** | **-88.5% (8.7x)** | 50.887 | 40.722 |
| **Vulkan** | `vk_submit_fence_lat` | 570.31 us/submit | **22.16 us/submit** | **-96.1% (25.7x)** | 1.044 | **0.033** |
| **Vulkan** | `vk_copy_h2d_4MB` | 6,739.85 MB/s | **17,638.50 MB/s** | **+161.7% (2.6x)** | 1.030 | **0.270** |
| **Vulkan** | `vk_copy_d2h_4MB` | 7,036.89 MB/s | **17,527.20 MB/s** | **+149.1% (2.5x)** | 1.022 | **0.237** |
| **OpenCL** | `cl_kernel_launch_lat` | 597.41 us/launch | **53.05 us/launch** | **-91.1% (11.3x)** | 0.888 | **0.073** |

### Driver `1.0.26361.9012` (KMD `DwmComposing` BltDefer Fix + Fast Present-Fence Spin + `DWMFRAMEINTERVAL=8`) vs `1.0.26361.9004`

Adds KMD `VioGpuAdapter::DwmComposing()` fix (return `FALSE` when `m_DwmEndTime == 0` under RDP/blob scanout so blt presents don't stall on `BltThread`'s 15.6 ms kernel timer), a 1.5 ms shared-memory `ID3D11Fence::GetCompletedValue` spin fast-path in `tritonPresentFlushAndGate` (`tritonDxgi.c`), and `DWMFRAMEINTERVAL = 8` (125 Hz RDP).

- **Suite wall time:** **58.8 s** → **36.0 s** (-38.8%)
- **Stability:** 0 crashes / 0 TDRs (`vgpu VirtIO GPU 3D (WDDM) 1.0.26361.9012 OK`)

| API | Metric | `9004` Baseline | `9012` Optimized | Delta | `9012` p50 (ms) | `9012` p99 (ms) |
|---|---|---:|---:|---:|---:|---:|
| **Win32** | `win32_dwm_flush` | 32.19 FPS | **125.22 FPS** | **+289.0% (3.9x)** | 8.063 | 8.455 |
| **OpenGL** | `gl_3d_scene_720p` | 15.38 FPS | **16.69 FPS** | **+8.5%** | 49.847 | 119.882 |
| **OpenGL** | `gl_drawcalls_2k` | 25.53 kDraws/s | **34.62 kDraws/s** | **+35.6%** | 49.255 | 110.270 |
| **OpenGL** | `gl_tex_upload_4MB` | 1,812.35 MB/s | **2,232.07 MB/s** | **+23.2%** | 1.057 | 13.003 |
| **OpenGL** | `gl_readpixels_720p` | 736.13 MB/s | **1,104.99 MB/s** | **+50.1%** | 0.378 | 40.389 |
| **DirectX** | `d2d_hw_rects_2k` | 31.76 kPrims/s | **57.71 kPrims/s** | **+81.7%** | 33.200 | 56.319 |
| **DirectX** | `d3d11_3d_flip_720p` | 29.67 FPS | **70.28 FPS** | **+136.9% (2.4x)** | **10.041** | 50.064 |
| **DirectX** | `d3d11_3d_flip_3buf_720p` | — | **63.79 FPS** | — | **10.180** | 60.174 |
| **DirectX** | `d3d11_3d_blt_720p` | 14.97 FPS | **31.91 FPS** | **+113.2% (2.1x)** | 37.781 | 50.286 |
| **DirectX** | `d3d11_drawcalls_2k` | 383.87 kDraws/s | **1,067.77 kDraws/s** | **+178.2% (2.8x)** | 0.119 | 0.506 |
| **DirectX** | `d3d11_staging_readback_720p` | 5,266.58 MB/s | **19,297.36 MB/s** | **+266.4% (3.7x)** | 0.175 | 0.363 |
| **DirectX** | `d3d11_dynbuf_map_1MB` | 779.52 MB/s | **885.20 MB/s** | **+13.6%** | 1.038 | 4.978 |
| **DirectX** | `d3d11_shared_open_512` | 39,841.68 us/op | **1,353.27 us/op** | **-96.6% (29.4x)** | 0.927 | 1.926 |
| **Vulkan** | `vk_submit_fence_lat` | 570.31 us/submit | **22.63 us/submit** | **-96.0% (25.2x)** | 0.021 | 0.041 |
| **Vulkan** | `vk_copy_h2d_4MB` | 6,739.85 MB/s | **19,186.19 MB/s** | **+184.7% (2.8x)** | 0.195 | 0.258 |
| **Vulkan** | `vk_copy_d2h_4MB` | 7,036.89 MB/s | **17,470.05 MB/s** | **+148.3% (2.5x)** | 0.227 | 0.252 |
| **OpenCL** | `cl_kernel_launch_lat` | 597.41 us/launch | **49.64 us/launch** | **-91.7% (12.0x)** | 0.048 | 0.075 |


---

### Optimization 7 — Remove Redundant `VIRTIO_GPU_FLAG_FENCE` on Synchronous / Non-Ring `CtrlQueue` Commands (`1.0.26361.9016`)

**Root cause discovered via per-stage profiling:**
- Profiling showed offscreen 256-cube 3D rendering already ran at **3,867 FPS** (`0.26 ms/frame`), while onscreen D3D11 Flip/Blt and OpenGL `glFinish` quantized to exact **10.0 ms** multiples (`10.0 ms`, `19.9 ms`, `49.8 ms`).
- In `src/kmd3d/viogpu/common/viogpu_queue.cpp`, `CtrlQueue` unconditionally attached `VIRTIO_GPU_FLAG_FENCE` to synchronous control-queue commands (`RESOURCE_CREATE_BLOB`, `CTX_DESTROY`, `CTX_ATTACH_RESOURCE`/`DETACH`, `TRANSFER_TO_HOST_3D`/`FROM_HOST_3D`, `RESOURCE_MAP_BLOB`, `RESOURCE_UNMAP_BLOB`, `RESOURCE_UNREF`) and to ring-0 / non-ring `SUBMIT_3D` commands.
- In QEMU `virtio-gpu-virgl`, any command carrying `VIRTIO_GPU_FLAG_FENCE` without an async `RING_IDX` (`ring_idx != 0`) is parked on `g->fenceq` and only retired by QEMU's **10 ms `fence_poll` timer** — adding up to 10 ms of artificial latency to commands that already executed synchronously in `virtio_gpu_virgl_process_cmd`.

**Change (`src/kmd3d/viogpu/common/viogpu_queue.cpp`, `src/kmd3d/viogpu/viogpu3d/viogpu_adapter.cpp`):**
- Removed `VIRTIO_GPU_FLAG_FENCE` from synchronous resource/context/map/unmap/unref/transfer commands and from `ring_idx == 0` / non-ring `SUBMIT_3D` (preserving `VIRTIO_GPU_FLAG_FENCE | VIRTIO_GPU_FLAG_RING_IDX` for async event/present fence rings with `ring_idx != 0`).
- Reverted the experimental `FlipImmediateMmIo = TRUE` flag so presentation stays tear-free by default.

#### Verified Results (`1.0.26361.9016`, 3 trials, RDP active, 0 crashes / 0 TDRs)

| API | Metric | Baseline (`9004`) | `9016` (Trial 3) | Gain vs Baseline | `p50` (ms) | `p99` (ms) |
|---|---|---:|---:|---:|---:|---:|
| **Win32** | `win32_dwm_flush` | 32.19 FPS | **125.09 FPS** | **3.9x** | 8.078 | 8.294 |
| **OpenGL** | `gl_3d_scene_720p` | 15.38 FPS | **508.96 FPS** | **33.1x** | 1.636 | 4.463 |
| **OpenGL** | `gl_drawcalls_2k` | 25.53 kDraws/s | **543.43 kDraws/s** | **21.3x** | 3.327 | 7.365 |
| **OpenGL** | `gl_readpixels_720p` | 736.13 MB/s | **4,765.27 MB/s** | **6.5x** | 0.338 | 3.033 |
| **DirectX** | `d2d_hw_rects_2k` | 31.76 kPrims/s | **669.03 kPrims/s** | **21.1x** | 1.447 | 29.631 |
| **DirectX** | `d3d11_3d_flip_720p` | 29.67 FPS | **1,223.04 FPS** | **41.2x** | 0.834 | 1.748 |
| **DirectX** | `d3d11_3d_flip_3buf_720p` | 30.26 FPS | **1,234.29 FPS** | **40.8x** | 0.831 | 1.724 |
| **DirectX** | `d3d11_3d_blt_720p` | 14.97 FPS | **886.36 FPS** | **59.2x** | 1.055 | 2.238 |
| **DirectX** | `d3d11_drawcalls_2k` | 383.87 kDraws/s | **9,615.57 kDraws/s** | **25.0x** | 0.108 | 0.357 |
| **DirectX** | `d3d11_staging_readback_720p` | 5,266.58 MB/s | **20,832.10 MB/s** | **4.0x** | 0.164 | 0.213 |
| **DirectX** | `d3d11_shared_open_512` | 39,841.68 us/op | **1,100.39 us/op** | **36.2x** | 0.972 | 1.364 |
| **Vulkan** | `vk_submit_fence_lat` | 570.31 us/submit | **21.81 us/submit** | **26.1x** | 0.021 | 0.031 |
| **Vulkan** | `vk_copy_h2d_4MB` | 6,739.85 MB/s | **19,634.79 MB/s** | **2.9x** | 0.189 | 0.266 |
| **Vulkan** | `vk_copy_d2h_4MB` | 7,036.89 MB/s | **17,560.93 MB/s** | **2.5x** | 0.227 | 0.236 |
| **OpenCL** | `cl_kernel_launch_lat` | 597.41 us/launch | **48.80 us/launch** | **12.2x** | 0.047 | 0.068 |
| **OpenCL** | `cl_fp32_compute` | 220.60 GFLOPS | **455.24–522.28 GFLOPS** | **2.1–2.4x** | 4.100 | 4.154 |

---

### Automated Tear-Free Frame Validation (`vgpu_tear_check.exe`)

- Tool: `src/umd/vgpu_bench/vgpu_tear_check.cpp` (`out/bench/vgpu_tear_check.exe`, deployed at `C:\vgpu\bench\vgpu_tear_check.exe`).
- Method: Alternates full-frame RED/BLUE background with a 32 px sweeping vertical WHITE bar at 1280x720 while a concurrent observer captures composited DWM desktop frames (`GDI DWM Desktop BitBlt` in RDP sessions, `DXGI OutputDuplication` on local console) and inspects 32 horizontal scanlines per frame for color-split tears, vertical bar shear, or black/incomplete frames.

| Mode | Producer FPS | Captured Frames | Torn (Color) | Torn (Shear) | Corrupt | Result |
|---|---:|---:|---:|---:|---:|---|
| `FLIP_DISCARD 2buf sync=0` | 1,121.2 FPS | 89 | **0** | **0** | **0** | **PASS** |
| `FLIP_DISCARD 3buf sync=0` | 1,119.1 FPS | 85 | **0** | **0** | **0** | **PASS** |
| `FLIP_DISCARD 2buf sync=1` | 126.1 FPS | 117 | **0** | **0** | **0** | **PASS** |
| `OpenGL double-buffered` | 66.5 FPS | 104 | **0** | **0** | **0** | **PASS** |
| `DISCARD(Blt) 1buf sync=0` | 847.4 FPS | 82 | 1 | 0 | 0 | Expected (legacy 1-buf Blt without `BltDefer`) |


---

### Driver `1.0.26361.9079` — Performance Round 1 Reconstruction (DWMFRAMEINTERVAL + UMD blt pipeline + KMD DwmComposing + present-fence spin + fence removal)

Reconstructed the pre-crash performance campaign on the 9077 crash-fix base (release KMD, release Venus, DXVK 3.1.1; 3 trials, median; RDP active 1920x1080, `Scanout = "blob"`, machine env cleared of `MESA_LOG*`/`DXVK_LOG_*`).

**Changes included in `1.0.26361.9079`:**
1. **125 Hz RDP cadence (guest registry):** `HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations\DWMFRAMEINTERVAL = 8` (REG_DWORD, milliseconds/frame; MS KB 2885213). The `Control\GraphicsDrivers\DWMFRAMEINTERVAL` path is ignored by DWM (verified on intermediate 9078: `win32_dwm_flush` stayed 32 FPS with that key; moving the value to `Terminal Server\WinStations` gave 125.75 FPS).
2. **UMD blt pipeline (`src/umd3d/vgpu_triton_backend.c`):** `vgpuBltSource` pipelining window 50 ms → 100 ms (`qpf/20` → `qpf/10`), `vgpuFastRun >= 8` → `>= 2`, and a contiguous row-copy fast-path (when mapped staging `RowPitch == width*4`, one whole-frame copy + flat swizzle instead of per-row copies).
3. **KMD `DwmComposing` guard (`viogpu_adapter.cpp`):** return `FALSE` when `m_DwmEndTime == 0 && !m_FbPresentActive` (RDP/blob scanout: DWM's FB_PRESENT brackets never reach the KMD), so blt presents are not parked on `BltThread`'s timer.
4. **Fast present-fence spin (`tritonDxgi.c`):** 1.5 ms shared-memory `ID3D11Fence::GetCompletedValue` spin before the event wait in `tritonPresentFlushAndGate`.
5. **Removed `VIRTIO_GPU_FLAG_FENCE` from synchronous / non-ring `CtrlQueue` commands (`viogpu_queue.cpp`):** CreateResourceBlob, DestroyCtx, CtxResource, CtxResourceSync, TransferHostCmd, MapBlob/MapBlobSync, UnmapBlob/UnmapBlobSync, DestroyResource, and `SUBMIT_3D` with `ring_idx == 0`; kept `VIRTIO_GPU_FLAG_FENCE | VIRTIO_GPU_FLAG_RING_IDX` only for async ring submits with `ring_idx != 0`. QEMU's 10 ms `fence_poll` timer parked every fenced synchronous command; removing the 10 ms quantization lifted all onscreen 3D rates.
6. Release KMD built with `build/build_kmd3d.sh release /workspace/driver/src/kmd3d` (`/DNDEBUG /DDBG=0`, no COM_DEBUG); `DriverVer=12/28/2026,1.0.26361.9079`.

**Stability:** 3 trials, **0 Application 1000 crashes, 0 System 4101 TDRs**. RDP/VNC scenario (8 connections + 3 explorer cycles each): all logins/desktops OK, **0 Application 1000/1001 and 0 System 1001/4101 since mark**, no DWM restarts, VM not rebooted. (Two Event 1001 `Fault bucket , type 0` entries during the first scenario run were stale WER re-reports of the pre-existing 2026-12-28 09:21 BSOD minidump and 2026-12-27 `ResourceTimeout` dump — no new dump, no System 1001; the stale WER report-queue entries were cleared.)

**Efficiency (3 trials):** suite wall **6.8 s** median (13.07 / 6.80 / 6.61 s); host `qemu-system-x86_64` CPU **205.8–255.1 %**; host iGPU busy avg **12.0 / 36.0 / 26.1 %** (max 95–99 %).

#### Full 27-metric result (`1.0.26361.9079`, median of 3 trials)

| API | Metric | `9004` | `9079` | Gain vs 9004 | `9079` p50 (ms) | `9079` p95 (ms) | `9079` p99 (ms) |
|---|---|---:|---:|---:|---:|---:|---:|
| **GDI** | `gdi_fillrect_256` | 94,679.22 | **94,240.23** | -0.5% | — | — | — |
| **GDI** | `gdi_textout_49ch` | 75,690.49 | **60,822.00** | -19.6% | — | — | — |
| **GDI** | `gdi_bitblt_720p` | 14,891.18 | **15,563.49** | +4.5% | 0.052 | 0.083 | 0.122 |
| **GDI** | `gdi_alphablend_720p` | 654.98 | **580.70** | -11.3% | 1.447 | 1.991 | 3.022 |
| **GDI** | `gdi_dib_upload_720p` | 52,445.92 | **47,095.30** | -10.2% | 0.063 | 0.136 | 0.163 |
| **Win32** | `win32_move_resize` | 166.62 | **317.41** | +90.5% | 2.663 | 6.537 | 7.686 |
| **Win32** | `win32_scroll_720p` | 10,829.78 | **7,487.66** | -30.9% | 0.069 | 0.230 | 1.720 |
| **Win32** | `win32_dwm_flush` | 32.19 | **125.75** | 3.9x | 8.058 | 8.188 | 8.233 |
| **OpenGL** | `gl_3d_scene_720p` | 15.38 | **324.74** | 21.1x | 2.348 | 8.879 | 12.504 |
| **OpenGL** | `gl_drawcalls_2k` | 25.53 | **274.07** | 10.7x | 5.502 | 16.656 | 20.613 |
| **OpenGL** | `gl_tex_upload_4MB` | 1,812.35 | **3,518.91** | +94.2% | 0.747 | 1.769 | 6.822 |
| **OpenGL** | `gl_readpixels_720p` | 736.13 | **2,567.41** | 3.5x | 0.744 | 3.792 | 4.473 |
| **DirectX** | `d2d_hw_rects_2k` | 31.76 | **542.18** | 17.1x | 1.905 | 11.336 | 31.326 |
| **DirectX** | `d3d11_3d_flip_720p` | 29.67 | **1,193.36** | 40.2x | 0.737 | 1.523 | 1.977 |
| **DirectX** | `d3d11_3d_flip_3buf_720p` | 30.26 | **1,188.71** | 39.3x | 0.718 | 1.511 | 1.783 |
| **DirectX** | `d3d11_3d_blt_720p` | 14.97 | **766.47** | 51.2x | 1.213 | 2.027 | 2.834 |
| **DirectX** | `d3d11_drawcalls_2k` | 383.87 | **7,341.98** | 19.1x | 0.118 | 0.293 | 0.349 |
| **DirectX** | `d3d11_staging_readback_720p` | 5,266.58 | **5,518.14** | +4.8% | 0.612 | 1.018 | 1.025 |
| **DirectX** | `d3d11_dynbuf_map_1MB` | 779.52 | **1,019.16** | +30.7% | 1.049 | 1.839 | 3.992 |
| **DirectX** | `d3d11_shared_open_512` | 39,841.68 | **1,452.50** | -96.4% | 1.316 | 2.052 | 2.514 |
| **Vulkan** | `vk_submit_fence_lat` | 570.31 | **557.25** | -2.3% | 0.540 | 0.582 | 1.029 |
| **Vulkan** | `vk_copy_h2d_4MB` | 6,739.85 | **7,269.44** | +7.9% | 0.540 | 0.554 | 0.584 |
| **Vulkan** | `vk_copy_d2h_4MB` | 7,036.89 | **7,186.17** | +2.1% | 0.540 | 0.566 | 1.018 |
| **OpenCL** | `cl_h2d_16MB` | 24,428.08 | **24,407.96** | -0.1% | 0.608 | 0.821 | 0.856 |
| **OpenCL** | `cl_d2h_16MB` | 26,783.44 | **26,981.45** | +0.7% | 0.570 | 0.602 | 0.765 |
| **OpenCL** | `cl_kernel_launch_lat` | 597.41 | **600.51** | +0.5% | 0.574 | 0.659 | 1.025 |
| **OpenCL** | `cl_fp32_compute` | 219.62 | **494.00** | 2.2x | 4.339 | 4.394 | 4.394 |

#### Target comparison vs prior campaign

| Target | `9004` | `9008` | `9012` | `9016` | `9079` | Round 1 result |
|---|---:|---:|---:|---:|---:|---|
| `win32_dwm_flush` | 32.19 | 65.41 | 125.22 | 125.09 | **125.75 FPS** | PASS (>= 60) |
| `d3d11_3d_flip_720p` | 29.67 | 57.66 | 70.28 | 1,223.04 | **1,193.36 FPS** | PASS (>= 60) |
| `d3d11_3d_blt_720p` (stretch) | 14.97 | 20.72 | 31.91 | 886.36 | **766.47 FPS** | PASS (>= 60) |
| `gl_3d_scene_720p` (stretch) | 15.38 | 16.61 | 16.69 | 508.96 | **324.74 FPS** | PASS (>= 60) |
