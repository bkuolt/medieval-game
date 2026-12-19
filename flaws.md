# Detailed Engine & Graphics Audit (Core Engine, Improvements & Feature Roadmap)

> **Navigation:** [← Game Guide (`GAME.md`)](./docs/game/GAME.md) · [Engine Handbook (`ENGINE.md`)](./docs/engine/ENGINE.md) · [Documentation Index](./docs/README.md)

**Date:** 2026-12-19  
**Audited Revision:** Working tree on top of `1317e59` (including pending v0.4 changes across 34 engine files)  
**Scope:**
1. **RHI & GPU Context** (`engine/src/rhi/**`, `engine/src/gpu/Context.*`, `Handle.hpp`)
2. **Render Pipeline & Scene Rendering** (`engine/src/gpu/Pipeline*.{hpp,cpp}`, `DrawHelpers.hpp`, `Uniforms.hpp`, `Skybox.*`, `AabbRenderer.*`, `GpuCuller.*`, `SpriteRenderer.*`, `ShaderManager.*`, `EngineCore.cpp`)
3. **Shaders & Lighting Model** (`engine/src/gpu/shaders/*.wgsl`, `common/*.wgsl`, `engine/web/shaders/*`, interfaces to `TerrainPass.cpp` / `WaterPass.cpp`)
4. **Post-Processing, Shadows & Ray Tracing** (`ShadowPass.*`, `PostProcessPass*.{hpp,cpp}`, `RayTracing*.{hpp,cpp}`, `rt_*.wgsl`)
5. **Core Engine** (`engine/src/core/**`, `engine/src/engine/**`, `engine/src/scene/**`, `engine/src/audio/**`)

> **Legend:**  
> - **`[KNOWN]`** = previously noted in the earlier `v0.4` specification (archived at Git tag `0.4`, summarized in [`docs/game/GAME.md`](./docs/game/GAME.md)); listed here only where residual bugs remain or new details were uncovered.  
> - **Corrections to the `v0.4` plan:** Several originally planned items are already implemented in the current working tree (`lights[32]`, `isBark` exclusion in `PipelineHelpers.hpp`, 3×3 `gtao_blur`, `AutoExposure` gating, `instanceCustomData` packing, and `UpdateTransformsImpl` without `unordered_set` — the remaining `unordered_set` allocations live in `SceneTraversal.hpp`, see `C-10`).  
> - **Transparency:** `game/src/render/*` was not audited exhaustively; only concrete engine-game interfaces (`TerrainPass.cpp` mip bug, `WaterPass`, `MedievalApp.cpp`) were inspected.

---

## Executive Summary — Top 10 High-Impact Findings

| # | Severity | Area | Core Issue | Why It Matters Immediately |
|---|---|---|---|---|
| 1 | **CRITICAL** | Shader | `tonemapAgX` (`S-01`) returns sRGB-encoded values instead of linear → **double gamma (`x^(1/5.28)`)** | v0.4 enables `AgX` by default → the entire frame looks washed out, milky, and over-brightened |
| 2 | **CRITICAL** | Pipeline / Shader | `defaultSampler` (`Repeat`, 16× aniso) (`P-02`) bound for `brdfLutTexture` and `opaqueColorTexture` | Wrap seams at grazing angles and edge bleeding on frosted glass |
| 3 | **CRITICAL** | Post-Process | `needsLinearDepth` (`PP-02`) ignores SSR & God Rays; FXAA reads stale depth | Broken SSR, God Rays shining through walls, stale depth masks |
| 4 | **CRITICAL** | Core Engine | `OcclusionBuffer::RasterizeOccluder` (`C-02`) treats foliage/instances/glass as solid walls | Entire villages can be occluded behind one instanced forest AABB (over-occlusion) |
| 5 | **CRITICAL** | Core Engine | `Camera` (`C-01`) inverts pitch sign between `Orbit`, `Fly`, and `SetPositionAndTarget` | Mode switches or teleports flip the view direction or place the camera underground |
| 6 | **CRITICAL** | Pipeline | `Skybox` (`P-01`) retains a dangling cubemap view handle after IBL preset changes | Use-after-free / black sky / validation crash after switching presets |
| 7 | **CRITICAL** | Pipeline | `AabbRenderer::FlushAABBLines` (`P-03`) destroys its VBO mid-render-pass & overwrites slot 15 | UAF on buffer growth and wrong projection beyond 16 flushes/frame |
| 8 | **CRITICAL** | RHI (Vulkan) | No deferred destruction + deadlock risk in `PresentSurface` (`R-01`) | GPU UAF under frame overlap, layout leaks, and potential queue hang |
| 9 | **HIGH** | Pipeline / Shader | `pbr.wgsl` (`P-10`) performs 8 unconditional texture fetches before `discard`/`Unlit` + 8 bump taps | Heavy wasted fragment bandwidth on overdraw and foliage cutouts |
| 10 | **HIGH** | Pipeline / RHI | All `CpuRing` buffers write to offset 0 (`P-06`, only "safe" due to a hidden per-frame sync stall) | Eliminates CPU–GPU parallelism and blocks `kMaxFramesInFlight = 2` |

**Quick-win forecast:** **P0/P1 fixes** alone (~1–2 days of work) eliminate the AgX double-gamma bug, most glass/BRDF/outline/occlusion artifacts, save **up to 7–15 texture fetches per pixel**, remove the redundant 4× MSAA resolve when no transmissive geometry is visible, and stop unnecessary `2048²` shadow redraws when wind is calm.

---

## Table of Contents

1. [RHI & GPU Context (`R-01` – `R-20`)](#1-rhi--gpu-context)
2. [Render Pipeline & Scene Rendering (`P-01` – `P-19`)](#2-render-pipeline--scene-rendering)
3. [Shaders & Lighting Model (`S-01` – `S-20`)](#3-shaders--lighting-model)
4. [Post-Processing, Shadows & Ray Tracing (`PP-01` – `PP-18`)](#4-post-processing-shadows--ray-tracing)
5. [Core Engine (`C-01` – `C-22`)](#5-core-engine)
6. [Recommended Improvements & Features](#6-recommended-improvements--features)
7. [Prioritized Implementation Roadmap](#7-prioritized-implementation-roadmap)

---

## 1. RHI & GPU Context

Audited files: `engine/src/rhi/{Types,Handles,SlotPool,Descriptors,CommandList,Backend,Device}.*`, `engine/src/rhi/vulkan/*`, `engine/src/rhi/webgpu/*`, `engine/src/gpu/Context.*`, `engine/src/gpu/Handle.hpp`.

### R-01 · [CRITICAL] No Deferred Destruction in `VulkanBackend` + Permanent Layout Leak
- **Location:** `engine/src/rhi/vulkan/VulkanResources.cpp:417-476`, `engine/src/rhi/vulkan/VulkanCommon.hpp:253-254`, `engine/src/rhi/vulkan/VulkanBackend.cpp:366-384`
- **Problem:** `DestroyBuffer`, `DestroyTexture`, `DestroyTextureView`, `DestroySampler`, `DestroyShader`, `DestroyBindGroup`, `DestroyRenderPipeline`, `DestroyComputePipeline`, and `DestroyQuerySet` release native Vulkan/VMA objects **immediately** (`vmaDestroyBuffer`, `freeDescriptorSets`, `destroyPipeline`). `DestroyBindGroupLayout` (line 449) and `DestroyPipelineLayout` (line 455) push handles onto `retiredDescriptorSetLayouts_` / `retiredPipelineLayouts_`, which are **only drained inside `Shutdown()`** (`VulkanBackend.cpp:366-384`).
- **Impact:** Stability / memory leak. The only reason this does not currently crash is the synchronous `waitForFences` inside every `Submit()`. Enabling true frame overlap (`kMaxFramesInFlight = 2`) will immediately cause GPU use-after-free, while `retired*Layouts_` grows monotonically.
- **Recommendation:** Introduce a per-frame-slot fence/timeline-semaphore-tagged `DeletionQueue` and drain it once the corresponding frame fence signals (including descriptor/pipeline layouts).

### R-02 · [CRITICAL] Deadlock Risk in `VulkanBackend::PresentSurface()` & Ignored Sync Errors `[KNOWN]` (new detail)
- **Location:** `engine/src/rhi/vulkan/VulkanSwapchain.cpp:215-273`, `engine/src/rhi/vulkan/VulkanCommand.cpp:400-440, 604-612`
- **Problem:** `[KNOWN]` `plan/13:376` already notes the double synchronous `waitForFences`. Newly discovered: `AcquireNextSurfaceView()` resets `frameFences_[frameIndex_]` (line 234), yet `Submit()` passes `fence = {}` (`VulkanCommand.cpp:611`). Only `PresentSurface()` signals both the fence and `renderFinishedSemaphores_`:
  ```cpp
  if (const vk::CommandBuffer cmd{BeginOneTimeCommands()}) {
      ...
      EndAndSubmitOneTimeCommands(cmd, frameFences_[frameIndex_], ...);
  }
  const vk::Result presRes{graphicsQueue_.presentKHR(&presentInfo)};
  ```
  If `BeginOneTimeCommands()` fails, both the fence **and** the present semaphore remain unsignaled while `presentKHR` waits on them → **GPU/queue deadlock**. Additionally, return values from `cmd.end()`, `resetFences`, `submit2`, and `waitForFences` are discarded.
- **Impact:** Stability / performance (two full CPU–GPU stalls per frame; zero overlap despite `kMaxFramesInFlight = 2`).
- **Recommendation:** Maintain a dedicated `VkCommandPool`, `VkCommandBuffer`, and render fence per frame slot; merge the render-pass submit and present-layout transition into a **single** submit, check all `vk::Result` values, and never call `presentKHR` on failure.

### R-03 · [HIGH] Silent Index Shift for Invalid Handles in Bindless `textureViewArray` (Vulkan)
- **Location:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:295-315` vs. `engine/src/rhi/webgpu/WebGpuPipelines.cpp:185-197`
- **Problem:** Vulkan silently skips invalid entries (`if (!tvRec || !tvRec->view) { continue; }`), whereas WebGPU correctly returns `std::unexpected(...)`.
- **Impact:** Visual / correctness (Vulkan). Any invalid slot shifts **every subsequent texture index by -1**, causing shaders to sample the wrong textures.
- **Recommendation:** Match WebGPU by returning an error immediately (and freeing `vkSet`), or consistently substitute a valid fallback `TextureView`.

### R-04 · [HIGH] Unchecked Bindless Flags in `CreateBindGroupLayout` & Unreused `DescriptorPool` Slots
- **Location:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:46-57, 110-165`
- **Problem:** (1) When `count > 1u`, `ePartiallyBound | eUpdateUnusedWhilePending | eUpdateAfterBind | eUpdateAfterBindPool` are set without checking `caps_.supportsBindlessTextures`. (2) `AllocateDescriptorSet` allocates solely from `descriptorPools_.back()` (line 149) — slots freed in older pools are **never reused**, so `descriptorPools_` grows monotonically.
- **Impact:** Stability / memory leak / validation errors on drivers lacking `descriptorIndexing`.
- **Recommendation:** Return an error when `!caps_.supportsBindlessTextures && count > 1u`; iterate across all pools during allocation or adopt a freelist / linear per-frame pool scheme.

### R-05 · [HIGH] `VulkanBackend::CreateBuffer` Allocates Static Buffers as `HOST_VISIBLE | MAPPED`
- **Location:** `engine/src/rhi/vulkan/VulkanResources.cpp:25-36`, `engine/src/rhi/Descriptors.hpp:61`
- **Problem:**
  ```cpp
  const bool hostWrite{HasFlag(desc.usage, BufferUsage::CpuRing) || HasFlag(desc.usage, BufferUsage::Uniform) ||
                       HasFlag(desc.usage, BufferUsage::CopyDst) || !desc.initialData.empty()};
  ```
  Because `BufferDesc::usage` defaults to `Vertex | CopyDst`, nearly **all** static VBOs/IBOs/SSBOs are allocated with `HOST_ACCESS_SEQUENTIAL_WRITE | MAPPED`.
- **Impact:** Performance / VRAM (exhausts limited ReBAR budget, or places buffers in system RAM instead of `DEVICE_LOCAL` on non-ReBAR systems).
- **Recommendation:** Restrict `hostWrite` strictly to `CpuRing` (and optionally small `Uniform` buffers); populate static geometry as pure `DEVICE_LOCAL` via a staging ring.

### R-06 · [HIGH] Sync-Stall & Allocation Storm on Every `WriteTexture` / `WriteBuffer` (+ CPU Copy in WebGPU)
- **Location:** `engine/src/rhi/vulkan/VulkanResources.cpp:287-302, 318-375`; `engine/src/rhi/webgpu/WebGpuResources.cpp:328-350`
- **Problem:** In Vulkan, every `WriteTexture` (each individual mip level!) and every non-mapped `WriteBuffer` allocates a new staging buffer + command buffer + synchronous `waitForFences` + immediate destroy (50 textures × 10 mips = 500 GPU flushes!). In WebGPU, `WriteTexture` needlessly copies row-by-row into a `std::vector<std::byte>` when `bytesPerRow % 256 != 0`, even though `wgpuQueueWriteTexture` does not require 256-byte row alignment.
- **Impact:** Performance (severe load times and streaming hitches).
- **Recommendation:** Use a persistent staging ring buffer + batched `FlushUploads()` prior to render passes in Vulkan; call `wgpuQueueWriteTexture` directly with `layout.offset` / `srcRowBytes` in WebGPU.

### R-07 · [HIGH] Gamma / Surface-Format & `DeviceConfig` Parity Bugs (Vulkan vs. WebGPU)
- **Location:** `engine/src/rhi/vulkan/VulkanSwapchain.cpp:35-65, 92`; `engine/src/rhi/webgpu/WebGpuBackend.cpp:125, 382-399, 428-449`; `engine/src/gpu/Context.cpp:178-184`
- **Problem:** (1) Vulkan ignores `preferSrgbSurface`, `vsync`, and `enableSurfaceCopySrc` entirely (WebGPU selects `BGRA8UnormSrgb`, Vulkan selects `BGRA8Unorm`). (2) Vulkan checks neither `eSrgbNonlinear` nor `surfCaps.supportedUsageFlags` before adding `eTransferDst`; if none of the 3 preferred formats match, `surfaceFormat_` diverges from `surfFormats.front()`. (3) `Context::Initialize` never forwards `config.canvasId` (`WebGpuBackend.cpp:125` hardcodes `"#canvas"`).
- **Impact:** Visual / backend parity / potential swapchain failures on Wayland, MoltenVK, or Android.
- **Recommendation:** Honor all flags in `VulkanBackend`, use `FromVkFormat()` for fallback selection, validate `supportedUsageFlags`, and forward `canvasId` inside `DeviceConfig`.

### R-08 · [HIGH] Wrong `bufferImageHeight` for Compressed Textures & Hardcoded `z = 0` on 3D Copies (Vulkan)
- **Location:** `engine/src/rhi/vulkan/VulkanResources.cpp:340-360`; `engine/src/rhi/vulkan/VulkanCommand.cpp:515-526, 567`
- **Problem:** For compressed formats, `bufferRowLength` is properly converted to texels, but `bufferImageHeight` keeps raw block rows (`layout.rowsPerImage`) instead of `rowsPerImage * 4u`. In `CopyTextureToTexture` / `CopyTextureToBuffer`, `offset.z` is hardcoded to `0` even for `Tex3D`.
- **Impact:** Visual / validation errors (slice corruption on 3D textures and compressed 2D arrays).
- **Recommendation:** Set `bufferImageHeight = layout.rowsPerImage * 4u` when `IsCompressedFormat` is true; forward `origin.z` for `Tex3D`.

### R-09 · [HIGH] Excessive `eAllCommands` & Redundant Global `MemoryBarrier2` Barriers `[KNOWN]` (new detail)
- **Location:** `engine/src/rhi/vulkan/VulkanCommand.cpp:87-125, 227-232, 355-362, 386, 392, 597-600`
- **Problem:** Beyond `[KNOWN]` (`plan/13:376`): (1) Even `oldLayout == eUndefined` sets `srcStage = eAllCommands` and `srcAccess = eMemoryRead | eMemoryWrite` (instead of `eNone`) and allocates a `std::vector<vk::ImageMemoryBarrier2>` per call. (2) `ReplayRenderPass` / `ReplayComputePass` emit **additional** global `MemoryBarrier2` barriers, plus one after every `Dispatch` and at the end of `Submit`. (3) The pre-pass loop does not detect read/write subresource hazards.
- **Impact:** Performance (heavy pipeline bubbles + per-pass heap allocations).
- **Recommendation:** Build a proper `{srcStage, srcAccess} -> {dstStage, dstAccess}` table, use stack/scratch storage, and add subresource conflict detection.

### R-10 · [HIGH] Dangling Raw Pointer in WebGPU Callbacks & Overly Short 100 ms Init Timeout
- **Location:** `engine/src/rhi/webgpu/WebGpuBackend.cpp:159-165, 308-321, 348-355`
- **Problem:** `deviceLostCallbackInfo.userdata1` and `uncapturedErrorCallbackInfo.userdata1` receive `health_.get()` (a raw pointer instead of an owning `shared_ptr`). Late/async callbacks after destruction are UAF. Native adapter/device request loops abort after `1000 * 100 µs = 100 ms`.
- **Impact:** Stability (UAF during teardown; sporadic init failures on cold drivers, SwiftShader, or Optimus wake-up).
- **Recommendation:** Pass a heap-allocated `shared_ptr<BackendHealth>*` into callbacks (released on `DeviceLost(Destroyed)`), and raise the init timeout to `>= 5 s`.

### R-11 · [HIGH] `CommandEncoder` Exposes Raw Pointers into Growing `std::vector` + Unsynchronized `SlotPool`
- **Location:** `engine/src/rhi/CommandList.hpp:471-503`, `engine/src/rhi/SlotPool.hpp:20-115`, `engine/src/rhi/Handles.hpp:138-180`
- **Problem:** `BeginRenderPass` / `BeginComputePass` return `&emplaced` into `std::vector<EncoderCommand> commands_` — recording beyond reserve (`16`) invalidates `record_`. `rhi::Unique<H>` implies thread safety via `std::weak_ptr<IDeviceDeleter>`, yet `SlotPool` has zero synchronization.
- **Impact:** Stability (dangling-pointer UB / data races when destroying from worker threads).
- **Recommendation:** Store `size_t recordIndex_` instead of raw pointers in encoders; assert thread affinity on `SlotPool` or guard deferred destruction with a mutex-protected queue.

### R-12 · [MEDIUM] Missing `VkPipelineCache` & Pipeline/Command Imparity in Vulkan
- **Location:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:410, 421, 429-432, 521, 552`; `engine/src/rhi/vulkan/VulkanCommand.cpp:314-319`
- **Problem:** `createGraphicsPipeline` / `createComputePipeline` always pass `vk::PipelineCache{}`. `SetBlendConstant`, `SetStencilReference`, `stripIndexFormat`, `unclippedDepth`, `alphaToCoverageEnabled`, and `vertex/fragment/computeConstants` are silently ignored.
- **Impact:** Performance (slower cold starts) & RHI parity.
- **Recommendation:** Load/persist `VkPipelineCache` on disk; wire up missing dynamic states, pipeline flags, and `VkSpecializationInfo`.

### R-13 · [MEDIUM] 8 `DeviceCapabilities` Fields Stuck at Minimal Defaults in Vulkan & Wrong Alignment in WebGPU
- **Location:** `engine/src/rhi/vulkan/VulkanBackend.cpp:305-315`; `engine/src/rhi/webgpu/WebGpuBackend.cpp:271-278`
- **Problem:** Vulkan never populates `maxTextureDimension2D`, `maxComputeInvocationsPerWorkgroup`, `maxComputeWorkgroupSizeX`, `minUniformBufferOffsetAlignment`, `minStorageBufferOffsetAlignment`, `maxBindGroups`, `maxColorAttachments`, or `maxBufferSize` from `props.limits`, and unconditionally sets `supportsDesktopRayTracing = true`. WebGPU requests `256` alignment but stores the raw adapter value (e.g., `64`).
- **Impact:** Incorrect limit/alignment decisions in the renderer.
- **Recommendation:** Populate fields from actual `props.limits`; report `requiredLimits.minUniformBufferOffsetAlignment` in WebGPU.

### R-14 · [MEDIUM] Missing Validation in `VulkanPipelines` / `VulkanCommand`
- **Location:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:217-235`; `engine/src/rhi/vulkan/VulkanCommand.cpp:576-593`
- **Problem:** Unknown bindings are silently skipped; `entry.size == 0` behaves differently than in WebGPU; `ClearBuffer` lacks alignment/bounds checks; `ResolveQuerySet` performs synchronous `eWait` without bounds validation.
- **Impact:** Stability / parity.
- **Recommendation:** Match WebGPU type/bounds/alignment checks and remove synchronous `eWait`.

### R-15 · [MEDIUM] Vulkan Lacks `VK_EXT_debug_utils`, `IsDeviceLost()` & `GetUncapturedErrorCount()`
- **Location:** `engine/src/rhi/vulkan/VulkanBackend.cpp:74-95`, `VulkanCommon.hpp:173-200`
- **Problem:** Even with `enableValidation = true`, no debug messenger is installed; `IsDeviceLost()` / `GetUncapturedErrorCount()` always return `false` / `0`.
- **Impact:** CI validation tests can never detect Vulkan validation errors.
- **Recommendation:** Register a `VK_EXT_debug_utils` messenger backed by an `atomic<uint64_t>` counter and track `eErrorDeviceLost`.

### R-16 · [MEDIUM] `WebGpuBackend::ReadBufferSync` Broken on WASM & Synchronous Stall per Validation Scope
- **Location:** `engine/src/rhi/webgpu/WebGpuResources.cpp:150-156, 178-215, 408-438`; `WebGpuPipelines.cpp:215, 369, 417`
- **Problem:** A synchronous 2000× poll loop on WASM can never resolve `MapReadAsync`. When `enableValidation_ == true`, every individual resource/pipeline creation calls `wgpuDevicePoll(device, WGPU_TRUE, nullptr)` synchronously.
- **Impact:** Correctness (WASM) / severe debug slowdowns.
- **Recommendation:** Return `std::unexpected` / require async API on WASM; batch/pop validation error scopes asynchronously once per frame.

### R-17 · [MEDIUM] `WriteTimestampAtStage` Missing Barrier + `StagedBindGroupState` Hardcoded to 4 Bind Groups
- **Location:** `engine/src/rhi/vulkan/VulkanCommand.cpp:17-68, 337-340, 397-400`
- **Problem:** `resetQueryPool` executes immediately before `writeTimestamp2` without a barrier (and there is no initial reset in `CreateQuerySet` despite `hostQueryReset` being enabled). `staged` has a fixed size of `4` (bind groups `>= 4` are silently dropped), and redundant bindings are not deduplicated.
- **Impact:** Validation errors & redundant `vkCmdBindDescriptorSets` calls.
- **Recommendation:** Use `hostQueryReset`, expand `staged` to `8`, and deduplicate identical bindings.

### R-18 · [MEDIUM] `Context::Resize` Swallows Errors & `ReadbackHeadlessRGBA8` Gaps
- **Location:** `engine/src/gpu/Context.cpp:224-239, 385-440`
- **Problem:** `(void)CreateRenderBuffers()` ignores OOM/errors and lacks `WaitIdle()` before destroying old targets. `ReadbackHeadlessRGBA8` uses `std::memcpy` without `#include <cstring>`, forces alpha `255` only for BGRA (not RGBA), calls `WaitIdle()` twice, and allocates a fresh staging buffer every time.
- **Impact:** Stability / portability / screenshot cost.
- **Recommendation:** Return `Result<void>`, swap targets only after successful recreation, add `#include <cstring>`, unify alpha handling, and cache the staging buffer.

### R-19 · [MEDIUM] Integer-Overflow Check & `BufferRecord::size` Parity in WebGPU
- **Location:** `engine/src/rhi/webgpu/WebGpuResources.cpp:20, 232`; `VulkanResources.cpp:20, 277`; `WebGpuTypes.cpp:97-103`
- **Problem:** `offset + data.size() > rec->size` can overflow; Vulkan stores `alignedSize` in `size` while WebGPU stores `rawSize`; `ToWgpuBufferUsage` silently strips other flags when `MapRead` is set.
- **Impact:** Stability / backend parity.
- **Recommendation:** Use overflow-safe `offset > size || data.size() > size - offset`, mirror `rawSize` in Vulkan, and reject invalid flag combinations.

### R-20 · [LOW] Name Collision `gpu::BufferHandle` vs. `rhi::BufferHandle` & `CommandEncoder` Churn
- **Location:** `engine/src/gpu/Handle.hpp:81-91`; `engine/src/rhi/CommandList.hpp:58-65, 265-360, 468`
- **Problem:** `bgl::gpu::BufferHandle` is an *owning* `UniqueBuffer`, while `bgl::rhi::BufferHandle` is a non-owning 8-byte handle. `label_ = std::string{label}` allocates unnecessarily; `dynamicOffsets.size() > 4` is silently truncated; `RenderPassEncoder` does not deduplicate `SetBindGroup`, `SetVertexBuffer`, or `SetIndexBuffer`.
- **Impact:** Maintainability / minor CPU overhead.
- **Recommendation:** Mark legacy aliases `[[deprecated]]`, use `label_.assign(label)`, assert/log on `> 4` dynamic offsets, and add state deduplication.

---

## 2. Render Pipeline & Scene Rendering

Audited files: `engine/src/gpu/Pipeline*.{hpp,cpp}`, `PipelineHelpers.hpp`, `DrawHelpers.hpp`, `Uniforms.hpp`, `Skybox.*`, `AabbRenderer.*`, `GpuCuller.*`, `GpuRayPicker.*`, `ShaderManager.*`, `SpriteRenderer.*`, `Context.cpp`, `EngineCore.cpp`.

### P-01 · [CRITICAL] Dangling / Stale Cubemap View Handle in `Skybox` After IBL Preset Change
- **Location:** `engine/src/engine/EngineCore.cpp:105`, `engine/src/gpu/PipelineIBL.cpp:504, 614-615`, `engine/src/gpu/Skybox.cpp:226-229`
- **Problem:** `skybox_.SetEnvironmentCubemap(...)` is called only in `EngineCore::Initialize()` (and `EngineImpl.cpp:52`, but not after `LoadCustomHdrEnvironment` or direct `PipelineManager` calls). `BuildEnvironmentFromHdrFaces()` destroys `envCubemapView_` and refreshes only `sceneGlobalsBindGroup_` — leaving `Skybox::bindGroup_` holding a dead handle.
- **Impact:** Use-after-free / validation crash / black skybox after custom HDR load or preset switch.
- **Recommendation:** Track `uint64_t envCubemapGeneration_` in `PipelineManager` and refresh `SetEnvironmentCubemap(...)` in `EngineCore::Render()` before `skybox_.Render(...)` whenever it changes.

### P-02 · [CRITICAL] `defaultSampler` (`Repeat`, 16× Aniso) Used for `brdfLutTexture` and `opaqueColorTexture`
- **Location:** `engine/src/gpu/Pipeline.cpp:250-264`, `engine/src/gpu/shaders/pbr.wgsl:928, 946, 985`
- **Problem:** Both **non-tileable** textures are sampled with `defaultSampler` (`Repeat`, `maxAnisotropy = 16`). On the BRDF LUT, bilinear filtering wraps `NdotV ≈ 0`/`1` and `roughness = 1.0` across to the opposite edge. On `opaqueColorTexture` at mip 4 (~80 px wide, half-texel `0.00625`), `clamp(refrUV, 0.001, 0.999)` is insufficient → frosted glass bleeds pixels from the **opposite edge of the screen**!
- **Impact:** Visible seams at grazing angles/rough materials and edge bleeding through glass/transmission.
- **Recommendation:** Bind a dedicated `clampLinearSampler_` (`ClampToEdge`, `maxAnisotropy = 1`) in `@group(0)` and use it for `brdfLutTexture`, `opaqueColorTexture`, and `ggx_prefilter.wgsl`.

### P-03 · [CRITICAL] `AabbRenderer::FlushAABBLines` Destroys Vertex Buffer Mid-RenderPass & Overwrites Slot 15
- **Location:** `engine/src/gpu/AabbRenderer.cpp:270-296`, `engine/src/engine/EngineCore.cpp:299`, `game/src/MedievalApp.cpp:1151`
- **Problem:** On buffer growth, `FlushAABBLines` calls `aabbVertexBuffer_.Reset()` and resets `writeOffset = 0` mid-`transparentPass`. Beyond 16 flushes per frame, slot `15` (`kMaxUniformSlots - 1u`) is overwritten in place → earlier draws read the final `viewProj` matrix.
- **Impact:** UAF / validation errors on growth; corrupted projection beyond 16 flushes/frame.
- **Recommendation:** Defer destruction of old buffers in a retirement queue and allow the uniform ring to grow dynamically.

### P-04 · [CRITICAL] `RenderSelectionOutline` Lacks Alpha Mask, Wind & `IsZeroScale()` Filtering
- **Location:** `engine/src/gpu/shaders/outline.wgsl:7-44`, `engine/src/gpu/PipelineEffects.cpp:447-460, 530-550`
- **Problem:** `outline.wgsl` ignores `IsFoliage` wind displacement and `alphaMode == 1u` (`discard`) → selected trees show a **rigid, rectangular card silhouette**. `RenderSelectionOutline` also skips `IsZeroScale()` (ghost outlines on hidden sub-nodes/props), skips frustum culling on instances, and omits `instanceCustomData` packing.
- **Impact:** Visibly broken selection silhouettes & wasted GPU draws.
- **Recommendation:** Skip `IsZeroScale()`, reuse `CollectVisibleInstanceTransforms(...)`, and add shared wind (`common/wind.wgsl`) plus alpha-mask discard.

### P-05 · [HIGH] `BuildClusteredLightGrid` Uses Inconsistent Sphere Projection, Full-Screen Fallback & No Spot-Cone Culling
- **Location:** `engine/src/gpu/PipelineRender.cpp:120-149`
- **Problem:** Sphere extents are evaluated at `closestDepth = -z - radius` around center `x / (-z)` (mathematically asymmetric → can clip the closer edge!). When `-viewPos.z <= radius`, **every** tile is marked; spotlights are culled as full spheres rather than cones.
- **Impact:** Light popping at cluster boundaries & over-populated cluster bitmasks.
- **Recommendation:** Use analytic Mara/McGuire 2D tangent bounds (or clamped view-space AABB corners) and cone bounding spheres for spotlights.

### P-06 · [HIGH] All `CpuRing` Buffers Overwrite Offset 0 (Masked Only by Per-Frame Sync Stall)
- **Location:** `engine/src/gpu/Uniforms.hpp:198`, `engine/src/gpu/DrawHelpers.hpp:220`, `PipelineEffects.cpp:623`, `Skybox.cpp:259`, `SpriteRenderer.cpp:605-608`, `VulkanCommand.cpp:447`, `VulkanCommon.hpp:163`
- **Problem:** Every dynamic buffer writes directly via `WriteBuffer(..., 0)` into mapped memory. Only the hidden `waitForFences` in `VulkanCommand.cpp:447` prevents immediate corruption under `kMaxFramesInFlight = 2`.
- **Impact:** Full CPU–GPU stall every frame; hard blocker for true double-buffering.
- **Recommendation:** Partition all ring buffers into per-frame sub-ranges (`frameIndex_ % kMaxFramesInFlight`) before making `VulkanCommand.cpp` asynchronous.

### P-07 · [HIGH] Double 4× MSAA Resolve & Unnecessary `OpaqueColorCopy` Allocation/MipGen Without Transmission
- **Location:** `engine/src/engine/EngineCore.cpp:234, 269-277`, `engine/src/gpu/Context.cpp:271-273, 310-326`, `engine/src/gpu/Pipeline.hpp:518-521`
- **Problem:** `EnsureOpaqueCopyTexture` permanently allocates ~22 MiB RGBA16F + 5 mips (1080p) every frame. `HasTransparentItems()` triggers MSAA store (`64 MiB`), resolve, copy, **4 MipGen passes**, and MSAA reload (`64 MiB`) even for plain `AlphaMode::Blend` meshes without transmission. Even with no snapshot, `Context::BeginFrame()` forces `preserveMsaa = true` + resolve.
- **Impact:** Heavy memory bandwidth (especially TBDR/iGPU) & ~22 MiB wasted VRAM.
- **Recommendation:** Track `hasTransmissiveItems_` separately; run `OpaqueCopy` + `MipGen` only when `hasTransmissiveItems_ || opaqueSnapshotEnabled_`; parameterize `Context::BeginFrame(bool needsSnapshot)`.

### P-08 · [HIGH] `PipelineIBL`: `ggx_prefilter.wgsl` Samples Only Mip 0 + Double `1/π` Division in SH API
- **Location:** `engine/src/gpu/shaders/ggx_prefilter.wgsl:26-31, 68`, `engine/src/gpu/PipelineIBL.cpp:280, 484-488, 523, 542`
- **Problem:** (1) `distributionGGX_Prefilter` is dead code; sampling always hits mip `0` (from a `mipLevelCount = 1` view!) with just 64 samples → fireflies/ringing from bright HDR suns. (2) `BuildEnvironmentFromHdrFaces()` already scales `shIrradiance_` by `kInvPi`, and `EvaluateSphericalHarmonicsL2()` divides by `π` **again** (`1/π²`).
- **Impact:** Blotchy reflections on rough metals; public SH helper returns values `3.14×` too dark.
- **Recommendation:** Generate a mip pyramid for the source cubemap and use Filtered Importance Sampling (`lod = 0.5 * log2(saSample / saTexel)`, 128–256 samples on higher mips); apply the `1/π` SH scale in exactly one place.

### P-09 · [HIGH] 20 cm Distance Buckets Break Batching; `isDoubleSided` Missing from Sort Key
- **Location:** `engine/src/gpu/PipelineRender.cpp:540-557`
- **Problem:** Primary sort key `floor(distance * 5.0f)` places nearly every object in a 120 m settlement into its own `20 cm` bucket. Both `isDoubleSided` (a pipeline switch!) and `vertexBuffer` are missing from the sort key.
- **Impact:** Maximal pipeline, bind-group, and VBO/IBO state churn every frame.
- **Recommendation:** Use coarse early-Z buckets (`4–8 m`, e.g., `floor(distance * 0.125f)`), sorted strictly within each bucket by `(isDoubleSided, materialIndex, vertexBuffer)`. Alternatively, add a `DepthPrePass` and sort purely by material/pipeline.

### P-10 · [HIGH] `pbr.wgsl`: 8 Unconditional Texture Fetches Before `discard`/`Unlit` + 8 Extra Bump Taps
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:643-688`
- **Problem:** All 8 material textures are sampled via `textureSampleGrad` (which does **not** require uniform control flow!) before checking `MaterialFlags`, before `alphaCutoff` `discard`, and before the `Unlit` early return. When no normal map is bound, `EnableBumpMapping` fires up to **8 additional taps** (4× base color, 4× occlusion).
- **Impact:** Up to 16 texture samples per pixel on simple materials or discarded foliage cutouts.
- **Recommendation:** Sample `baseColorTexture` first → immediately `discard`/`Unlit`; gate every other map strictly behind its `MaterialFlags` bit; distance/LOD-gate the procedural bump fallback more aggressively.

### P-11 · [HIGH] Separate `MaterialUniforms` Buffer + `BindGroup` per `MeshPrimitive` Instead of per `Material`
- **Location:** `engine/src/gpu/PipelineScene.cpp:430-500, 594-606`, `engine/src/gpu/PipelineRender.cpp:675-678`
- **Problem:** Multi-primitive meshes sharing a single material allocate dozens of redundant 256 B UBOs and bind groups — causing the bind-state cache in `EncodeDrawRange` to miss almost every draw.
- **Impact:** Bind-group churn, slower scene loads, wasted VRAM.
- **Recommendation:** Move `gpuUniformBuffer` and `gpuBindGroup` onto `scene::Material` (optionally moving morph deltas into `@group(3)`).

### P-12 · [HIGH] `EncodeGpuMipChain` & `BuildEnvironmentFromHdrFaces` Issue Synchronous Submits per Texture/Face
- **Location:** `engine/src/gpu/PipelineEffects.cpp:97`, `engine/src/gpu/PipelineScene.cpp:523-525`, `engine/src/gpu/PipelineIBL.cpp:508-514`
- **Problem:** 30 textures trigger 30+ separate `device->Submit(batchEnc)` calls (each hitting synchronous Vulkan `waitForFences`); the 6 cubemap faces upload via separate `WriteTexture` calls.
- **Impact:** Noticeable load times and hitches when switching presets or scenes.
- **Recommendation:** Record the entire `pendingMipGens` loop into one shared `CommandEncoder` and submit once.

### P-13 · [MEDIUM] `PerDrawUniforms` Duplicates 128+ Bytes of Pass-Constant Data per Draw
- **Location:** `engine/src/gpu/Uniforms.hpp:55-66`, `engine/src/gpu/DrawHelpers.hpp:41-44`, `PipelineRender.cpp:619-622`
- **Problem:** `viewProj` (64 B), `lightViewProj` (64 B), and `drawParams.y` are repeated in every draw slot.
- **Impact:** Double CPU copy / ring bandwidth (with 256 B uniform alignment — true halving requires a storage-buffer array).
- **Recommendation:** Move pass constants to `SceneLightingUniforms`; longer term, move `DrawData[]` into a storage buffer (128 B stride).

### P-14 · [MEDIUM] Per-Frame Heap Allocation in `UpdateSceneLightingUniforms` & `castsShadow` Fallback
- **Location:** `engine/src/gpu/PipelineRender.cpp:214, 274-285`
- **Problem:** `std::vector<CollectedLight> candidates{};` is reallocated every frame; when no node is attached, point/spot lights fall back to `(0, 2, 0)` with `castsShadow = 1.0f`.
- **Impact:** Avoidable heap allocation + inconsistent fallback behavior.
- **Recommendation:** Reuse a member scratch vector; set `castsShadow` only for `Directional` lights.

### P-15 · [MEDIUM] Incomplete Shader Hot-Reload & Missing Embedded Game SPIR-V
- **Location:** `engine/src/gpu/Pipeline.cpp:604-640`, `SpriteRenderer.cpp:246`, `EngineCore.cpp:405-425`, `ShaderManager.cpp:300-312, 671`
- **Problem:** `brdf_lut.wgsl` and `ggx_prefilter.wgsl` are ignored by `ReloadShaders()` (even though success is logged); `SpriteRenderer::ReloadShader()` omits `validateScope = true`; there is no `OnShadersReloaded` hook for game shaders (`terrain/water/selection_ring.wgsl`); those 3 game shaders are absent from `kEmbeddedSpirvShaders`; `LoadAndCompile` performs full-text byte comparison.
- **Impact:** Developer experience, Vulkan parity, startup time.
- **Recommendation:** Wire in the missing shaders, enable `validateScope = true`, add `virtual void OnShadersReloaded(...)`, use hash comparison, and embed the game SPIR-V blobs.

### P-16 · [MEDIUM] `SpriteRenderer`: Missing Mipmaps, Mid-Frame `nearestFilter` Collision & Gamma-Space Blending
- **Location:** `engine/src/gpu/SpriteRenderer.cpp:270-275, 441-444, 468-476, 680-720`, `engine/src/gpu/shaders/sprite.wgsl:39`
- **Problem:** 3D billboards use `mipLevelCount = 1` (shimmering); `textureCache_[tex->id]` overwrites `nearestFilter` across all batches in the same frame; `fs_sprite` applies `pow(1/2.2)` **before** hardware alpha blending (gamma-space blend → bright/discolored fringes); 3D billboards lack frustum culling.
- **Impact:** Aliasing, fringed particles, unnecessary overdraw.
- **Recommendation:** Include `nearestFilter` in the cache key, generate mipmaps for 3D sprites, use exact `linearToSrgb`, and add frustum culling.

### P-17 · [MEDIUM] Dead `reflectionIntensity` & Contradictory Wind Contract
- **Location:** `engine/src/gpu/PipelineHelpers.hpp:94-156`, `Uniforms.hpp:64, 94`, `DrawHelpers.hpp:44`, `PipelineScene.cpp:170-260`
- **Problem:** `MaterialUniforms::reflectionIntensity` is read in `pbr.wgsl` but never populated (always `1.0f`). `drawParams.zw` is read for wind in `shadow.wgsl`, yet `PopulatePerDrawMorphAndSkin()` leaves it `0` (`pbr.wgsl` reads `sceneLighting.weatherParams.zw` instead). `PipelineScene` never calls `MemoryTracker::TrackTextureAlloc`.
- **Impact:** Maintainability, incomplete VRAM telemetry.
- **Recommendation:** Unify wind under a single source (`SceneGlobals`), wire or remove `reflectionIntensity`, and call `TrackTextureAlloc`.

### P-18 · [MEDIUM] `GpuCuller` Architecturally Incomplete (`Dispatch` Off `[KNOWN]`, No Indirect Consumer)
- **Location:** `engine/src/engine/EngineCore.cpp:228` `[KNOWN]`, `engine/src/gpu/GpuCuller.cpp:212-265`, `engine/src/gpu/shaders/gpu_cull.wgsl:44-49`
- **Problem:** `indirectArgsBuffer_`, `visibilityStorageBuffer_`, and `atomicCounterBuffer_` have **zero consumers** — yet `RebuildSpatialIndex()` (line 389) still uploads every bound via `UploadSceneBounds()` on every topology rebuild.
- **Impact:** Wasted CPU/VRAM/upload work for unused infrastructure.
- **Recommendation:** Either wire it to `DrawIndexedIndirect` or gate uploads behind the same feature flag.

### P-19 · [LOW] Game-Specific Valley Fog Hardcoded in Generic Engine PBR Shader
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:1006-1008`, `engine/src/gpu/shaders/terrain.wgsl:140`
- **Problem:** `horizonDist - 54.0` and `hazeBase = vec3(0.76, 0.81, 0.74)` are hardcoded and duplicated across `pbr.wgsl` and `terrain.wgsl`.
- **Impact:** Maintainability / blurred engine–game boundary.
- **Recommendation:** Move fog/haze parameters into `SceneLightingUniforms`.

---

## 3. Shaders & Lighting Model

Audited files: all non-RT shaders under `engine/src/gpu/shaders/*.wgsl`, `common/*.wgsl`, `engine/web/shaders/{pbr,shadow}.wgsl`, plus `TerrainPass.cpp` and `WaterPass.cpp`.

### S-01 · [CRITICAL] `tonemapAgX` Returns sRGB-Encoded Values → Double Gamma (`x^(1/5.28)`)
- **Location:** `engine/src/gpu/shaders/tonemap.wgsl:75-90, 362`
- **Problem:** The AgX contrast polynomial (Troy Sobotka / Benjamin Wrensch) outputs values already encoded in sRGB (~γ 2.2), yet returns them **without `pow(..., 2.2)`** — line 362 then applies `linearToSrgb(mapped)` a second time:
  ```wgsl
  let poly = 15.5 * v4 * v2 - 40.14 * v4 * val + 31.96 * v4 - 6.868 * v2 * val + 0.4298 * v2 + 0.1191 * val - 0.00232;
  let invMat = mat3x3<f32>(...);
  return clamp(invMat * poly, vec3<f32>(0.0), vec3<f32>(1.0));
  ```
- **Impact:** Visual — with `ToneMapOperator::AgX` (the v0.4 default in `MedievalApp`!), the entire frame is severely washed out, milky, and over-brightened.
- **Recommendation:**
  ```wgsl
  let outLin = max(invMat * poly, vec3<f32>(0.0));
  return clamp(pow(outLin, vec3<f32>(2.2)), vec3<f32>(0.0), vec3<f32>(1.0));
  ```
  (Optionally add the AgX *Punchy* look with `pow`/saturation before `pow(2.2)`.)

### S-02 · [CRITICAL] Double `fresnel23` Addition in `evalIridescence` (`KHR_materials_iridescence`)
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:313-329`, `engine/src/gpu/PipelineHelpers.hpp:129`
- **Problem:** `let C0 = vec3<f32>(R12) + fresnel23;` counts `fresnel23` both unattenuated in `C0` and again (via `T121²`) in `S0`. Also, only `iridescenceThicknessMaximum` is uploaded (`thicknessTexture` & `minimum` are missing).
- **Impact:** Dielectric thin films are nearly 2× too bright; metallic iridescence clips to `1.0`.
- **Recommendation:** Change to `let C0 = vec3<f32>(R12);` (`I = R12 + S0`) per Belcour & Barla (2017) and wire the remaining `iridescenceThickness` parameters.

### S-03 · [HIGH] Terrain Shader Decoupled from Lighting, Day/Night Cycle & Point Lights + sRGB Mip Bug
- **Location:** `engine/src/gpu/shaders/terrain.wgsl:73-78, 91-97, 126-131`, `game/src/render/TerrainPass.cpp:38, 58`, `engine/src/gpu/PipelineEffects.cpp:154-160`
- **Problem:**
  - `terrain.wgsl` uses hardcoded daylight without `SceneLightingUniforms` — at night the ground stays brightly lit, lanterns/fires cast **zero light** on terrain, and `puddleMask` adds unshadowed blue.
  - `floor(in.worldPos.xz * 2.0)` creates a **50×50 cm checkerboard** inside puddles.
  - `dpdx(lum) - dpdy(lum)` (lines 96–97) is **view-space dependent** and tilts as the camera orbits.
  - Triplanar taps `rX`/`rZ` run unconditionally even on 95% flat grass (2 wasted anisotropic fetches/px).
  - **`TerrainPass.cpp:38, 58`:** Loads textures as `RGBA8UnormSrgb`, yet builds mips via `GenerateNextMipLevel(..., false)`, averaging **raw sRGB bytes linearly** → systematically darkened distant terrain!
- **Impact:** Visible time-of-day/atmosphere break, puddle checkerboard, darkened far textures, wasted bandwidth.
- **Recommendation:** Bind `SceneLightingUniforms` to terrain (SH + sun + point lights), switch to FBM puddles, gate triplanar behind `if (w.a > 0.01 && in.worldNormal.y < 0.92)`, and generate mips in linear space or via `mipgen.wgsl`.

### S-04 · [HIGH] Transmission / Glass Suppresses 96% of Direct & IBL Specular
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:996-1000`
- **Problem:** `finalColor = mix(directLighting + ambientSpecular, transmittedColor, transMix) + emissive;` blends away **96% of all specular highlights and reflections** when `transFactor = 1` and `fresnel = 0.04`. The comment claims chromatic dispersion, yet only 1 RGB tap is performed.
- **Impact:** Glass appears dull and plastic-like.
- **Recommendation:** Replace only the *diffuse* term: `mix(diffuseDirect + ambientDiffuse, transmittedColor, transFactor) * (1.0 - fresnelGlass) + specularDirect + ambientSpecular + emissive`.

### S-05 · [HIGH] IBL Energy Conservation: Missing Multiscatter & Broken Clearcoat IBL
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:928-950`
- **Problem:** `F_ibl = fresnelSchlickRoughness(...)` combined with the split-sum LUT lacks multiscatter compensation (`Ems = 1 - (brdf.x + brdf.y)`) → rough metals are too dark. Clearcoat IBL does **not** attenuate `ambientDiffuse`, uses `geomN` instead of the clearcoat normal, and completely ignores `ao` (glowing clearcoat inside deep crevices).
- **Impact:** Unphysical metals & overly bright clearcoat in shadow crevices.
- **Recommendation:** Adopt Fdez-Aguera (2019) split-sum + multiscatter (`FssEss`, `Ems`, `Favg`); multiply clearcoat IBL by `ao` and attenuate `ambientDiffuse`.

### S-06 · [HIGH] Shadow `normalOffset` 6.5× Smaller Than 1 Shadow Texel & Hardcoded `1/2048`
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:231-244, 247`, `engine/src/gpu/shaders/terrain.wgsl:104, 112`
- **Problem:** `pbr.wgsl` applies at most `0.006 m` `normalOffset` for a `0.039 m` texel size (`focusRadius = 40 m`, `2048²`) — whereas `terrain.wgsl` uses `0.035..0.12 m` (**up to a 20× mismatch**!). Both hardcode `1.0 / 2048.0`. `[KNOWN]` `pbr.wgsl:244` snaps sharply from 12-tap to 1-tap at `lodLevel >= 2u`.
- **Impact:** Shadow acne on walls/roofs and visible contact offset between terrain and buildings.
- **Recommendation:** Share `texelWorld` via uniforms, apply `normalOffset = 1.0..2.0 * texelWorld * (1 - NdotL)` in both shaders, use `textureDimensions(shadowMap, 0)`, and blend smoothly via 4-tap PCF at `lodLevel >= 2`.

### S-07 · [HIGH] GTAO Is Not True Horizon GTAO, Darkens Direct/Emissive & Blur Has 1 px Offset
- **Location:** `engine/src/gpu/shaders/gtao.wgsl:71-110`, `gtao_blur.wgsl:30-31`, `tonemap.wgsl:188-192`
- **Problem:** (1) `gtao.wgsl` linearly sums 12 Alchemy taps instead of computing the true 2-horizon integral (`acos` + `cos`); `viewDir` is unused and `maxRange` is ignored. (2) `gtao_blur.wgsl` loads `centerAoCoord * 2` instead of `2 * centerAoCoord + 1` → 1 px diagonal offset. (3) `tonemap.wgsl:191` multiplies AO over **all** HDR lighting including sun, specular, and emissives (lanterns/fireflies!). *(Note: `[KNOWN]` the 5×5→3×3 blur reduction is already in the working tree.)*
- **Impact:** Over-darkened flat corners, dimmed light sources/fireflies, slight silhouette bleeding.
- **Recommendation:** Apply AO during lighting strictly to ambient diffuse/specular (instead of post-HDR), fix the `+ vec2(1,1)` alignment, and migrate to true Jimenez (2016) GTAO.

### S-08 · [HIGH] Major Bugs & Divergence in `engine/web/shaders/pbr.wgsl`
- **Location:** `engine/web/shaders/pbr.wgsl:170-211, 324-328, 400-427, 657, 691, 734, 792, 808, 926, 975-976`
- **Problem:** Manual `srgbToLinear` (double-linearization risk), `getTBN` uses untransformed `rawDuv1/2`, missing `detSign` on `tangent.w` (inverted bitangent under negative scale), `bumpScale` wrongly applied to normal maps, shadows lack edge fade, and BRDF LUT / SH / point lights / extensions / wind are missing.
- **Impact:** Strongly divergent visual output & concrete normal-map/gamma bugs in the web build.
- **Recommendation:** Converge onto a shared WGSL include core; fix the 4 concrete bugs immediately.

### S-09 · [HIGH] `bloom.wgsl`: Unnormalized Additive 5-Mip Sum & Missing NaN Sanitization Beyond Mip 0
- **Location:** `engine/src/gpu/shaders/bloom.wgsl:73-115`, `PostProcessPassTargets.cpp:89`
- **Problem:** `BlendState::Additive()` sums all 5 mips with weight `1.0` (up to **5× energy boost**, resolution-dependent!). Beyond mip 0 there is no `isFinite` guard → a single NaN/Inf poisons the entire image. Mip 0's Karis weighting strongly suppresses tiny 1 px fireflies; `radius` up to `2.5` creates grid halos.
- **Impact:** Over-blown / resolution-dependent bloom, NaN propagation, muted sparks.
- **Recommendation:** Normalize upsampling (Dual-Kawase or `mix(prev, up, scatter)`), clamp `isFinite` across all mips, and cap `filterRadius <= 1.25`.

### S-10 · [MEDIUM] `water.wgsl`: Unphysical Normals, Missing Day/Night/Fog & Hard Shore Alpha Floor
- **Location:** `engine/src/gpu/shaders/water.wgsl:52-57, 74, 83-85, 105-106` *(depth/refraction: `[KNOWN]` in `plan/13`)*
- **Problem:** Independent `cos`/`sin` sums instead of true partial derivatives `(-dh/dx, 1, -dh/dz)`; no time-of-day, fog, or `envRotation` coupling (water glows at night!); caustics ignore sun/shadows; `clamp(..., 0.35, 0.94)` after `discard` creates a hard shoreline seam.
- **Impact:** Restless reflections, glowing water at night, hard shoreline edge.
- **Recommendation:** Use analytic dual-layer wave derivatives, integrate `SceneLightingUniforms` + fog, and apply a soft `smoothstep(0.005, 0.08, bedDepth)` alpha fade.

### S-11 · [MEDIUM] POM Runs in Untransformed `in.uv` Space & Procedural Bump Uses Mip-0 Texel Size
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:624, 672-678`
- **Problem:** `parallaxOcclusionMapping` ignores `uvTransform` tiling/rotation (8× too deep at `8×8` tiling!); procedural bump reads `textureDimensions(baseColorTexture, 0)` even when only `occlusionTexture` is bound.
- **Impact:** Distorted POM depth on tiled/rotated materials and distant bump shimmering.
- **Recommendation:** Divide `P` by `uvScale` with inverse rotation; use matching texture dimensions and a mip-aware scale.

### S-12 · [MEDIUM] Sheen BRDF Uses `sheenRoughness` Instead of `alpha = roughness²` & `pow(0, y)`
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:415-421`
- **Problem:** `KHR_materials_sheen` defines `alpha = max(r², 1e-6)`. `pow(0.0, y)` when `NdotH == 1` is partially undefined in WGSL; base-layer energy attenuation and sheen IBL are missing.
- **Impact:** Overly broad fabric sheen and potential NaNs.
- **Recommendation:** Use `alpha = max(r*r, 1e-4)`, `sin2 = max(..., 1e-6)`, and `(1 - max3(sheenColor) * sheenE)` to attenuate the base BRDF.

### S-13 · [MEDIUM] Anisotropy Discontinuity at `anisoStrength = 0.001`
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:392-398`
- **Problem:** `let ay = clamp(r2, 0.02, 1.0);` jumps abruptly by **12.5×** when `roughness = 0.04` (`r2 = 0.0016`).
- **Impact:** Sudden highlight softening across the threshold.
- **Recommendation:** Lower the floor from `0.02` to `0.001`, matching `KHR_materials_anisotropy`.

### S-14 · [MEDIUM] Multi-Bounce AO Uses Only Red Channel `diffuseColor.r`
- **Location:** `engine/src/gpu/shaders/pbr.wgsl:802`
- **Problem:** `ao = mix(ao, ao * (diffuseColor.r * (1.0 - ao) + 1.0), 0.2);` ignores green and blue entirely.
- **Impact:** Tinted/incorrect bounce AO on foliage, grass, and blue fabrics.
- **Recommendation:** Use the RGB polynomial from Jimenez et al. (2016) (`vec3<f32> multiBounceAO(ao, albedo)`).

### S-15 · [MEDIUM] `weather.wgsl`: `normalize(v + 1e-4)` Bug, 128 Noise Hashes/px & Surface-Bound Precipitation
- **Location:** `engine/src/gpu/shaders/weather.wgsl:26, 42-86, 108-120, 162, 181-190`
- **Problem:** `normalize(fuv - center + 1e-4)` shifts the singularity; `calculateSmokePlumes` calls `fbm3D` 4×/px (**128 `sin()` hashes per fragment**!); rain/snow are evaluated only at surface hits (vanishing against the sky).
- **Impact:** Severe ALU cost with fog/smoke and missing precipitation in front of the sky.
- **Recommendation:** Use `safeNormalize`; move fog/smoke to a half-res post-pass; render rain/snow as real particles/sheets.

### S-16 · [MEDIUM] `outline_comp.wgsl` Performs Up to 81 `textureLoad`s/px
- **Location:** `engine/src/gpu/shaders/outline_comp.wgsl:37-46`
- **Problem:** Full-screen `(2r+1)²` loop (up to `9×9 = 81` loads/px at `widthPx = 4.0`).
- **Impact:** Performance overhead while a selection outline is active.
- **Recommendation:** Convert to a separable 2-pass filter or scissor/tile early-out around the selected AABB.

### S-17 · [MEDIUM] `tonemap.wgsl`: Chromatic Aberration Runs Before DoF/Tonemap & Dead `flareParams`
- **Location:** `engine/src/gpu/shaders/tonemap.wgsl:164-166, 333`, `PostProcessPass.hpp:31`
- **Problem:** Chromatic aberration operates on raw HDR before DoF/tonemap (single fireflies spawn huge red/blue fringes). `flareParams.yz` (`haloRadius`, `chromaticDispersal`) are never read.
- **Impact:** Color-fringing artifacts & dead parameters.
- **Recommendation:** Apply CA in LDR after tonemapping; wire or remove `flareParams.yz`.

### S-18 · [LOW] `selection_ring.wgsl` Lacks `fwidth` AA & `sprite.wgsl` Uses `pow(1/2.2)`
- **Location:** `engine/src/gpu/shaders/selection_ring.wgsl:34-42`, `engine/src/gpu/shaders/sprite.wgsl:40-41`
- **Problem:** Fixed `smoothstep` aliases when zoomed out; `* 1.4 * pulse` triggers bloom halos; `pow(1/2.2)` diverges from exact sRGB.
- **Impact:** Minor aliasing / slight color inaccuracy.
- **Recommendation:** Use `max(fwidth(r), 0.005)` and exact `linearToSrgb`.

### S-19 · [LOW] `skybox.wgsl`: Static Clouds & Blocky Pixel Stars
- **Location:** `engine/src/gpu/shaders/skybox.wgsl:112-137`
- **Problem:** No time offset in `cloudProj`; binary `starH > 0.9965` on `floor(rotDir * 240)` creates square stars that pop during camera rotation.
- **Impact:** Visual polish.
- **Recommendation:** Add `timeSec` to `SkyboxUniforms` and render stars using smooth point distances in 3D cell space.

### S-20 · [LOW] Uniform Doc Drift & Hardcoded Magic Bitmasks in Shaders
- **Location:** `engine/src/gpu/Uniforms.hpp:77-78, 101, 124`, `Skybox.hpp:22`, `pbr.wgsl:6, 17, 20, 146, 824, 837`, `shadow.wgsl:51`
- **Problem:** Stale field comments; flag bits (`67108864u`, `262144u`, `16777216u`) duplicated as raw literals; `SceneLightingUniforms` is not shared via `common/uniforms.wgsl`.
- **Impact:** Maintainability / regression risk during future shader edits.
- **Recommendation:** Declare named `const FLAG_* : u32` constants and move shared structs into `common/uniforms.wgsl`.

---

## 4. Post-Processing, Shadows & Ray Tracing

Audited files: `engine/src/gpu/ShadowPass.*`, `PostProcessPass*.{hpp,cpp}`, `PostProcessHelpers.hpp`, `RayTracing*.{hpp,cpp}`, `rt_*.wgsl`, `common/rt_*.wgsl`, `engine/web/shaders/shadow.wgsl`.

### PP-01 · [CRITICAL] `ShadowPass::Render`: Wind-Cache Early-Out Misses `windStrength` Guard `[KNOWN]`
- **Location:** `engine/src/gpu/ShadowPass.cpp:283-286`
- **Problem:** `const bool windAnimating{std::abs(windTimeSec - lastWindTime_) > 0.016f};` never checks whether `std::abs(windStrength) > 1e-4f`! Even in a completely calm scene, the entire `2048²` shadow map re-renders every frame above 60 Hz; `lastWindStrength_` is never cached.
- **Impact:** Permanent unnecessary full shadow pass when wind strength is `0`.
- **Recommendation:** Cache `lastWindStrength_` and test `windChanged || (abs(windStrength) > 1e-4f && abs(windTimeSec - lastWindTime_) > 0.016f)`.

### PP-02 · [CRITICAL] `PostProcessPass`: Missing / Stale Linear Depth for SSR, God Rays & RT-AO `[KNOWN]` (new detail)
- **Location:** `engine/src/gpu/PostProcessPassRender.cpp:121-124, 304-310`, `tonemap.wgsl:146, 196, 288`, `EngineCore.cpp:196`
- **Problem:** `needsLinearDepth` (`{(enableSsao_ && !externalAoView_) || enableDof_}`) omits `enableSsr_` and `enableGodRays_`. The FXAA path (lines 304–310) misses the `preparedDepthThisFrame_` check → **stale or uninitialized depth after resize**! In the path-tracing path (`depthReadView == nullptr`), `fallbackDepthView_` (`1e6`) reports "sky" for every pixel → God Rays shine through walls.
- **Impact:** Broken SSR, God Rays piercing walls, depth ghosting with FXAA.
- **Recommendation:** Extend `needsLinearDepth` with `(enableSsr_ && !suppressSsr_) || enableGodRays_`, check `preparedDepthThisFrame_` on the FXAA path, and disable God Rays when no depth buffer is bound.

### PP-03 · [CRITICAL] `RayTracingPass` + `rt_shadows.wgsl` + `pbr.wgsl`: Mismatched Point-Light Indexing
- **Location:** `engine/src/gpu/RayTracingPass.cpp:74-103`, `rt_shadows.wgsl:67-99`, `pbr.wgsl:899-905`
- **Problem:** `PopulateUniformTemplate` packs the **first 4 lights in tree order** (including directional!) into `lightsPos[0..3]` — yet `pbr.wgsl` indexes `rtPunctualShadows.g/.b/.a` with `li = 0..2` from the **frustum-culled, distance-sorted `lights[32]` array**!
- **Impact:** Wrong/flickering point-light shadows in RT mode; wastes a punctual shadow channel on the directional light.
- **Recommendation:** Share the exact same frustum-culled, distance-sorted light list between `PipelineRender.cpp` and `RayTracingPass.cpp`, excluding directional lights from the 3 punctual slots.

### PP-04 · [CRITICAL] `rt_composite.wgsl`: Additive RT Reflections Without IBL Replacement or Bilateral Upsampling
- **Location:** `engine/src/gpu/RayTracingPassPipelines.cpp:307-319`, `rt_composite.wgsl:26-35`
- **Problem:** `BlendFactor::One, One` adds unfiltered half-res RT reflections on top of existing GGX IBL specular → **double specular energy** and silhouette bleeding.
- **Impact:** Over-brightened, jagged reflections.
- **Recommendation:** Attenuate IBL specular in `pbr.wgsl` by `rtWeight` when `UseRtReflections` is active, and add 2×2 bilateral depth/normal upsampling.

### PP-05 · [CRITICAL] `rt_denoise.wgsl` + `rt_denoise_hdr.wgsl`: Non-Linear NDC Depth & Missing Disocclusion Check
- **Location:** `engine/src/gpu/shaders/rt_denoise.wgsl:55-76, 101, 119, 164-166`, `rt_denoise_hdr.wgsl:55-78, 131`
- **Problem:** (1) `exp(-abs(centerDepth - sDepth) * 450.0)` uses **non-linear NDC depth** (noisy near the camera, smears across 10 m edges far away!). (2) `cs_temporal_8/16` lack depth/normal disocclusion and motion vectors. (3) `cs_temporal_16` reprojects the surface point instead of the virtual reflection hit point. (4) `cs_atrous_8` iterates only `dx, dy ∈ {-1..1}` → kernel tap `2` (`1/6`) is dead (3×3 instead of 5×5 À-Trous).
- **Impact:** Near-field noise, far-field smearing halos, motion ghosting.
- **Recommendation:** Switch to linear view-Z with relative depth weights, add previous-depth/normal disocclusion, reproject virtual hit distance for reflections, and use true 5×5 À-Trous (optionally variance-guided SVGF).

### PP-06 · [CRITICAL] `RayTracingPass::ExecutePathTrace`: Infinite Replay of Sample #4096
- **Location:** `engine/src/gpu/RayTracingPass.cpp:509-511`, `common/rt_pathtrace_core.wgsl:78, 237-241`
- **Problem:** `if (pathSampleIndex_ < 4096u) { ++pathSampleIndex_; }` freezes `sampleIdx` at `4096` — every subsequent frame draws the **exact same RNG seed and sample** and keeps accumulating it forever.
- **Impact:** Sample bias, FP32 precision degradation, 100% wasted GPU load on static frames.
- **Recommendation:** Skip `Pass_RT_PathTrace` once `pathSampleIndex_ >= kMaxPathSamples` and execute only `Pass_RT_PathTracePresent`.

### PP-07 · [CRITICAL] `rt_pathtrace_core.wgsl` + `rt_traversal.wgsl`: Wrong Glass Refraction & BSDF Energy Violation
- **Location:** `common/rt_traversal.wgsl:235-238`, `common/rt_pathtrace_core.wgsl:181-190, 215-218`
- **Problem:** No `frontFace` flag → exiting glass refracts with `1/ior` instead of `ior`; dielectric reflection is wrongly tinted by `baseCol`; the diffuse lobe omits `(1.0 - F_est)`.
- **Impact:** Inverted glass refraction, tinted dielectric reflections, over-brightened grazing edges in the path tracer.
- **Recommendation:** Add `bool frontFace` to `RtHit`, use `eta = select(ior, 1.0/ior, hit.frontFace)`, keep dielectric reflection achromatic, and multiply diffuse by `(1 - F_est)`.

### PP-08 · [HIGH] `RayTracingScene`: Bind-Group Churn (128-Slot Array), In-Place Overwrite & Missing TLAS Refit
- **Location:** `engine/src/gpu/RayTracingScene.cpp:23-45, 352-361, 387-452`, `RayTracingSceneBvh.cpp:336-420`
- **Problem:** Every `transformVersion_` increment rebuilds the entire TLAS in `O(N log N)`, overwrites buffers at offset 0 (race under frames-in-flight!), and destroys/recreates both `sceneBindGroup_` **and** the 128-slot bindless `BindGroup`. Skinned meshes stay in bind pose; textures >127 silently map to white.
- **Impact:** CPU spikes, driver bind-group churn, frozen animations in RT.
- **Recommendation:** Reuse member scratch vectors and per-frame ring buffers, rebuild bindless groups only when texture generation changes, and add fast TLAS refitting.

### PP-09 · [HIGH] `RayTracingSceneBvh.cpp`: SAH Never Checks Leaf Termination & Duplicates CPU Geometry
- **Location:** `engine/src/gpu/RayTracingSceneBvh.cpp:104-146`, `RayTracingScene.hpp:220-226`
- **Problem:** `PartitionSahOrMedian` never tests `split.cost < count` → deep, bloated BVHs on overlapping foliage/grass. `vertices_`, `indices_`, and `blasNodes_` remain resident in RAM after GPU upload.
- **Impact:** Slower traversal & doubled geometry memory.
- **Recommendation:** Emit a leaf when `split.cost >= count`; add an optional `retainCpuData` flag (default `false` in release builds).

### PP-10 · [HIGH] `RayTracingPassTargets.cpp`: `pathAccumBuffer_` Always Allocated & Half-Black Clamp
- **Location:** `engine/src/gpu/RayTracingPassTargets.cpp:128-149`
- **Problem:** The `15–33+ MiB` `pathAccumBuffer_` is allocated even when `pathTracing == false`; exceeding `maxStorageBufferBindingSize` leaves bottom scanlines black; `MemoryTracker` logs full sizes even when `CreateTex2D` fails.
- **Impact:** Wasted VRAM in hybrid mode and inaccurate telemetry.
- **Recommendation:** Allocate lazily (or use an `RGBA32Float` `Texture2D` instead of an SSBO) and fix VRAM accounting.

### PP-11 · [HIGH] `ShadowPass.cpp`: 3D Sphere Culling Instead of Light Frustum & Missing Cascades (CSM)
- **Location:** `engine/src/gpu/ShadowPass.cpp:236-249, 298-311, 352-354`
- **Problem:** `glm::distance(focusCenter_, wb.Center()) > focusRadius_ + rad + 10.0f` discards tall trees/towers positioned between the sun and camera even though their shadows land on screen! Fixed depth range `-70..+80` ignores `sceneBounds`; `lightEye` inside the quadtree query differs from `ComputeFocusedLightMatrix`. Only a single `2048²` map is used.
- **Impact:** Clipped long shadows at low sun angles; sharpness vs. range trade-off.
- **Recommendation:** Use light-space XY culling with an open Z corridor toward the sun; longer term, implement 2–3-cascade CSM.

### PP-12 · [HIGH] `ShadowPass.cpp`: Single `CullMode::None` Pipeline With FS, Unsorted & Empty Clear on Ring Failure
- **Location:** `engine/src/gpu/ShadowPass.cpp:382-446, 471-497`
- **Problem:** All draws run a fragment shader with `CullMode::None` (2× overdraw on closed meshes); `drawItemsScratch_` is unsorted (defeating the bind-state cache); `depthBias = 2` on `Depth32Float` is effectively negligible (`~2.4e-7`); if `perDrawRing_.Upload()` fails, `LoadOp::Clear` still wipes the previously valid shadow map!
- **Impact:** Performance overhead and risk of wiping shadows on ring exhaustion.
- **Recommendation:** Split into `shadowOpaquePipeline_` (no FS, back/front cull) and `shadowAlphaPipeline_`, sort by `(pipe, mat, vb, skin)`, and return early before `BeginRenderPass` on upload failure.

### PP-13 · [HIGH] `tonemap.wgsl`: SSR Lacks Roughness Mask (Reflects Grass/Brick) & Not True Hi-Z
- **Location:** `engine/src/gpu/shaders/tonemap.wgsl:196-274`
- **Problem:** Despite the "Hi-Z" comment, it performs only 14 linear steps + 3 binary refinements without a roughness/metallic buffer → grass, dirt, plaster, and thatch roofs pick up additive reflections at grazing angles.
- **Impact:** Plastic-like sheen & up to ~22 extra taps/px.
- **Recommendation:** Gate by roughness/normal G-buffer (`roughness < 0.4`) or default `enableSsr_ = false` for outdoor RTS scenes.

### PP-14 · [HIGH] `rt_ao.wgsl` + `rt_traversal.wgsl`: No Child-AABB Culling & No Alpha Testing
- **Location:** `rt_ao.wgsl:52`, `common/rt_traversal.wgsl:112, 307, 384-398`
- **Problem:** `rt_ao.wgsl` invokes full `rtTraceClosest` just for `hit.t`; `rtTraceAnyHit` pushes both child nodes unchecked; missing alpha testing produces rectangular foliage shadows; the `4096`-step limit aborts silently (light leaks).
- **Impact:** Slow RT shadows/AO and blocky foliage shadows.
- **Recommendation:** Add child-AABB intersection tests + near/far ordering before push, a slim `rtTraceDistance()`, and optional bindless alpha testing.

### PP-15 · [HIGH] `rt_gbuffer.wgsl` + `RayTracingPass.cpp`: Missing Wind & LODs, Unconditional Texture Samples
- **Location:** `rt_gbuffer.wgsl:80-104, 126-128`, `RayTracingPass.cpp:200-270`
- **Problem:** No wind displacement (`windStrength = 0.0f` passed), hardcoded `GetLodSlice(0)`, missing `IsZeroScale()` filter, unsorted draws, and 3 unconditional `textureSampleGrad` calls.
- **Impact:** Ghost halos on swaying foliage in RT mode, LOD mismatch, wasted bandwidth.
- **Recommendation:** Share `common/wind.wgsl`, gate textures by flags, sync LOD selection, and sort draws.

### PP-16 · [HIGH] `tonemap.wgsl` + `fxaa.wgsl`: Film Grain & Dither Run *Before* FXAA
- **Location:** `engine/src/gpu/shaders/tonemap.wgsl:356-367`, `fxaa.wgsl:57-60`
- **Problem:** Grain/dither in `ldrSceneTex_` exceeds FXAA's `edgeThresholdMin = 0.0312` → FXAA hunts for edges on flat surfaces and smears the noise.
- **Impact:** Higher FXAA cost & softer/muddier output.
- **Recommendation:** Move film grain & dither into `fxaa.wgsl` (keep them in `tonemap.wgsl` only when `enableFxaa_ == false`).

### PP-17 · [HIGH] `auto_exposure.wgsl` Samples Only 64 Single Pixels Across the Entire Screen
- **Location:** `auto_exposure.wgsl:14-24`, `PostProcessPassRender.cpp:283`
- **Problem:** One `(1, 1, 1)` workgroup (8×8 threads) performing 1 point `textureLoad` each on mip 0 → only **0.003%** of pixels at 1080p!
- **Impact:** Exposure pumping/flickering whenever a sample lands on the sun or a lantern.
- **Recommendation:** Sample a deep bloom mip or implement a proper 64-bin luminance histogram (5–95% percentile clamp).

### PP-18 · [MEDIUM/LOW] Miscellaneous Post-Process & RT Findings
- **`PostProcessPass::MoveFrom` (`PostProcessPass.cpp:176-184`):** Forgets to move `bloomSoftKnee_` & `bloomScatter_`.
- **Untracked VRAM & `RGBA8` Instead of `R8` (`PostProcessPassTargets.cpp:144-174`):** `linearDepthTex_`, `gtao*`, `ldrSceneTex_`, and `bloomTex_` are absent from `MemoryTracker`; `gtao*` allocates `RGBA8` instead of `R8Unorm` (**4× wasted bandwidth**).
- **`depth_linearize.wgsl:30-35`:** MSAA resolve reads only sample `0`; `rawDepth >= 0.99995` prematurely classifies geometry beyond **~400 m** as sky!
- **`tonemap.wgsl:178`:** Calls `loadLinearDepth(tapUv)` twice per DoF tap (24 instead of 12 loads).
- **`RayTracingPass::PollGpuTimestamps` (`RayTracingPass.cpp:542-565`):** Reads `timestampHasPrePass_`/`PostPass_` frames later inside the callback instead of capturing by value.
- **`rt_denoise.wgsl:164`:** Unguarded `normalize(...)` in `cs_upsample_8`.
- **`rt_reflections_core.wgsl:82-86, 133-152`:** `u2 * 0.85` bias and no shadow rays for punctual lights at secondary hits.
- **`rt_*_bindless.wgsl:10`:** Ignores `texIndices.y/z` (metallic-roughness/normal), always samples mip `0.0`.
- **`prevViewProj_` (`RayTracingPass.cpp:42-48, 460`):** Stays stale on early return → persistent smear.
- **`engine/web/shaders/shadow.wgsl`:** Legacy 3-group layout missing wind, morphs, and instancing.

---

## 5. Core Engine

Audited files: `engine/src/core/**`, `engine/src/engine/**`, `engine/src/scene/**`, `engine/src/audio/SoundEngine.*`.

### C-01 · [CRITICAL] Inverted Pitch Sign Between `Orbit`, `Fly` & `SetPositionAndTarget`
- **Location:** `engine/src/core/Camera.cpp:177, 194, 207, 211`
- **Problem:** `Orbit` uses `forward.y = -sin(pitch_)`, whereas `Fly` uses `forward.y = +sin(pitch_)`. `SetPositionAndTarget` (line 177) computes `pitch_` using the `Fly` convention.
- **Impact:** `ToggleMode()` abruptly flips the view across the horizon; `SetPositionAndTarget({0,10,10},{0,0,0})` in Orbit mode teleports the camera to `y = -10` (underground).
- **Recommendation:** Unify the pitch sign convention across all modes (or negate `pitch_ = -pitch_` inside `SetMode`).

### C-02 · [CRITICAL] `OcclusionBuffer::RasterizeOccluder` Treats Foliage/Instances/Glass as Solid Walls
- **Location:** `engine/src/scene/Quadtree.cpp:248-281, 359-360`
- **Problem:**
  ```cpp
  if (ndcArea > 0.035f) {
      occlusionBuf->RasterizeOccluder(itemNdcMin, itemNdcMax, itemMaxZ);
  }
  ```
  Every item is rasterized as a solid wall without checking `AlphaMode::Opaque`, `instanceTransforms.empty()`, `IsZeroScale()`, or actual solidity!
- **Impact:** A single instanced forest node spans a massive AABB across the valley and **culls the entire village behind it**. Tree canopies, fences, and glass occlude buildings/NPCs.
- **Recommendation:** Rasterize only explicitly flagged (`bool isOccluder`), static, non-instanced, opaque large occluders (long term: GPU Hi-Z).

### C-03 · [HIGH] `Skin::ComputeJointMatrices`: `glm::inverse` Without Singularity Check (NaN Poisoning)
- **Location:** `engine/src/scene/Scene.cpp:487`
- **Problem:** `const glm::mat4 invWorld{glm::inverse(meshNodeWorldTransform)};` has no determinant guard.
- **Impact:** `scale = 0` emits `NaN`/`Inf` joints → exploded vertices & NaN propagation into bloom/auto-exposure.
- **Recommendation:** Test `std::abs(det) < 1e-8f` and skip upload / fall back to identity.

### C-04 · [HIGH] `Skin::ResolveNodeGpuBinding`: Raw `const SceneNode*` Cache Key (ABA / VRAM Leak)
- **Location:** `engine/src/scene/Scene.cpp:421-464`, `engine/src/scene/Animation.hpp:118-120`
- **Problem:** `mutable std::unordered_map<const SceneNode*, NodeGpuBinding>` without lifetime tracking or mutex inside a `const` method.
- **Impact:** ABA collisions (a new node inherits an old GPU binding), VRAM leaks on deleted nodes, and data races under parallel access.
- **Recommendation:** Key by `std::weak_ptr<const SceneNode>` or a stable node ID; move buffer creation into an explicit prepare phase.

### C-05 · [HIGH] `Camera::Update`: Forward-Z With `dynamicNear_` Down to `0.0005` → Severe Depth Precision Loss
- **Location:** `engine/src/core/Camera.cpp:217-220`
- **Problem:** At close zoom, `dynamicNear_` drops to `0.0005` while `dynamicFar_` remains `1000.0` (`far/near = 2,000,000 : 1` in forward-Z!). In `Fly` mode, `dynamicNear_` nonsensically scales with dummy `distance_`.
- **Impact:** Close-range Z-fighting and poor far-field precision (worsening GTAO, fog, and `OcclusionBuffer` artifacts).
- **Recommendation:** Migrate to **reverse-Z** (`Depth32Float`), clamp `dynamicNear_` conservatively (`>= 0.05f` for RTS), and keep it fixed in `Fly` mode.

### C-06 · [HIGH] `ThreadPool::ParallelFor`: Re-Entrancy Deadlock, Broken Depth Propagation & Heap Churn
- **Location:** `engine/src/core/ThreadPool.hpp:97, 152, 206-225`
- **Problem:** `TryExecuteOneTask()` runs arbitrary foreign tasks while waiting (lock inversion!); `t_parallelDepth` is not propagated to workers (bypassing the `>= 2` recursion limit); every call allocates `make_shared<ParallelState>`, `vector<function>`, and copies `func` `N` times.
- **Impact:** Deadlock risk when nested & measurable dispatch overhead.
- **Recommendation:** Switch to a counter-based job system without executing foreign side-effect tasks; pass `depth` explicitly; stack-allocate `ParallelState` and pass `func` by pointer.

### C-07 · [HIGH] `NetworkFetcher::FetchAsync` Blocks Central `ThreadPool` Workers for Up to 120 s
- **Location:** `engine/src/core/NetworkFetcher.cpp:473, 536-546`
- **Problem:** HTTP downloads (`CURLOPT_TIMEOUT = 120L`) run on `ThreadPool::Instance()` — the same pool serving mesh/texture `ParallelFor` jobs!
- **Impact:** Pool starvation / deadlock when a few URLs stall.
- **Recommendation:** Use a dedicated I/O thread or a `libcurl` multi-handle event thread.

### C-08 · [HIGH] `DecimateTrianglesByArea` Deletes Smallest Triangles as LOD Fallback (Holes in Meshes)
- **Location:** `engine/src/scene/SceneMeshOps.cpp:105-142, 322-323`
- **Problem:** When vertex clustering misses its target, the fallback simply deletes the smallest triangles without re-triangulating.
- **Impact:** Visible holes/tears in LOD1–LOD3 (main and shadow passes).
- **Recommendation:** Integrate `meshoptimizer` (`meshopt_simplify` with `LockBorder`).

### C-09 · [HIGH] `EngineImpl::PollEvents`: Synchronous Drag & Drop & Missing HiDPI / `SIZE_CHANGED` Handling
- **Location:** `engine/src/engine/EngineImpl.cpp:147-154, 166-172`
- **Problem:** `LoadSceneFromUri()` runs synchronously inside the event loop (including up to a 120 s fetch!); only `SDL_WINDOWEVENT_RESIZED` with logical coordinates is handled instead of `SIZE_CHANGED` + `SDL_GetWindowDrawableSize()`.
- **Impact:** OS freeze on drag & drop; wrong swapchain resolution on HiDPI/Wayland.
- **Recommendation:** Queue drops asynchronously and switch to `SDL_WINDOWEVENT_SIZE_CHANGED` + drawable pixel size.

### C-10 · [MEDIUM] `SceneTraversal.hpp` Allocates `vector` + `unordered_set` on the Heap Every Call
- **Location:** `engine/src/scene/SceneTraversal.hpp:34-36, 75-77, 121-123, 168-170`
- **Problem:** *(Correction to `plan/13`: `Scene.cpp:UpdateTransformsImpl` is already fixed; the real `unordered_set` allocations live here!)* At least 7 hot paths (`PipelineRender`, `ShadowPass`, `AabbRenderer`, `RayTracingPass`, `RayTracingSceneBvh`, `GpuCuller`, `PipelineEffects`) call these helpers every frame.
- **Impact:** Dozens of heap allocations & hash-table churn per frame.
- **Recommendation:** Add a generation counter `uint32_t visitGen` on `SceneNode` + `thread_local` stack; iterate directly over flat `scene.allNodes` on hot paths.

### C-11 · [MEDIUM] Triple CPU RAM Copies During Texture Loading & Missing In-Flight Deduplication
- **Location:** `TextureDecoder.cpp:505`, `FastGltfParser.cpp:389, 419`, `AssetManager.cpp:57-60, 73`
- **Problem:** `DecodeKTX2` duplicates mip 0 into `rgbaData`; `AssetManager` retains a full copy (cliff eviction via `clear()` at 512 entries); `scene.cpuImages` retains a third copy; no in-flight deduplication exists.
- **Impact:** 2–3× peak RAM during loading and redundant decoding.
- **Recommendation:** Share `shared_ptr<const DecodedImage>` (zero-copy), use an LRU cache + in-flight `std::future` map, and optionally release CPU copies after GPU upload.

### C-12 · [MEDIUM] `Engine::LoadSpriteTexture` Transcodes KTX2 Twice
- **Location:** `engine/src/engine/Engine.cpp:135-144`
- **Problem:** Transcodes first to BC7/ASTC/ETC2, discards the result, and transcodes again to `RGBA32`.
- **Impact:** Double load time & RAM peak for KTX2 sprites.
- **Recommendation:** Check `IsKtx2Data` upfront and transcode directly to `Rgba32`.

### C-13 · [MEDIUM] `AssetManager::GetScratchArena()` Exposes an Unsynchronized Arena
- **Location:** `engine/src/scene/AssetManager.hpp:72`, `AssetManager.cpp:96`
- **Problem:** Returns an unguarded `monotonic_buffer_resource&` despite the class using a `shared_mutex`; `Clear()` calls `release()`.
- **Impact:** Data race / UAF during parallel loading.
- **Recommendation:** Replace the shared member with a `thread_local` arena.

### C-14 · [MEDIUM] `Scene::Update()` Lacks Dirty Flags, `IsZeroScale()` Isn't Inherited, O(N) `Entity::Set*`
- **Location:** `Scene.cpp:150, 180, 211-218, 302, 324`, `Entity.cpp:38-40, 85, 110, 129`, `EntityOps.cpp:13-22`
- **Problem:** Every `Entity::SetPosition/Rotation/Scale` immediately triggers a full `scene.Update()` (recomputing every `cachedWorldInstanceAABBs`!); `parentZeroScale` is not inherited by children; `DetachFromTree` scans all nodes; `tmpWeights` is allocated every frame.
- **Impact:** CPU overhead with many dynamic entities/animations.
- **Recommendation:** Add `transformDirty` + parent pointers, propagate `parentZeroScale`, and batch updates once per frame.

### C-15 · [MEDIUM] `Quadtree`: Full `RecomputeLooseBounds()` & `shared_ptr` Refcount Churn per Frame
- **Location:** `Quadtree.hpp:33`, `Quadtree.cpp:25-44, 128, 359, 435, 488`
- **Problem:** `Refit(true)` recomputes the entire tree; `ComputeItemWorldAABB` ignores `cachedWorldInstanceAABBs`; `QuadtreeItem::node` as `shared_ptr` causes atomic refcount churn on every visible primitive; static zero-scale nodes are permanently dropped on `Insert`; `relocated` allocates freshly.
- **Impact:** Cache-line bouncing & avoidable culling CPU cost.
- **Recommendation:** Store non-owning `SceneNode*`/index, track `dirtyBounds`, reuse `cachedWorldInstanceAABBs`, and use a member scratch vector.

### C-16 · [MEDIUM] `RayPicker::Pick` Ignores Instancing, Zero-Scale & Skinning
- **Location:** `engine/src/scene/RayPicker.cpp:52, 63, 66-123`
- **Problem:** Inconsistent broad- vs. narrow-phase matrices, no instancing/zero-scale/skinning support, heap `unordered_set`, and transforms every triangle to world space instead of transforming the ray to local space.
- **Impact:** Missed/wrong picks & extra CPU cost.
- **Recommendation:** Transform the ray into local space, traverse `instanceTransforms` + `cachedWorldInstanceAABBs`, and skip `IsZeroScale()`.

### C-17 · [MEDIUM] `InputState`/`InputBackendSdl`: Dropped Sub-Frame Clicks & Clobbered `FOCUS_LOST` Reset
- **Location:** `InputState.hpp:29-33, 46-53`, `InputBackendSdl.cpp:92-93`, `EngineImpl.cpp:188`
- **Problem:** Press+release in the same frame cancels both edge events; `SyncKeyboardState()` overwrites the reset immediately after `FOCUS_LOST`.
- **Impact:** Dropped quick clicks and stuck keys after Alt-Tab.
- **Recommendation:** Track independent `pressedThisFrame_` / `releasedThisFrame_` latches and skip `SyncKeyboardState()` when unfocused.

### C-18 · [MEDIUM] `TextureDecoderHdr`: Ignores `+Y`/`-X` Orientation & Rejects Compressed EXRs
- **Location:** `engine/src/scene/TextureDecoderHdr.cpp:111-134, 363`
- **Problem:** Non-standard `.hdr` orientations load mirrored; only uncompressed EXRs (`compression == 0`) load — nearly all real HDRIs (PolyHaven/Blender) use ZIP/ZIPS/PIZ.
- **Impact:** Mirrored or unloadable environment maps.
- **Recommendation:** Respect `flipX`/`flipY` and add `tinyexr` for ZIP/PIZ decompression.

### C-19 · [LOW] `SoundEngine::PlaySound3D`: Synchronous Disk I/O & No Cleanup Below 16 Sounds
- **Location:** `engine/src/audio/SoundEngine.cpp:71-88, 100`
- **Problem:** `is_regular_file` + `ma_sound_init_from_file` run synchronously on the main thread; cleanup triggers only at 16+ active sounds; unnecessary `std::string` copy despite `TransparentStringHash`.
- **Impact:** Brief frame hitches when triggering sounds.
- **Recommendation:** Use `MA_SOUND_FLAG_ASYNC` / preload cache (`ma_sound_init_copy`) plus `SoundEngine::Update()`.

### C-20 · [LOW] `App.cpp`: Missing Fixed Timestep, Divergent `dt` Clamp & Ignored CLI Args
- **Location:** `engine/src/engine/App.cpp:13-15, 25, 46`, `EngineCore.cpp:146`
- **Problem:** No accumulator / `OnFixedUpdate`; `rawDt = 0` vs. internal `0.0005f` clamp; `argc`/`argv` ignored.
- **Impact:** Non-deterministic simulation under variable framerates.
- **Recommendation:** Add an optional fixed-timestep accumulator and `--log-level` / `--backend` CLI flags.

### C-21 · [LOW] `EngineCore`: `selectedNode_` Not Cleared in `Shutdown()` & Hardcoded Settlement Bounds
- **Location:** `EngineCore.cpp:348-375, 383`, `EngineCoreScene.cpp:121-137, 194`
- **Problem:** `selectedNode_` keeps the scene alive past `Shutdown()`; `[-140,-30,-140]..[140,50,140]` is hardcoded inside the engine; `PickNodeAt()` synchronously calls `std::filesystem::exists("assets/audio/click.wav")` on every click; `g_registeredGuiAnchor` is thread-local global state.
- **Impact:** Maintainability & unnecessary syscall during picking.
- **Recommendation:** Call `ClearSelection()` in `Shutdown()`, parameterize `RebuildSpatialIndex(bounds)`, and cache the `exists()` check at init.

### C-22 · [LOW] `FastGltf*`, `TextureDecoder`, `MorphTargets`, `Gamepad` & `Camera` Edge Cases
- **Location:** `FastGltfParser.cpp:227-231, 257`, `FastGltfLoader.cpp:179`, `TextureDecoder.cpp:488`, `SceneMeshOps.cpp:354-370`, `Gamepad.cpp:121, 148`, `Camera.cpp:122, 148, 179, 199`
- **Problem:** Invalid index accessors fall back to triangle soup; tangents are validated only at vertex 0; redundant GLB buffer copy; KTX2 aborts `2×2`/`1×1` tail mips; morph tangents aren't renormalized; `Gamepad::Update` allocates a `std::string` every frame for non-DualSense pads; `Camera` helpers hardcode `16/9` instead of `lastAspect_`.
- **Recommendation:** Fix all 6 minor issues opportunistically alongside related changes.

---

## 6. Recommended Improvements & Features

Beyond pure bug fixes, these **high-leverage engine and game features** build directly on the existing architecture:

### A. Graphics & Atmosphere (Highest Visible Quality Gain)
| Priority | Feature | Value for Engine & Game | Effort | Files / Approach |
|---|---|---|---|---|
| **P1** | **Unified Lighting, Wind & Fog Shader Core (`common/{lighting,wind,uniforms}.wgsl`)** | Terrain, water, outlines, G-buffer, PBR, and shadows react consistently to day/night cycles, lantern point lights, weather, and wind; also ends drift with `engine/web/shaders/`. | **M** | `common/lighting.wgsl`, `common/wind.wgsl`, `terrain.wgsl`, `water.wgsl`, `pbr.wgsl`, `shadow.wgsl`, `outline.wgsl` |
| **P1** | **AgX "Punchy" Look + Normalized Dual-Kawase Bloom + Histogram Auto-Exposure** | Warm, cinematic medieval tones without milky gamma, resolution-independent glow on lanterns/ovens/fireflies, flicker-free day↔night adaptation. | **S–M** | `tonemap.wgsl`, `bloom.wgsl`, `auto_exposure.wgsl`, `PostProcessPassRender.cpp` |
| **P2** | **2–3-Cascade Shadow Maps (CSM) w/ Texel Snapping + Contact Shadows** | Crisp shadows at `4.2 m` close zoom (village square, villagers) *and* stable valley/mountain shadows to the horizon; 6–8 screen-space taps anchor fences, barrels, feet, and grass. | **M–L** | `ShadowPass.*`, `shadow.wgsl`, `pbr.wgsl`, `terrain.wgsl` |
| **P2** | **TAA (Temporal Anti-Aliasing) + Motion Vectors (optional FSR2 / temporal upsampling)** | Eliminates fine edge and foliage shimmer far better than FXAA while supplying motion vectors needed for artifact-free RT denoising (SVGF). | **L** | `PostProcessPass*`, camera jitter, velocity target in `pbr.wgsl` & `rt_gbuffer.wgsl` |
| **P2** | **True 2-Horizon GTAO (Ambient-Only) + `R8Unorm`** | Deeper building/roof creases without dimming sun, emissive windows, or fireflies; 4× lower AO bandwidth. | **M** | `gtao.wgsl`, `gtao_blur.wgsl`, `pbr.wgsl`, `PostProcessPassTargets.cpp` |
| **P3** | **Upgraded Sky & Clouds (animated FBM clouds, smooth stars, cloud shadows)** | Living sky in day/night timelapses and softly drifting cloud shadows across meadows and wheat fields (strong *Settlers/Foundation* atmosphere). | **S–M** | `skybox.wgsl`, `terrain.wgsl`, `pbr.wgsl` (`cloudShadowMask` via 2D noise in `lighting.wgsl`) |
| **P3** | **Half-Res Volumetric Valley Fog + True Rain/Snow Particles** | Soft morning mist drifting over the millpond/river instead of expensive 128-hash `fbm3D` per opaque pixel; precipitation visible against the sky. | **M** | `weather.wgsl`, `PostProcessPass*`, `SpriteRenderer` |
| **P3** | **Water Upgrades: Shoreline Wetness Band, Pier/Boulder Foam, Rain Ripples & Depth Refraction** | Pairs with `OpaqueSnapshot`: darker wet rocks/banks in `terrain.wgsl` and soft foam around stones, jetties, and the waterwheel. | **S–M** | `water.wgsl`, `terrain.wgsl`, `WaterPass.cpp` |
| **P4** | **Global Meadow Wind Field & Villager Push Deformation** | 2D wind-gust noise rolling across wheat fields, trees, and wildflowers, plus subtle parting under walking villagers. | **S–M** | `common/wind.wgsl`, `FloraSystem.cpp` |

### B. Performance & Engine Architecture
| Priority | Feature | Benefit | Effort | Files / Approach |
|---|---|---|---|---|
| **P1** | **Per-Frame Resource Rings + Vulkan `DeletionQueue` + Staging Ring + `VkPipelineCache`** | Unlocks true `kMaxFramesInFlight = 2`, removes load hitches (500→1 submit), and accelerates Vulkan cold starts. | **M–L** | `Vulkan*.cpp`, `Uniforms.hpp`, `DrawHelpers.hpp`, `AabbRenderer.cpp`, `SpriteRenderer.cpp` |
| **P1** | **GPU Pass Timestamp Profiler in `[F3]` Overlay** | Reuses existing query infrastructure for `Shadow`, `Opaque`, `Transparent`, `Outline`, `PostProcess`, and `UI` → real per-pass millisecond timings. | **S** | `EngineCore.cpp`, `Context.cpp`, `GameHud.cpp` |
| **P2** | **Material-Shared `@group(2)` Bind Groups + `DepthPrePass` (or Coarse Sort Buckets)** | Substantially fewer state switches and less overdraw in foliage-dense diorama views. | **M** | `PipelineScene.cpp`, `PipelineRender.cpp`, `Scene.hpp` |
| **P2** | **Reverse-Z (`Depth32Float`) + `meshoptimizer` (QEM LODs + Vertex-Cache Opt)** | Eliminates holes in LOD1–3, kills Z-fighting, improves shadow/GTAO precision, speeds up loading & rasterization. | **M** | `Camera.cpp`, `Context.cpp`, `SceneMeshOps.cpp` |
| **P3** | **GPU-Driven `MultiDrawIndexedIndirect` (activating `GpuCuller`)** | Slashes CPU draw overhead across 1,000+ flora/village objects and halves per-draw data (128 B SSBO). | **L** | `GpuCuller.cpp`, `PipelineRender.cpp`, `rhi` |
| **P3** | **Render Graph / Declarative Pass Dependencies** | Automatic Vulkan barriers and automatic elision of `OpaqueCopy` / depth linearize / MSAA store when unused. | **L** | `EngineCore.cpp`, `Pipeline.cpp`, `VulkanCommand.cpp` |
| **P3** | **Async Texture/GLB Streaming + BC7/KTX2 Pipeline + `tinyexr`** | Faster startup, 4–6× smaller textures in RAM/VRAM, and full PBR HDRI compatibility. | **M** | `AssetManager.*`, `FastGltfParser.cpp`, `TextureDecoderHdr.cpp`, `game/tools/` |
| **P4** | **Hardware Ray Tracing (`VK_KHR_ray_query`) + TLAS Refit** | 5–20× faster RT on modern desktop GPUs compared to software BVH2 compute traversal. | **L** | `rhi/vulkan/`, `RayTracingScene.*`, `RayTracingPass.*` |
| **P4** | **Flat-Handle Scene / SoA Transform Array** | Long-term replacement for the `shared_ptr<SceneNode>` tree to maximize cache locality across culling, animation, skinning, and light collection. | **L** | `Scene.*`, `Quadtree.*`, `Entity.*`, `RayPicker.cpp` |

### C. Developer & Debugging Tools
- **Visual Debug Views in `[F3]` (`S`):** Dropdown in `tonemap.wgsl` / `pbr.wgsl` switching directly to *Albedo / Normal / Roughness / Metallic / AO / Shadow Map / Cluster Heatmap / Overdraw / LOD Colorization* — makes rendering bugs visible in seconds.
- **Screenshot Golden Tests with SSIM/PSNR Diff (`S`):** Build on the existing `--screenshot` flag across 4 canonical camera angles (village square, water, night bloom, close zoom) to catch shader regressions automatically.
- **Game Shader Hot-Reload Hook (`S`):** `OnShadersReloaded` in `EngineCore` + adding `terrain.wgsl`, `water.wgsl`, and `selection_ring.wgsl` to `kEmbeddedSpirvShaders` enables live tuning without restarting.
- **Deterministic Fixed Timestep + Input Replay (`S–M`):** Makes simulation, animation transitions, and performance benchmarks reproducibly exact.
- **Preloaded Ambient Soundscapes (`S`):** Pair `SoundEngine::Update()` with a preload cache for seamless spatial ambience (stream murmur at `RiverCenterZ`, waterwheel clatter at `watermill`, daytime birds, evening crickets, blacksmith anvil).

---

## 7. Prioritized Implementation Roadmap

| Phase | Scope (est. effort) | Outcome |
|---|---|---|
| **Phase 1: Immediate Bug Fixes** *(~1 day, S)* | `S-01` (`AgX pow(2.2)`), `P-02` (`ClampToEdge` sampler), `PP-02` (`needsLinearDepth` + `preparedDepthThisFrame_`), `PP-01` (`windStrength` guard), `C-01` (`Camera` pitch fix), `C-02` (`OcclusionBuffer` gating), `P-01` (`Skybox` gen sync), `P-03` (`AabbRenderer`), `S-02` (`evalIridescence`), `PP-06` (`4096` cap), `S-03` partial (`TerrainPass` sRGB mips), `C-03` (`glm::inverse` guard) | All critical visual, crash, and correctness bugs resolved |
| **Phase 2: Quick Perf & Look Wins** *(~2–3 days, S–M)* | `P-07` (`hasTransmissiveItems_`), `P-09` (coarse sort buckets + `isDoubleSided`), `P-10` (`pbr.wgsl` flag gating), `P-04` (`outline.wgsl` wind+alpha), `PP-12` (`ShadowPass` dual pipelines + sort + ring guard), `PP-16` (grain after FXAA), `PP-17` (auto-exposure mip/histogram), `S-09` (bloom normalization + `isFinite`), `S-04`/`S-05` (glass specular & IBL multiscatter), `C-10` (`SceneTraversal` w/o heap `unordered_set`), `R-18` (`Context::Resize`), pass timestamp overlay | Noticeably higher FPS, cleaner lighting/glass/bloom, measurable pass timings |
| **Phase 3: Unified World Atmosphere** *(~3–5 days, M)* | `common/{lighting,wind,uniforms}.wgsl` for `terrain.wgsl`/`water.wgsl`/`pbr.wgsl`/`shadow.wgsl`/`outline.wgsl`, `S-06` (unified shadow bias + `textureDimensions`), `P-08` (IBL mip prefilter), `S-07` (ambient-only GTAO + `R8`), `P-11` (material-shared bind groups), `P-12` (batched MipGen), `P-05` (cluster projection), `C-14`/`C-15` (dirty flags & `Quadtree` cleanup) | Cohesive day/night cycle across *all* meshes, ground, and water; major CPU/GPU overhead cut |
| **Phase 4: Foundation & Next-Gen RHI** *(~1–2 weeks, M–L)* | `R-01`/`R-02`/`R-05`/`R-06`/`R-09`/`R-12` (Vulkan frame overlap, `DeletionQueue`, `DEVICE_LOCAL`, staging ring, precise barriers, `VkPipelineCache`) + `P-06` (per-frame rings), `C-05` (reverse-Z), `C-08` (`meshoptimizer`), `PP-11` (CSM), `PP-05` (RT linear depth + disocclusion + `PP-03`/`PP-04`/`PP-07`), `C-06`/`C-07`/`C-11` (job system, I/O thread, zero-copy textures) | Production-grade scalable core engine with full multi-frame pipelining |
| **Phase 5: High-End Features** *(optional, L)* | TAA + motion vectors, `MultiDrawIndexedIndirect`, render graph, `VK_KHR_ray_query`, half-res volumetric fog, animated clouds + cloud shadows, flat-handle scene | Modern AA quality and peak scalability for large towns/forests |

---

## Appendix: Verification & Follow-Up Checks

- **Directly verified in source:** `tonemap.wgsl:51-90, 280-367`, `Pipeline.cpp:457-474`, `pbr.wgsl:24-29, 640-664, 925-988`, `AabbRenderer.cpp:250-320`, `PostProcessPassRender.cpp:119-130`, `EngineCore.cpp:101-106, 226-305`, `VulkanSwapchain.cpp:243-263`, `RayTracingPass.cpp:505-513`, `Camera.cpp:30-154`, `Quadtree.cpp:352-366`, `TerrainPass.cpp:38, 58`.
- **Recommended checks after applying fixes:**
  - `ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest`
  - `node engine/scripts/compile_shaders_spirv.mjs --check`
  - `python3 engine/scripts/check_shader_sync.py`
  - `python3 engine/scripts/check_layering.py`
  - Visual verification via `--screenshot` for: (a) `AgX` daylight (no milky double gamma), (b) `19:30` evening (bloom + point lights on terrain), (c) glass/water close-up, (d) tree selection outline with wind, (e) forest sightline (no over-occlusion popping).
