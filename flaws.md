# Ausführliches Engine- & Grafik-Audit (inkl. Core Engine, Verbesserungen & Feature-Roadmap)

> **Navigation:** [← Spiel-Doku (`GAME.md`)](./docs/game/GAME.md) · [Engine-Handbuch (`ENGINE.md`)](./docs/engine/ENGINE.md) · [Dokumentations-Index](./docs/README.md)

**Datum:** 2026-12-19  
**Geprüfter Stand:** Arbeitsbaum über `1317e59` (inkl. laufender, noch uncommitteter v0.4-Änderungen an 34 Engine-Dateien)  
**Umfang:**
1. **RHI & GPU-Kontext** (`engine/src/rhi/**`, `engine/src/gpu/Context.*`, `Handle.hpp`)
2. **Render-Pipeline & Szene-Rendering** (`engine/src/gpu/Pipeline*.{hpp,cpp}`, `DrawHelpers.hpp`, `Uniforms.hpp`, `Skybox.*`, `AabbRenderer.*`, `GpuCuller.*`, `SpriteRenderer.*`, `ShaderManager.*`, `EngineCore.cpp`)
3. **Shader & Lichtmodell** (`engine/src/gpu/shaders/*.wgsl`, `common/*.wgsl`, `engine/web/shaders/*`, Schnittstellen zu `TerrainPass.cpp` / `WaterPass.cpp`)
4. **Post-Process, Schatten & Raytracing** (`ShadowPass.*`, `PostProcessPass*.{hpp,cpp}`, `RayTracing*.{hpp,cpp}`, `rt_*.wgsl`)
5. **Core Engine** (`engine/src/core/**`, `engine/src/engine/**`, `engine/src/scene/**`, `engine/src/audio/**`)

> **Legende:**  
> - **`[BEKANNT]`** = bereits in der früheren `v0.4`-Spezifikation (archiviert im Git-Tag `0.4`, Zusammenfassung in [`docs/game/GAME.md`](./docs/game/GAME.md)) erwähnt; hier nur bei noch offenen Restbugs oder neuen Details aufgeführt.  
> - **Korrekturen zu `v0.4`-Plan:** Einige dort geplante Punkte sind im aktuellen Arbeitsbaum bereits umgesetzt (`lights[32]`, `isBark`-Ausschluss in `PipelineHelpers.hpp`, `gtao_blur` 3×3, `AutoExposure`-Gating, `instanceCustomData`-Packing, `UpdateTransformsImpl` ohne `unordered_set` – letzteres steckt stattdessen noch in `SceneTraversal.hpp`, siehe [C-10](#c-10)).  
> - **Transparenz:** `game/src/render/*` wurde nicht vollflächig auditiert, nur konkrete Schnittstellen (`TerrainPass.cpp` Mip-Bug, `WaterPass`, `MedievalApp.cpp`).

---

## Executive Summary – Die Top-10-Befunde mit sofortigem Impact

| # | Schweregrad | Bereich | Kernproblem | Warum sofort relevant |
|---|---|---|---|---|
| 1 | **KRITISCH** | Shader | [`tonemapAgX`](#s-01) liefert sRGB-encodierte Werte statt Linear → **doppeltes Gamma (`x^(1/5.28)`)** | v0.4 schaltet `AgX` ein → komplettes Bild wird flau/milchig/überhellt |
| 2 | **KRITISCH** | Pipeline / Shader | [`defaultSampler` (`Repeat`, 16× Aniso)](#p-02) für `brdfLutTexture` und `opaqueColorTexture` | Wrap-Säume an Streifwinkeln, Rand-Bleeding bei gefrostetem Glas |
| 3 | **KRITISCH** | Post-Process | [`needsLinearDepth`](#pp-02) ignoriert SSR & God Rays; FXAA liest stale Depth | Kaputte SSR, durch Wände scheinende God Rays, veraltete Tiefenmaske |
| 4 | **KRITISCH** | Core Engine | [`OcclusionBuffer::RasterizeOccluder`](#c-02) behandelt Laub/Instanzen/Glas als massive Wände | Verdeckt ganze Dörfer hinter einer Wald-Instanz-AABB (Over-Occlusion) |
| 5 | **KRITISCH** | Core Engine | [`Camera`](#c-01) hat invertiertes Pitch-Vorzeichen zwischen `Orbit`, `Fly` und `SetPositionAndTarget` | Moduswechsel/Teleport spiegelt Blickrichtung oder setzt Kamera unter Boden |
| 6 | **KRITISCH** | Pipeline | [`Skybox`](#p-01) hält nach IBL-Preset-Wechsel ein totes Cubemap-View-Handle | Use-After-Free / schwarzer Himmel / Validation-Crash nach Preset-Wechsel |
| 7 | **KRITISCH** | Pipeline | [`AabbRenderer::FlushAABBLines`](#p-03) zerstört VBO mid-RenderPass & überschreibt Slot 15 | UAF bei Buffer-Wachstum, falsche Projektion bei >16 Flushes/Frame |
| 8 | **KRITISCH** | RHI (Vulkan) | [Keine Deferred Destruction + Deadlock in `PresentSurface`](#r-01) | GPU-UAF bei Frame-Overlap, Layout-Leak, potenzieller Queue-Hang |
| 9 | **HOCH** | Pipeline / Shader | [`pbr.wgsl`](#p-09) macht 8 unbedingte Textur-Fetches vor `discard`/`Unlit` + 8 Bump-Taps | Enorme verschwendete Fragment-Bandbreite auf Overdraw & Laub-Cutouts |
| 10 | **HOCH** | Pipeline / RHI | [Alle `CpuRing`-Buffer schreiben Offset 0](#p-06) (nur „sicher“ wegen verstecktem Sync-Stall pro Frame) | Vernichtet jeglichen CPU-GPU-Parallelismus; blockiert `kMaxFramesInFlight = 2` |

**Quick-Win-Prognose:** Allein die **P0/P1-Fixes** (ca. 1–2 Tage Aufwand) beheben den kompletten AgX-Gamma-Fehler, die meisten Artefakte bei Glas/BRDF/Outlines/Occlusion, sparen **bis zu 7–15 Textur-Fetches pro Pixel**, eliminieren den doppelten 4×-MSAA-Resolve ohne Transmission und stoppen ungenutzte `2048²`-Shadow-Neuzeichnungen bei Windstille.

---

## Inhaltsverzeichnis

1. [RHI & GPU-Kontext (`R-01` – `R-20`)](#1-rhi--gpu-kontext)
2. [Render-Pipeline & Szene-Rendering (`P-01` – `P-19`)](#2-render-pipeline--szene-rendering)
3. [Shader & Lichtmodell (`S-01` – `S-20`)](#3-shader--lichtmodell)
4. [Post-Process, Schatten & Raytracing (`PP-01` – `PP-18`)](#4-post-process-schatten--raytracing)
5. [Core Engine (`C-01` – `C-22`)](#5-core-engine)
6. [Naheliegende Verbesserungen & empfohlene Features](#6-naheliegende-verbesserungen--empfohlene-features)
7. [Priorisierte Umsetzungs-Roadmap](#7-priorisierte-umsetzungs-roadmap)

---

## 1. RHI & GPU-Kontext

Geprüfte Dateien: `engine/src/rhi/{Types,Handles,SlotPool,Descriptors,CommandList,Backend,Device}.*`, `engine/src/rhi/vulkan/*`, `engine/src/rhi/webgpu/*`, `engine/src/gpu/Context.*`, `engine/src/gpu/Handle.hpp`.

### R-01 · [KRITISCH] Keine Deferred Destruction in `VulkanBackend` + dauerhaftes Layout-Leak
- **Ort:** `engine/src/rhi/vulkan/VulkanResources.cpp:417-476`, `engine/src/rhi/vulkan/VulkanCommon.hpp:253-254`, `engine/src/rhi/vulkan/VulkanBackend.cpp:366-384`
- **Problem:** `DestroyBuffer`, `DestroyTexture`, `DestroyTextureView`, `DestroySampler`, `DestroyShader`, `DestroyBindGroup`, `DestroyRenderPipeline`, `DestroyComputePipeline` und `DestroyQuerySet` geben native Vulkan-/VMA-Objekte **sofort** frei (`vmaDestroyBuffer`, `freeDescriptorSets`, `destroyPipeline`). `DestroyBindGroupLayout` (`Z. 449`) und `DestroyPipelineLayout` (`Z. 455`) parken ihre Handles in `retiredDescriptorSetLayouts_` / `retiredPipelineLayouts_`, die **erst in `Shutdown()`** (`VulkanBackend.cpp:366-384`) geleert werden.
- **Auswirkung:** Stabilität / Memory-Leak. Dass es aktuell nicht crasht, liegt ausschließlich am synchronen `waitForFences` pro `Submit()`. Mit echtem Frame-Overlap (`kMaxFramesInFlight = 2`) entsteht sofortiges GPU-Use-After-Free; `retired*Layouts_` wachsen über die Laufzeit monoton.
- **Vorschlag:** Pro Frame-Slot eine Fence-/Timeline-Semaphore-getagte `DeletionQueue` einführen und nach Abschluss des jeweiligen Frame-Fences leeren (inkl. Layouts).

### R-02 · [KRITISCH] Deadlock-Gefahr in `VulkanBackend::PresentSurface()` & ignorierte Sync-Fehler `[BEKANNT]` (neues Detail)
- **Ort:** `engine/src/rhi/vulkan/VulkanSwapchain.cpp:215-273`, `engine/src/rhi/vulkan/VulkanCommand.cpp:400-440, 604-612`
- **Problem:** `[BEKANNT]` `plan/13:376` erwähnt bereits das doppelte synchrone `waitForFences`. Neu entdeckt: `AcquireNextSurfaceView()` resettet `frameFences_[frameIndex_]` (`Z. 234`), `Submit()` übergibt jedoch `fence = {}` (`VulkanCommand.cpp:611`). Erst `PresentSurface()` signalisiert Fence und `renderFinishedSemaphores_`:
  ```cpp
  if (const vk::CommandBuffer cmd{BeginOneTimeCommands()}) {
      ...
      EndAndSubmitOneTimeCommands(cmd, frameFences_[frameIndex_], ...);
  }
  const vk::Result presRes{graphicsQueue_.presentKHR(&presentInfo)};
  ```
  Schlägt `BeginOneTimeCommands()` fehl, bleiben Fence **und** Present-Semaphore dauerhaft unsignaled, während `presentKHR` darauf wartet → **GPU-/Queue-Deadlock**. Außerdem werden Rückgabewerte von `cmd.end()`, `resetFences`, `submit2` und `waitForFences` verworfen.
- **Auswirkung:** Stabilität / Performance (zwei volle CPU-GPU-Stalls pro Frame, null Overlap trotz `kMaxFramesInFlight = 2`).
- **Vorschlag:** Pro Frame-Slot eigenen `VkCommandPool` + `VkCommandBuffer` + Render-Fence vorhalten; Render-Pass-Submit und Present-Layout-Transition in **einem** Submit zusammenfassen, alle `vk::Result`-Werte prüfen und bei Fehler keinesfalls `presentKHR` aufrufen.

### R-03 · [HOCH] Silent Index-Shift bei ungültigem Handle in bindless `textureViewArray` (Vulkan)
- **Ort:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:295-315` vs. `engine/src/rhi/webgpu/WebGpuPipelines.cpp:185-197`
- **Problem:** Vulkan überspringt ungültige Einträge still (`if (!tvRec || !tvRec->view) { continue; }`), während WebGPU korrekt `std::unexpected(...)` liefert.
- **Auswirkung:** Sichtbar / Korrektheit (Vulkan). Jeder ungültige Slot verschiebt **alle nachfolgenden Textur-Indizes um -1**, sodass Shader falsche Texturen samplen.
- **Vorschlag:** Analog zu WebGPU sofort einen Fehler zurückgeben (und `vkSet` freigeben) oder konsequent auf einen Fallback-TextureView abbilden.

### R-04 · [HOCH] `CreateBindGroupLayout` setzt Bindless-Flags ungeprüft & `DescriptorPool`-Slots werden nie wiederverwendet
- **Ort:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:46-57, 110-165`
- **Problem:** (1) Bei `count > 1u` werden `ePartiallyBound | eUpdateUnusedWhilePending | eUpdateAfterBind | eUpdateAfterBindPool` ohne Prüfung von `caps_.supportsBindlessTextures` gesetzt. (2) `AllocateDescriptorSet` fragt ausschließlich `descriptorPools_.back()` (`Z. 149`) — in älteren Pools freigegebene Slots werden **nie wieder genutzt**, `descriptorPools_` wächst monoton.
- **Auswirkung:** Stabilität / Memory-Leak / Validation-Errors auf Treibern ohne `descriptorIndexing`.
- **Vorschlag:** Bei `!caps_.supportsBindlessTextures && count > 1u` Fehler liefern; bei Pool-Allocation über alle Pools iterieren bzw. Freelist/Linear-Per-Frame-Pools nutzen.

### R-05 · [HOCH] `VulkanBackend::CreateBuffer` legt statische Buffer als `HOST_VISIBLE | MAPPED` an
- **Ort:** `engine/src/rhi/vulkan/VulkanResources.cpp:25-36`, `engine/src/rhi/Descriptors.hpp:61`
- **Problem:**
  ```cpp
  const bool hostWrite{HasFlag(desc.usage, BufferUsage::CpuRing) || HasFlag(desc.usage, BufferUsage::Uniform) ||
                       HasFlag(desc.usage, BufferUsage::CopyDst) || !desc.initialData.empty()};
  ```
  Da `BufferDesc::usage` standardmäßig `Vertex | CopyDst` enthält, werden praktisch **alle** statischen VBOs/IBOs/SSBOs als `HOST_ACCESS_SEQUENTIAL_WRITE | MAPPED` angelegt.
- **Auswirkung:** Performance / VRAM (belastet das begrenzte ReBAR-Budget bzw. landet ohne ReBAR in System-RAM statt `DEVICE_LOCAL`).
- **Vorschlag:** `hostWrite` strikt auf `CpuRing` (und optional kleine `Uniform`-Buffer) beschränken; statische Geometrie als reines `DEVICE_LOCAL` über Staging-Ring befüllen.

### R-06 · [HOCH] Sync-Stall- & Allokations-Sturm bei jedem `WriteTexture` / `WriteBuffer` (+ CPU-Kopie in WebGPU)
- **Ort:** `engine/src/rhi/vulkan/VulkanResources.cpp:287-302, 318-375`; `engine/src/rhi/webgpu/WebGpuResources.cpp:328-350`
- **Problem:** In Vulkan allokiert jedes `WriteTexture` (jede einzelne Mip-Stufe!) und jeder nicht-mapped `WriteBuffer` einen neuen Staging-Buffer + CommandBuffer + synchrones `waitForFences` + sofortiges Destroy (50 Texturen × 10 Mips = 500 GPU-Flushes!). In WebGPU kopiert `WriteTexture` bei `bytesPerRow % 256 != 0` unnötig zeilenweise in einen `std::vector<std::byte>`, obwohl `wgpuQueueWriteTexture` keine 256-Byte-Ausrichtung verlangt.
- **Auswirkung:** Performance (massive Ladezeiten und Streaming-Hitches).
- **Vorschlag:** Persistenten Staging-Ringbuffer + gebatchtes `FlushUploads()` vor dem Renderpass in Vulkan; in WebGPU `wgpuQueueWriteTexture` direkt mit `layout.offset` / `srcRowBytes` aufrufen.

### R-07 · [HOCH] Gamma-/Surface-Format- und `DeviceConfig`-Paritätsfehler (Vulkan vs. WebGPU)
- **Ort:** `engine/src/rhi/vulkan/VulkanSwapchain.cpp:35-65, 92`; `engine/src/rhi/webgpu/WebGpuBackend.cpp:125, 382-399, 428-449`; `engine/src/gpu/Context.cpp:178-184`
- **Problem:** (1) Vulkan ignoriert `preferSrgbSurface`, `vsync` und `enableSurfaceCopySrc` komplett (WebGPU wählt `BGRA8UnormSrgb`, Vulkan `BGRA8Unorm`). (2) Vulkan prüft weder `eSrgbNonlinear` noch `surfCaps.supportedUsageFlags` vor `eTransferDst`; wenn keines der 3 Standardformate passt, stimmt `surfaceFormat_` nicht mit `surfFormats.front()` überein. (3) `Context::Initialize` reicht `config.canvasId` nie durch (`WebGpuBackend.cpp:125` hardcodet `"#canvas"`).
- **Auswirkung:** Sichtbar / Backend-Parität / mögliche Swapchain-Fehler auf Wayland/MoltenVK/Android.
- **Vorschlag:** Flags in `VulkanBackend` auswerten, `FromVkFormat()` für den Fallback nutzen, `supportedUsageFlags` prüfen, `canvasId` in `DeviceConfig` durchreichen.

### R-08 · [HOCH] Falsche `bufferImageHeight` bei komprimierten Texturen & hartkodiertes `z = 0` bei 3D-Copies (Vulkan)
- **Ort:** `engine/src/rhi/vulkan/VulkanResources.cpp:340-360`; `engine/src/rhi/vulkan/VulkanCommand.cpp:515-526, 567`
- **Problem:** Für komprimierte Formate wird `bufferRowLength` korrekt in Texel umgerechnet, `bufferImageHeight` übernimmt aber unverändert Blockzeilen (`layout.rowsPerImage`) statt `rowsPerImage * 4u`. In `CopyTextureToTexture` / `CopyTextureToBuffer` ist `offset.z` selbst für `Tex3D` hart `0`.
- **Auswirkung:** Sichtbar / Validation-Errors (Slice-Korruption bei 3D-Texturen und komprimierten 2D-Arrays).
- **Vorschlag:** Bei `IsCompressedFormat` `bufferImageHeight = layout.rowsPerImage * 4u`; bei `Tex3D` `origin.z` übergeben.

### R-09 · [HOCH] Übermäßige `eAllCommands`- & doppelte globale `MemoryBarrier2`-Barrieren `[BEKANNT]` (neues Detail)
- **Ort:** `engine/src/rhi/vulkan/VulkanCommand.cpp:87-125, 227-232, 355-362, 386, 392, 597-600`
- **Problem:** Zusätzlich zu `[BEKANNT]` (`plan/13:376`): (1) Selbst `oldLayout == eUndefined` setzt `srcStage = eAllCommands` und `srcAccess = eMemoryRead | eMemoryWrite` (statt `eNone`) und allokiert pro Aufruf einen `std::vector<vk::ImageMemoryBarrier2>`. (2) `ReplayRenderPass`/`ReplayComputePass` emittieren **zusätzlich** globale `MemoryBarrier2`, plus nach jedem `Dispatch` und am `Submit`-Ende. (3) Pre-Pass-Loop erkennt keine Read/Write-Subresource-Konflikte.
- **Auswirkung:** Performance (massive Pipeline-Bubbles + Per-Pass-Heap-Allokation).
- **Vorschlag:** Echte `{srcStage, srcAccess} -> {dstStage, dstAccess}`-Tabelle + Stack-/Scratch-Sammlung + Konfliktprüfung.

### R-10 · [HOCH] Dangling Raw Pointer in WebGPU-Callbacks & zu kurzes 100-ms-Init-Timeout
- **Ort:** `engine/src/rhi/webgpu/WebGpuBackend.cpp:159-165, 308-321, 348-355`
- **Problem:** `deviceLostCallbackInfo.userdata1` und `uncapturedErrorCallbackInfo.userdata1` erhalten `health_.get()` (roher Pointer statt besitzendem `shared_ptr`). Späte/asynchrone Callbacks nach Zerstörung sind UAF. Native Adapter-/Device-Request-Loops brechen nach `1000 * 100 µs = 100 ms` ab.
- **Auswirkung:** Stabilität (UAF bei Teardown; sporadische Init-Fehler bei kaltem Treiber/SwiftShader/Optimus-Wakeup).
- **Vorschlag:** Heap-allokierten `shared_ptr<BackendHealth>*` im Callback halten (Freigabe bei `DeviceLost(Destroyed)`), Init-Timeout auf `>= 5 s` erhöhen.

### R-11 · [HOCH] `CommandEncoder` liefert rohe Pointer in wachsenden `std::vector` + unsynchronisierter `SlotPool`
- **Ort:** `engine/src/rhi/CommandList.hpp:471-503`, `engine/src/rhi/SlotPool.hpp:20-115`, `engine/src/rhi/Handles.hpp:138-180`
- **Problem:** `BeginRenderPass` / `BeginComputePass` liefern `&emplaced` in `std::vector<EncoderCommand> commands_` — erneutes Recording nach Überschreiten der Reserve (`16`) invalidiert `record_`. `rhi::Unique<H>` suggeriert über `std::weak_ptr<IDeviceDeleter>` Thread-Safety, `SlotPool` hat aber keinerlei Synchronisation.
- **Auswirkung:** Stabilität (Dangling-Pointer-UB / Data-Race bei Destruction aus Worker-Threads).
- **Vorschlag:** `size_t recordIndex_` statt Raw-Pointer in Encodern; `SlotPool` thread-affine asserten oder über mutex-geschützte Deferred-Destroy-Queue absichern.

### R-12 · [MITTEL] Kein `VkPipelineCache` & Pipeline-/Command-Imparität in Vulkan
- **Ort:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:410, 421, 429-432, 521, 552`; `engine/src/rhi/vulkan/VulkanCommand.cpp:314-319`
- **Problem:** `createGraphicsPipeline`/`createComputePipeline` übergeben immer `vk::PipelineCache{}`. `SetBlendConstant`, `SetStencilReference`, `stripIndexFormat`, `unclippedDepth`, `alphaToCoverageEnabled` und `vertex/fragment/computeConstants` werden still ignoriert.
- **Auswirkung:** Performance (längerer Cold-Start) & RHI-Parität.
- **Vorschlag:** `VkPipelineCache` von Disk laden/speichern; fehlende DynamicStates, Flags und `VkSpecializationInfo` abbilden.

### R-13 · [MITTEL] 8 `DeviceCapabilities`-Felder in Vulkan auf Minimal-Defaults & falsches Alignment in WebGPU
- **Ort:** `engine/src/rhi/vulkan/VulkanBackend.cpp:305-315`; `engine/src/rhi/webgpu/WebGpuBackend.cpp:271-278`
- **Problem:** Vulkan befüllt `maxTextureDimension2D`, `maxComputeInvocationsPerWorkgroup`, `maxComputeWorkgroupSizeX`, `minUniformBufferOffsetAlignment`, `minStorageBufferOffsetAlignment`, `maxBindGroups`, `maxColorAttachments` und `maxBufferSize` nie aus `props.limits`, setzt `supportsDesktopRayTracing = true` blind. WebGPU fordert `256` an, speichert aber den Adapterwert (z. B. `64`).
- **Auswirkung:** Falsche Limits/Alignment-Entscheidungen im Renderer.
- **Vorschlag:** Echte `props.limits` übernehmen; in WebGPU `requiredLimits.minUniformBufferOffsetAlignment` melden.

### R-14 · [MITTEL] Fehlende Validierung in `VulkanPipelines` / `VulkanCommand`
- **Ort:** `engine/src/rhi/vulkan/VulkanPipelines.cpp:217-235`; `engine/src/rhi/vulkan/VulkanCommand.cpp:576-593`
- **Problem:** Unbekannte Bindings werden still übersprungen; `entry.size == 0` verhält sich anders als in WebGPU; `ClearBuffer` ohne Alignment-/Bounds-Check; `ResolveQuerySet` nutzt synchrones `eWait` ohne Bounds-Check.
- **Auswirkung:** Stabilität / Parität.
- **Vorschlag:** Typ-/Bounds-/Alignment-Checks an WebGPU angleichen und `eWait` entfernen.

### R-15 · [MITTEL] Vulkan ohne `VK_EXT_debug_utils`, `IsDeviceLost()` & `GetUncapturedErrorCount()`
- **Ort:** `engine/src/rhi/vulkan/VulkanBackend.cpp:74-95`, `VulkanCommon.hpp:173-200`
- **Problem:** Selbst bei `enableValidation = true` kein Debug-Messenger; `IsDeviceLost()`/`GetUncapturedErrorCount()` bleiben immer `false`/`0`.
- **Auswirkung:** CI-Validierungstests erkennen Vulkan-Validierungsfehler nie.
- **Vorschlag:** `VK_EXT_debug_utils`-Messenger mit `atomic<uint64_t>`-Zähler registrieren, `eErrorDeviceLost` tracken.

### R-16 · [MITTEL] `WebGpuBackend::ReadBufferSync` auf WASM unbrauchbar & synchroner Stall pro Validation-Scope
- **Ort:** `engine/src/rhi/webgpu/WebGpuResources.cpp:150-156, 178-215, 408-438`; `WebGpuPipelines.cpp:215, 369, 417`
- **Problem:** Synchroner 2000×-Poll auf WASM kann `MapReadAsync` nie auflösen. Bei `enableValidation_ == true` ruft jede einzelne Ressourcen-/Pipeline-Erstellung synchron `wgpuDevicePoll(device, WGPU_TRUE, nullptr)` auf.
- **Auswirkung:** Korrektheit (WASM) / massive Debug-Slowdowns.
- **Vorschlag:** Auf WASM `std::unexpected` / async API erzwingen; Validation-Error-Scopes gebatcht/async pro Frame poppen.

### R-17 · [MITTEL] `WriteTimestampAtStage` ohne Barriere + `StagedBindGroupState` hart auf 4 BindGroups
- **Ort:** `engine/src/rhi/vulkan/VulkanCommand.cpp:17-68, 337-340, 397-400`
- **Problem:** `resetQueryPool` direkt vor `writeTimestamp2` ohne Barriere (kein initiales Reset bei `CreateQuerySet`, obwohl `hostQueryReset` aktiviert ist). `staged` hat feste Größe `4` (BindGroups `>= 4` still verworfen), identische Bindings werden nicht gefiltert.
- **Auswirkung:** Validation-Errors & redundante `vkCmdBindDescriptorSets`.
- **Vorschlag:** `hostQueryReset` nutzen, `staged` auf `8` vergrößern und identische Bindings deduplizieren.

### R-18 · [MITTEL] `Context::Resize` verschluckt Fehler & `ReadbackHeadlessRGBA8` lückenhaft
- **Ort:** `engine/src/gpu/Context.cpp:224-239, 385-440`
- **Problem:** `(void)CreateRenderBuffers()` ignoriert OOM/Fehler; kein `WaitIdle()` vor Zerstörung alter Targets. `ReadbackHeadlessRGBA8` nutzt `std::memcpy` ohne `#include <cstring>`, setzt Alpha `255` nur für BGRA (nicht RGBA), ruft 2× `WaitIdle()` und allokiert jedes Mal einen neuen Staging-Buffer.
- **Auswirkung:** Stabilität / Portabilität / Screenshot-Kosten.
- **Vorschlag:** `Result<void>` zurückgeben, alte Targets erst nach erfolgreichem Neubau tauschen, `#include <cstring>`, Alpha vereinheitlichen, Staging-Buffer cachen.

### R-19 · [MITTEL] Integer-Overflow-Check & `BufferRecord::size`-Parität in WebGPU
- **Ort:** `engine/src/rhi/webgpu/WebGpuResources.cpp:20, 232`; `VulkanResources.cpp:20, 277`; `WebGpuTypes.cpp:97-103`
- **Problem:** `offset + data.size() > rec->size` kann überlaufen; Vulkan speichert `alignedSize` in `size`, WebGPU `rawSize`; `ToWgpuBufferUsage` verwirft bei `MapRead` still andere Flags.
- **Auswirkung:** Stabilität / Backend-Parität.
- **Vorschlag:** Overflow-sicheres `offset > size || data.size() > size - offset`, `rawSize` in Vulkan spiegeln, illegale Flag-Kombinationen ablehnen.

### R-20 · [NIEDRIG] Namenskollision `gpu::BufferHandle` vs. `rhi::BufferHandle` & `CommandEncoder`-Churn
- **Ort:** `engine/src/gpu/Handle.hpp:81-91`; `engine/src/rhi/CommandList.hpp:58-65, 265-360, 468`
- **Problem:** `bgl::gpu::BufferHandle` ist ein *besitzendes* `UniqueBuffer`, `bgl::rhi::BufferHandle` ein nicht-besitzendes 8-Byte-Handle. `label_ = std::string{label}` allokiert unnötig; `dynamicOffsets.size() > 4` wird still abgeschnitten; `RenderPassEncoder` dedupliziert weder `SetBindGroup` noch `SetVertexBuffer`/`SetIndexBuffer`.
- **Auswirkung:** Wartbarkeit / kleiner CPU-Overhead.
- **Vorschlag:** Legacy-Aliase `[[deprecated]]`, `label_.assign(label)`, Assert/Log bei `> 4` Offsets, State-Deduplizierung ergänzen.

---

## 2. Render-Pipeline & Szene-Rendering

Geprüfte Dateien: `engine/src/gpu/Pipeline*.{hpp,cpp}`, `PipelineHelpers.hpp`, `DrawHelpers.hpp`, `Uniforms.hpp`, `Skybox.*`, `AabbRenderer.*`, `GpuCuller.*`, `GpuRayPicker.*`, `ShaderManager.*`, `SpriteRenderer.*`, `Context.cpp`, `EngineCore.cpp`.

### P-01 · [KRITISCH] Dangling/veraltetes Cubemap-View-Handle in `Skybox` nach IBL-Preset-Wechsel
- **Ort:** `engine/src/engine/EngineCore.cpp:105`, `engine/src/gpu/PipelineIBL.cpp:504, 614-615`, `engine/src/gpu/Skybox.cpp:226-229`
- **Problem:** `skybox_.SetEnvironmentCubemap(...)` wird nur in `EngineCore::Initialize()` (und `EngineImpl.cpp:52`, nicht aber bei `LoadCustomHdrEnvironment` oder direkten `PipelineManager`-Aufrufen) aufgerufen. `BuildEnvironmentFromHdrFaces()` zerstört `envCubemapView_` und erneuert nur `sceneGlobalsBindGroup_` — `Skybox::bindGroup_` hält danach ein totes Handle.
- **Auswirkung:** Use-After-Free / Validation-Crash / schwarze Skybox nach Custom-HDR-Load oder Preset-Wechsel.
- **Vorschlag:** `uint64_t envCubemapGeneration_` im `PipelineManager` mitführen und in `EngineCore::Render()` vor `skybox_.Render(...)` bei Änderung `SetEnvironmentCubemap(...)` aufrufen.

### P-02 · [KRITISCH] `defaultSampler` (`Repeat`, 16× Aniso) für `brdfLutTexture` und `opaqueColorTexture`
- **Ort:** `engine/src/gpu/Pipeline.cpp:250-264`, `engine/src/gpu/shaders/pbr.wgsl:928, 946, 985`
- **Problem:** Beide **nicht-kachelbaren** Texturen werden mit `defaultSampler` (`Repeat`, `maxAnisotropy = 16`) gesampelt. Bei der BRDF-LUT wickelt bilineares Filtering `NdotV ≈ 0`/`1` und `roughness = 1.0` über die gegenüberliegende Kante. Bei `opaqueColorTexture` auf Mip 4 (~80 px breit, Halb-Texel `0.00625`) reicht `clamp(refrUV, 0.001, 0.999)` nicht aus → gefrostetes Glas zieht den **gegenüberliegenden Bildschirmrand** rein!
- **Auswirkung:** Sichtbare Säume an Streifwinkeln/rauen Materialien & Rand-Bleeding bei Glas/Transmission.
- **Vorschlag:** Dedizierten `clampLinearSampler_` (`ClampToEdge`, `maxAnisotropy = 1`) in `@group(0)` binden und für `brdfLutTexture`, `opaqueColorTexture` und `ggx_prefilter.wgsl` nutzen.

### P-03 · [KRITISCH] `AabbRenderer::FlushAABBLines` zerstört Vertex-Buffer mid-RenderPass & überschreibt Slot 15
- **Ort:** `engine/src/gpu/AabbRenderer.cpp:270-296`, `engine/src/engine/EngineCore.cpp:299`, `game/src/MedievalApp.cpp:1151`
- **Problem:** Bei Buffer-Wachstum ruft `FlushAABBLines` mitten im laufenden `transparentPass` `aabbVertexBuffer_.Reset()` auf und setzt `writeOffset = 0`. Ab >16 Flushes pro Frame wird Slot `15` (`kMaxUniformSlots - 1u`) in-place überschrieben → frühere Draws lesen die letzte `viewProj`-Matrix.
- **Auswirkung:** UAF/Validation-Fehler bei Wachstum; falsche Projektion bei >16 Flushes/Frame.
- **Vorschlag:** Alte Buffer in Deferred-Delete-Queue parken; Uniform-Ring dynamisch mitwachsen lassen.

### P-04 · [KRITISCH] `RenderSelectionOutline` ohne Alpha-Mask, ohne Wind und ohne `IsZeroScale()`-Filter
- **Ort:** `engine/src/gpu/shaders/outline.wgsl:7-44`, `engine/src/gpu/PipelineEffects.cpp:447-460, 530-550`
- **Problem:** `outline.wgsl` ignoriert `IsFoliage`-Windbewegung und `alphaMode == 1u` (`discard`) → ausgewählte Bäume bekommen eine **starre, rechteckige Karten-Silhouette**. `RenderSelectionOutline` prüft weder `IsZeroScale()` (Geister-Outlines bei versteckten Sub-Nodes/Props) noch frustum-cullt es Instanzen oder packt `instanceCustomData`.
- **Auswirkung:** Sichtbar kaputte Auswahl-Silhouetten & verschwendete GPU-Draws.
- **Vorschlag:** `IsZeroScale()` überspringen, `CollectVisibleInstanceTransforms(...)` wiederverwenden, Wind-Helper (`common/wind.wgsl`) + Alpha-Mask-Discard ergänzen.

### P-05 · [HOCH] `BuildClusteredLightGrid` mit inkonsistenter Kugelprojektion, Vollbild-Fallback & ohne Spot-Cone-Culling
- **Ort:** `engine/src/gpu/PipelineRender.cpp:120-149`
- **Problem:** Die Kugel-Ausdehnung wird bei `closestDepth = -z - radius` um das Zentrum `x / (-z)` gelegt (mathematisch nicht symmetrisch → kann die nähere Seite abschneiden!). Bei `-viewPos.z <= radius` wird pauschal **jedes** Tile markiert; Spot-Lights werden als volle Kugeln statt als Kegel gecullt.
- **Auswirkung:** Licht-Popping an Cluster-Kanten & Überfüllung von Cluster-Bitmasken.
- **Vorschlag:** Analytische Mara/McGuire-2D-Tangenten-Bounds (oder geclampte View-Space-AABB-Ecken) und Kegel-Bounding-Sphere für Spot-Lights nutzen.

### P-06 · [HOCH] Alle `CpuRing`-Buffer überschreiben Offset 0 (nur durch Sync-Stall pro Frame verdeckt)
- **Ort:** `engine/src/gpu/Uniforms.hpp:198`, `engine/src/gpu/DrawHelpers.hpp:220`, `PipelineEffects.cpp:623`, `Skybox.cpp:259`, `SpriteRenderer.cpp:605-608`, `VulkanCommand.cpp:447`, `VulkanCommon.hpp:163`
- **Problem:** Alle dynamischen Buffer schreiben direkt per `WriteBuffer(..., 0)` in gemappten Speicher. Nur der versteckte `waitForFences` in `VulkanCommand.cpp:447` verhindert sofortige Korruption bei `kMaxFramesInFlight = 2`.
- **Auswirkung:** Kompletter CPU-GPU-Stall in jedem Frame; harter Blocker für echtes Double-Buffering.
- **Vorschlag:** Echte per-Frame Sub-Ranges (`frameIndex_ % kMaxFramesInFlight`) in allen Ringbuffern einführen, bevor `VulkanCommand.cpp` asynchronisiert wird.

### P-07 · [HOCH] Doppeltes 4×-MSAA-Resolve & unnötige `OpaqueColorCopy`-Allokation/MipGen ohne Transmission
- **Ort:** `engine/src/engine/EngineCore.cpp:234, 269-277`, `engine/src/gpu/Context.cpp:271-273, 310-326`, `engine/src/gpu/Pipeline.hpp:518-521`
- **Problem:** `EnsureOpaqueCopyTexture` allokiert dauerhaft ~22 MiB RGBA16F + 5 Mips (1080p) jeden Frame. `HasTransparentItems()` triggert MSAA-Store (`64 MiB`), Resolve, Copy, **4 MipGen-Passes** und MSAA-Reload (`64 MiB`) selbst für reine `AlphaMode::Blend`-Meshes ohne Transmission. Selbst ohne Snapshot erzwingt `Context::BeginFrame()` `preserveMsaa = true` + Resolve.
- **Auswirkung:** Massive Speicherbandbreite (besonders TBDR/iGPU) & ~22 MiB unnötiges VRAM.
- **Vorschlag:** `hasTransmissiveItems_` separat tracken; `OpaqueCopy` + `MipGen` nur bei `hasTransmissiveItems_ || opaqueSnapshotEnabled_`; `Context::BeginFrame(bool needsSnapshot)` parametrisieren.

### P-08 · [HOCH] `PipelineIBL`: `ggx_prefilter.wgsl` sampelt nur Mip 0 + doppelte `1/π`-Division bei SH-API
- **Ort:** `engine/src/gpu/shaders/ggx_prefilter.wgsl:26-31, 68`, `engine/src/gpu/PipelineIBL.cpp:280, 484-488, 523, 542`
- **Problem:** (1) `distributionGGX_Prefilter` ist toter Code; es wird immer Mip `0` (aus einer `mipLevelCount = 1`-View!) mit nur 64 Samples gesampelt → Fireflies/Ringing bei starker HDR-Sonne. (2) `BuildEnvironmentFromHdrFaces()` skaliert `shIrradiance_` bereits mit `kInvPi`, `EvaluateSphericalHarmonicsL2()` teilt **nochmals** durch `π` (`1/π²`).
- **Auswirkung:** Fleckige Reflexionen auf rauen Metallen; um Faktor `3.14×` zu dunkle Ergebnisse an der öffentlichen SH-Helper-API.
- **Vorschlag:** Mip-Pyramide für Quell-Cubemap + Filtered Importance Sampling (`lod = 0.5 * log2(saSample / saTexel)`, 128–256 Samples auf hohen Mips); SH-`1/π`-Skalierung an genau einer Stelle.

### P-09 · [HOCH] 20-cm-Distanz-Buckets zerstören Batching; `isDoubleSided` fehlt im Sort-Key
- **Ort:** `engine/src/gpu/PipelineRender.cpp:540-557`
- **Problem:** Primär-Sort-Key `floor(distance * 5.0f)` steckt in einer 120-m-Siedlung nahezu jedes Objekt in einen eigenen `20 cm`-Bucket. Zudem fehlen `isDoubleSided` (Pipeline-Switch!) und `vertexBuffer` im Sort-Key.
- **Auswirkung:** Maximaler Pipeline-, BindGroup- und VBO/IBO-Wechsel-Churn pro Frame.
- **Vorschlag:** Grobe Early-Z-Buckets (`4–8 m`, z. B. `floor(distance * 0.125f)`), innerhalb streng sortiert nach `(isDoubleSided, materialIndex, vertexBuffer)`. Alternativ: `DepthPrePass` + reine Material-/Pipeline-Sortierung.

### P-10 · [HOCH] `pbr.wgsl`: 8 unbedingte Textur-Fetches vor `discard`/`Unlit` + 8 Extra-Bump-Taps
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:643-688`
- **Problem:** Alle 8 Materialtexturen werden mittels `textureSampleGrad` (benötigt **kein** Uniform Control Flow!) vor dem Prüfen der `MaterialFlags`, vor `alphaCutoff`-`discard` und vor `Unlit`-Early-Return gesampelt. Fehlt eine Normal-Map, feuert `EnableBumpMapping` bis zu **8 weitere Taps** (4× BaseColor, 4× Occlusion).
- **Auswirkung:** Bis zu 16 Textur-Samples pro Pixel für simple Materialien / verworfene Laub-Cutouts.
- **Vorschlag:** `baseColorTexture` zuerst → sofort `discard`/`Unlit`; alle anderen Maps strikt hinter ihrem `MaterialFlags`-Bit samplen; Bump-Fallback stärker distanz-/LOD-gaten.

### P-11 · [HOCH] Eigener `MaterialUniforms`-Buffer + `BindGroup` pro `MeshPrimitive` statt pro `Material`
- **Ort:** `engine/src/gpu/PipelineScene.cpp:430-500, 594-606`, `engine/src/gpu/PipelineRender.cpp:675-678`
- **Problem:** Multi-Primitive-Meshes mit demselben Material bekommen Dutzende redundante 256-B-UBOs und BindGroups — der Bind-State-Cache in `EncodeDrawRange` verfehlt fast immer.
- **Auswirkung:** BindGroup-Churn, langsamerer Szenen-Load, unnötiges VRAM.
- **Vorschlag:** `gpuUniformBuffer` & `gpuBindGroup` auf `scene::Material` legen (Morph-Deltas ggf. nach `@group(3)` auslagern).

### P-12 · [HOCH] `EncodeGpuMipChain` & `BuildEnvironmentFromHdrFaces` mit synchronen Einzel-Submits pro Textur/Face
- **Ort:** `engine/src/gpu/PipelineEffects.cpp:97`, `engine/src/gpu/PipelineScene.cpp:523-525`, `engine/src/gpu/PipelineIBL.cpp:508-514`
- **Problem:** 30 Texturen lösen 30+ separate `device->Submit(batchEnc)` (inkl. synchronem Vulkan-`waitForFences`) aus; 6 Cubemap-Faces einzeln per `WriteTexture`.
- **Auswirkung:** Spürbare Ladezeiten und Hänger beim Preset-/Szenen-Wechsel.
- **Vorschlag:** Einen gemeinsamen `CommandEncoder` über die gesamte `pendingMipGens`-Schleife ziehen und einmalig submitten.

### P-13 · [MITTEL] `PerDrawUniforms` dupliziert 128+ Byte pass-konstanter Daten pro Draw
- **Ort:** `engine/src/gpu/Uniforms.hpp:55-66`, `engine/src/gpu/DrawHelpers.hpp:41-44`, `PipelineRender.cpp:619-622`
- **Problem:** `viewProj` (64 B), `lightViewProj` (64 B) und `drawParams.y` liegen in jedem Draw-Slot.
- **Auswirkung:** Doppelte CPU-Copy-/Ring-Bandbreite (trotz 256-B-Uniform-Alignment — echte Halbierung erst via Storage-Buffer-Array).
- **Vorschlag:** Pass-Konstanten nach `SceneLightingUniforms`; mittelfristig `DrawData[]` als Storage-Buffer (128 B Stride).

### P-14 · [MITTEL] Per-Frame-Heap-Allokation in `UpdateSceneLightingUniforms` & `castsShadow`-Fallback
- **Ort:** `engine/src/gpu/PipelineRender.cpp:214, 274-285`
- **Problem:** `std::vector<CollectedLight> candidates{};` wird jeden Frame neu allokiert; im Fallback ohne Node werden Point-/Spot-Lichter pauschal auf `(0, 2, 0)` mit `castsShadow = 1.0f` gesetzt.
- **Auswirkung:** Vermeidbare Heap-Allokation + inkonsistenter Fallback.
- **Vorschlag:** Member-Scratch-Vector; `castsShadow` nur für `Directional` setzen.

### P-15 · [MITTEL] Lückenhafter Shader-Hot-Reload & fehlende eingebettete Game-SPIR-Vs
- **Ort:** `engine/src/gpu/Pipeline.cpp:604-640`, `SpriteRenderer.cpp:246`, `EngineCore.cpp:405-425`, `ShaderManager.cpp:300-312, 671`
- **Problem:** `brdf_lut.wgsl` & `ggx_prefilter.wgsl` werden bei `ReloadShaders()` ignoriert (obwohl Erfolg geloggt wird); `SpriteRenderer::ReloadShader()` nutzt kein `validateScope = true`; kein `OnShadersReloaded`-Hook für Game-Shader (`terrain/water/selection_ring.wgsl`); diese 3 Game-Shader fehlen in `kEmbeddedSpirvShaders`; Volltext-Bytevergleich in `LoadAndCompile`.
- **Auswirkung:** Developer-Experience, Vulkan-Parität, Startup-Zeit.
- **Vorschlag:** Fehlende Shader einbinden, `validateScope = true`, `virtual void OnShadersReloaded(...)`, Hash-Vergleich, SPIR-V-Einbettung ergänzen.

### P-16 · [MITTEL] `SpriteRenderer`: Keine Mipmaps, Mid-Frame-`nearestFilter`-Kollision & Gamma-Blend-Fehler
- **Ort:** `engine/src/gpu/SpriteRenderer.cpp:270-275, 441-444, 468-476, 680-720`, `engine/src/gpu/shaders/sprite.wgsl:39`
- **Problem:** 3D-Billboards haben `mipLevelCount = 1` (Flimmern); `textureCache_[tex->id]` überschreibt das `nearestFilter`-Setting für alle Batches desselben Frames; `fs_sprite` wendet `pow(1/2.2)` **vor** Hardware-Alpha-Blend an (Gamma-Raum-Blending → helle/verfärbte Säume); kein Frustum-Culling für 3D-Billboards.
- **Auswirkung:** Aliasing, falsche Partikelränder, unnötiger Overdraw.
- **Vorschlag:** `nearestFilter` in Cache-Key, Mipmaps für 3D-Sprites, exaktes `linearToSrgb`, Frustum-Check.

### P-17 · [MITTEL] Totes `reflectionIntensity` & widersprüchlicher Wind-Contract
- **Ort:** `engine/src/gpu/PipelineHelpers.hpp:94-156`, `Uniforms.hpp:64, 94`, `DrawHelpers.hpp:44`, `PipelineScene.cpp:170-260`
- **Problem:** `MaterialUniforms::reflectionIntensity` wird in `pbr.wgsl` gelesen, aber nie befüllt (immer `1.0f`). `drawParams.zw` wird von `shadow.wgsl` für Wind genutzt, von `PopulatePerDrawMorphAndSkin()` aber auf `0` belassen (`pbr.wgsl` liest stattdessen `sceneLighting.weatherParams.zw`). `PipelineScene` ruft kein `MemoryTracker::TrackTextureAlloc` auf.
- **Auswirkung:** Wartbarkeit, unvollständige VRAM-Telemetrie.
- **Vorschlag:** Einheitliche Wind-Quelle (`SceneGlobals`), `reflectionIntensity` verdrahten oder entfernen, `TrackTextureAlloc` ergänzen.

### P-18 · [MITTEL] `GpuCuller` architektonisch unvollständig (`Dispatch` aus `[BEKANNT]`, kein Indirect-Consumer)
- **Ort:** `engine/src/engine/EngineCore.cpp:228` `[BEKANNT]`, `engine/src/gpu/GpuCuller.cpp:212-265`, `engine/src/gpu/shaders/gpu_cull.wgsl:44-49`
- **Problem:** `indirectArgsBuffer_`, `visibilityStorageBuffer_` und `atomicCounterBuffer_` haben **keinen einzigen Consumer** — dennoch lädt `RebuildSpatialIndex()` (`Z. 389`) bei jedem Topology-Rebuild sämtliche Bounds per `UploadSceneBounds()` hoch.
- **Auswirkung:** Verschwendete CPU-/VRAM-/Upload-Arbeit für ungenutzte Infrastruktur.
- **Vorschlag:** Entweder an `DrawIndexedIndirect` anschließen oder Upload hinter dasselbe Feature-Flag gaten.

### P-19 · [NIEDRIG] Spielspezifischer Talnebel in den generischen Engine-PBR-Shader gehardcodet
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:1006-1008`, `engine/src/gpu/shaders/terrain.wgsl:140`
- **Problem:** `horizonDist - 54.0` und `hazeBase = vec3(0.76, 0.81, 0.74)` sind fest in `pbr.wgsl` und `terrain.wgsl` dupliziert.
- **Auswirkung:** Wartbarkeit / aufgeweichte Engine-Game-Grenze.
- **Vorschlag:** Fog-/Haze-Parameter als Uniforms in `SceneLightingUniforms` verschieben.

---

## 3. Shader & Lichtmodell

Geprüfte Dateien: alle Nicht-RT-Shader unter `engine/src/gpu/shaders/*.wgsl`, `common/*.wgsl`, `engine/web/shaders/{pbr,shadow}.wgsl`, sowie `TerrainPass.cpp` und `WaterPass.cpp`.

### S-01 · [KRITISCH] `tonemapAgX` liefert sRGB-encodierte Werte → doppeltes Gamma (`x^(1/5.28)`)
- **Ort:** `engine/src/gpu/shaders/tonemap.wgsl:75-90, 362`
- **Problem:** Das AgX-Kontrastpolynom (Troy Sobotka / Benjamin Wrensch) liefert bereits sRGB-encodierte Werte (~γ 2.2), gibt diese aber **ohne `pow(..., 2.2)`** zurück — Zeile 362 wendet danach erneut `linearToSrgb(mapped)` an:
  ```wgsl
  let poly = 15.5 * v4 * v2 - 40.14 * v4 * val + 31.96 * v4 - 6.868 * v2 * val + 0.4298 * v2 + 0.1191 * val - 0.00232;
  let invMat = mat3x3<f32>(...);
  return clamp(invMat * poly, vec3<f32>(0.0), vec3<f32>(1.0));
  ```
- **Auswirkung:** Sichtbar — bei `ToneMapOperator::AgX` (v0.4-Standard in `MedievalApp`!) wird das gesamte Bild massiv flau, milchig und überhellt.
- **Vorschlag:**
  ```wgsl
  let outLin = max(invMat * poly, vec3<f32>(0.0));
  return clamp(pow(outLin, vec3<f32>(2.2)), vec3<f32>(0.0), vec3<f32>(1.0));
  ```
  (Optional: AgX *Punchy*-Look mit `pow`/`saturation` im Look-Schritt vor `pow(2.2)`.)

### S-02 · [KRITISCH] Doppelte `fresnel23`-Addition in `evalIridescence` (`KHR_materials_iridescence`)
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:313-329`, `engine/src/gpu/PipelineHelpers.hpp:129`
- **Problem:** `let C0 = vec3<f32>(R12) + fresnel23;` zählt `fresnel23` sowohl ungedämpft in `C0` als auch erneut (über `T121²`) in `S0`. Außerdem wird nur `iridescenceThicknessMaximum` hochgeladen (`thicknessTexture` & `minimum` fehlen).
- **Auswirkung:** Dielektrische dünne Schichten sind fast 2× zu hell, metallische Irideszenz clippt gegen `1.0`.
- **Vorschlag:** `let C0 = vec3<f32>(R12);` (`I = R12 + S0`) nach Belcour & Barla (2017); `iridescenceThickness`-Parameter vollständig verdrahten.

### S-03 · [HOCH] Terrain-Shader vom Lichtmodell, Tageszyklus & Punktlichtern entkoppelt + sRGB-Mip-Bug
- **Ort:** `engine/src/gpu/shaders/terrain.wgsl:73-78, 91-97, 126-131`, `game/src/render/TerrainPass.cpp:38, 58`, `engine/src/gpu/PipelineEffects.cpp:154-160`
- **Problem:**
  - `terrain.wgsl` nutzt hartcodiertes Tageslicht ohne `SceneLightingUniforms` — nachts bleibt der Boden taghell, Laternen/Feuer werfen **null Licht** auf das Gelände, `puddleMask` addiert unverschattetes Blau.
  - `floor(in.worldPos.xz * 2.0)` erzeugt bei Pfützen ein **50×50-cm-Schachbrettmuster**.
  - `dpdx(lum) - dpdy(lum)` (Z. 96-97) ist **view-space-abhängig** und kippt beim Kamera-Orbit.
  - Triplanar-Taps `rX`/`rZ` laufen auch auf 95 % flachem Gras unbedingt (2 verschwendete aniso Fetches/px).
  - **`TerrainPass.cpp:38, 58`:** Lädt Texturen als `RGBA8UnormSrgb`, erzeugt Mips aber via `GenerateNextMipLevel(..., false)`, das **rohe sRGB-Bytes** linear mittelt → systematisch zu dunkles Fern-Terrain!
- **Auswirkung:** Sichtbarer Tageszeit-/Atmosphärenbruch, Pfützen-Schachbrett, abgedunkelte Fern-Texturen, Bandbreite.
- **Vorschlag:** `SceneLightingUniforms` an Terrain binden (SH + Sonne + Punktlichter), FBM-Pfützen, Triplanar hinter `if (w.a > 0.01 && in.worldNormal.y < 0.92)` gaten, Mips in Linear-Space oder via `mipgen.wgsl` erzeugen.

### S-04 · [HOCH] Transmission/Glas unterdrückt 96 % des direkten & IBL-Speculars
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:996-1000`
- **Problem:** `finalColor = mix(directLighting + ambientSpecular, transmittedColor, transMix) + emissive;` mischt bei `transFactor = 1` und `fresnel = 0.04` **96 % aller Glanzlichter und Reflexionen weg**. Der Kommentar verspricht chromatische Dispersion, es erfolgt aber nur 1 RGB-Tap.
- **Auswirkung:** Glas wirkt stumpf und plastisch.
- **Vorschlag:** Nur den *diffusen* Anteil ersetzen: `mix(diffuseDirect + ambientDiffuse, transmittedColor, transFactor) * (1.0 - fresnelGlass) + specularDirect + ambientSpecular + emissive`.

### S-05 · [HOCH] IBL-Energieerhaltung: fehlendes Multiscatter & fehlerhaftes Clearcoat-IBL
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:928-950`
- **Problem:** `F_ibl = fresnelSchlickRoughness(...)` kombiniert mit Split-Sum-LUT ohne Multiscatter-Kompensation (`Ems = 1 - (brdf.x + brdf.y)`) → zu dunkle raue Metalle. Clearcoat-IBL dämpft `ambientDiffuse` **nicht**, nutzt `geomN` statt Clearcoat-Normale und ignoriert `ao` komplett (leuchtender Klarlack in tiefen Ritzen).
- **Auswirkung:** Unphysikalische Metalle & überhellter Klarlack in Schattenfugen.
- **Vorschlag:** Fdez-Aguera (2019) Split-Sum + Multiscatter (`FssEss`, `Ems`, `Favg`); Clearcoat-IBL mit `ao` multiplizieren und `ambientDiffuse` dämpfen.

### S-06 · [HOCH] Shadow `normalOffset` 6,5× kleiner als 1 Shadow-Texel & hardcoded `1/2048`
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:231-244, 247`, `engine/src/gpu/shaders/terrain.wgsl:104, 112`
- **Problem:** `pbr.wgsl` berechnet max. `0.006 m` `normalOffset` bei `0.039 m` Texelgröße (`focusRadius = 40 m`, `2048²`) — `terrain.wgsl` nutzt hingegen `0.035..0.12 m` (**bis zu 20× Unterschied**!). Beide hardcoden `1.0 / 2048.0`. `[BEKANNT]` `pbr.wgsl:244` springt bei `lodLevel >= 2u` hart von 12-Tap auf 1-Tap.
- **Auswirkung:** Shadow-Acne an Wänden/Dächern, sichtbarer Kontakt-Versatz zwischen Terrain und Gebäuden.
- **Vorschlag:** `texelWorld` über Uniforms vereinheitlichen, `normalOffset = 1.0..2.0 * texelWorld * (1 - NdotL)` in beiden Shadern, `textureDimensions(shadowMap, 0)`, weicher 4-Tap-Übergang ab `lodLevel >= 2`.

### S-07 · [HOCH] GTAO ist kein echtes Horizon-GTAO, dunkelt Direct/Emissive ab & Blur hat 1-px-Versatz
- **Ort:** `engine/src/gpu/shaders/gtao.wgsl:71-110`, `gtao_blur.wgsl:30-31`, `tonemap.wgsl:188-192`
- **Problem:** (1) `gtao.wgsl` summiert 12 Alchemy-Taps linear statt echtem 2-Horizont-Integral (`acos` + `cos`); `viewDir` tot, `maxRange` ignoriert. (2) `gtao_blur.wgsl` lädt `centerAoCoord * 2` statt `2 * centerAoCoord + 1` → 1-px-Diagonalversatz. (3) `tonemap.wgsl:191` multipliziert AO pauschal auf **alle** HDR-Beleuchtung inkl. Sonne, Specular und Emissive (Laternen/Glühwürmchen!). *(Hinweis: `[BEKANNT]` 5×5→3×3 ist im Arbeitsbaum bereits umgesetzt.)*
- **Auswirkung:** Over-Darkening ebener Ecken, gedämpfte Lichtquellen/Glühwürmchen, leichtes Silhouette-Bleeding.
- **Vorschlag:** AO im Beleuchtungspass nur auf Ambient-Diffuse/Specular anwenden (statt Post-HDR); `+ vec2(1,1)`-Alignment prüfen; mittelfristig echtes Jimenez-2016-GTAO.

### S-08 · [HOCH] Massive Bugs & Divergenzen in `engine/web/shaders/pbr.wgsl`
- **Ort:** `engine/web/shaders/pbr.wgsl:170-211, 324-328, 400-427, 657, 691, 734, 792, 808, 926, 975-976`
- **Problem:** Manuelles `srgbToLinear` (Risiko auf Doppel-Linearisierung), `getTBN` nutzt untransformierte `rawDuv1/2`, fehlendes `detSign` auf `tangent.w` (invertierte Bitangente bei negativer Skalierung), `bumpScale` fälschlich auf Normal-Maps, Shadow ohne Edge-Fade, fehlende BRDF-LUT/SH/Punktlichter/Extensions/Wind.
- **Auswirkung:** Komplett divergierende Bildwirkung & konkrete Normal-Map-/Gamma-Bugs im Web-Build.
- **Vorschlag:** Auf gemeinsames WGSL-Include-Core vereinheitlichen; die 4 konkreten Bugs sofort fixen.

### S-09 · [HOCH] `bloom.wgsl`: Unnormierte additive 5-Mip-Summe & fehlende NaN-Sanitisierung ab Mip 1
- **Ort:** `engine/src/gpu/shaders/bloom.wgsl:73-115`, `PostProcessPassTargets.cpp:89`
- **Problem:** `BlendState::Additive()` summiert alle 5 Mips mit Gewicht `1.0` (bis zu **5× Energieverstärkung**, auflösungsabhängig!). Ab Mip 1 fehlt jede `isFinite`-Prüfung → ein NaN/Inf verseucht das ganze Bild. Mip 0's Karis-Weighting drückt kleine helle 1-px-Glühwürmchen stark weg; `radius` bis `2.5` erzeugt Grid-Halos.
- **Auswirkung:** Überstrahlter/auflösungsabhängiger Bloom, NaN-Propagation, unterdrückte Funken.
- **Vorschlag:** Upsample normieren (Dual-Kawase oder `mix(prev, up, scatter)`), `isFinite`-Clamp in allen Mips, `filterRadius <= 1.25`.

### S-10 · [MITTEL] `water.wgsl`: Unphysikalische Normalen, fehlender Tageszyklus/Nebel & harter Ufer-Alpha-Floor
- **Ort:** `engine/src/gpu/shaders/water.wgsl:52-57, 74, 83-85, 105-106` *(Tiefe/Refraktion: `[BEKANNT]` in `plan/13`)*
- **Problem:** Unabhängige `cos`/`sin`-Addition statt echter partieller Ableitungen `(-dh/dx, 1, -dh/dz)`; keine Tageszeit-/Nebel-/`envRotation`-Kopplung (Wasser leuchtet nachts!); Caustics ignorieren Sonne/Schatten; `clamp(..., 0.35, 0.94)` nach `discard` erzeugt harte Ufernaht.
- **Auswirkung:** Unruhige Reflexe, nächtliches Leuchten, harte Uferkante.
- **Vorschlag:** Analytische Dual-Layer-Wellenableitung, `SceneLightingUniforms` + Nebel einbinden, weicher `smoothstep(0.005, 0.08, bedDepth)`-Alpha-Fade.

### S-11 · [MITTEL] POM in untransformiertem `in.uv`-Raum & Procedural-Bump auf Mip-0-Texelgröße
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:624, 672-678`
- **Problem:** `parallaxOcclusionMapping` ignoriert `uvTransform`-Tiling/Rotation (bei `8×8` Tiling 8× zu tief!); Procedural-Bump nutzt `textureDimensions(baseColorTexture, 0)` auch wenn nur `occlusionTexture` aktiv ist.
- **Auswirkung:** Verzerrte POM-Tiefe bei getilten/rotierten Texturen, Fern-Flimmern bei Bump.
- **Vorschlag:** `P` durch `uvScale` teilen + invers rotieren; passende Texturdimension & Mip-aware-Scale verwenden.

### S-12 · [MITTEL] Sheen-BRDF nutzt `sheenRoughness` statt `alpha = roughness²` & `pow(0, y)`
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:415-421`
- **Problem:** Laut `KHR_materials_sheen` gilt `alpha = max(r², 1e-6)`. `pow(0.0, y)` bei `NdotH == 1` ist in WGSL teils undefiniert; Base-Layer-Energie-Dämpfung & Sheen-IBL fehlen.
- **Auswirkung:** Zu breiter Stoffglanz, potenzielles NaN.
- **Vorschlag:** `alpha = max(r*r, 1e-4)`, `sin2 = max(..., 1e-6)`, `(1 - max3(sheenColor) * sheenE)` für Basis-BRDF.

### S-13 · [MITTEL] Anisotropie-Sprung bei `anisoStrength = 0.001`
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:392-398`
- **Problem:** `let ay = clamp(r2, 0.02, 1.0);` springt bei `roughness = 0.04` (`r2 = 0.0016`) abrupt um **12,5×**.
- **Auswirkung:** Plötzliches Aufweichen des Highlights.
- **Vorschlag:** Floor auf `0.001` statt `0.02`, sauber nach `KHR_materials_anisotropy`.

### S-14 · [MITTEL] Multi-Bounce-AO nutzt nur den Rotkanal `diffuseColor.r`
- **Ort:** `engine/src/gpu/shaders/pbr.wgsl:802`
- **Problem:** `ao = mix(ao, ao * (diffuseColor.r * (1.0 - ao) + 1.0), 0.2);` ignoriert Grün & Blau komplett.
- **Auswirkung:** Verfälschtes Bounce-AO auf Laub, Gras und blauen Stoffen.
- **Vorschlag:** RGB-Polynom nach Jimenez et al. (2016) (`vec3<f32> multiBounceAO(ao, albedo)`).

### S-15 · [MITTEL] `weather.wgsl`: `normalize(v + 1e-4)`-Bug, 128 Noise-Hashes/px & klebender Niederschlag
- **Ort:** `engine/src/gpu/shaders/weather.wgsl:26, 42-86, 108-120, 162, 181-190`
- **Problem:** `normalize(fuv - center + 1e-4)` verschiebt die Singularität; `calculateSmokePlumes` ruft `fbm3D` 4×/px (**128 `sin()`-Hashes pro Fragment**!); Regen/Schnee werden nur am Oberflächen-Trefferpunkt ausgewertet (verschwinden vor Himmel).
- **Auswirkung:** Extremer ALU-Einbruch bei Fog/Smoke, falscher Regen.
- **Vorschlag:** `safeNormalize`; Fog/Smoke als Half-Res Post-Pass; Regen/Schnee als echte Partikel/Sheets.

### S-16 · [MITTEL] `outline_comp.wgsl` mit bis zu 81 `textureLoad`s/px
- **Ort:** `engine/src/gpu/shaders/outline_comp.wgsl:37-46`
- **Problem:** Vollbild-`(2r+1)²`-Schleife (bis `9×9 = 81` Loads/px bei `widthPx = 4.0`).
- **Auswirkung:** Performance-Overhead bei aktivem Auswahl-Umriss.
- **Vorschlag:** Separabler 2-Pass-Filter oder Scissor/Tile-Early-Out um die ausgewählte AABB.

### S-17 · [MITTEL] `tonemap.wgsl`: Chromatic Aberration vor DoF/Tonemap & tote `flareParams`
- **Ort:** `engine/src/gpu/shaders/tonemap.wgsl:164-166, 333`, `PostProcessPass.hpp:31`
- **Problem:** Chromatic Aberration läuft auf rohem HDR vor DoF/Tonemap (einzelne Fireflies erzeugen riesige rote/blaue Säume). `flareParams.yz` (`haloRadius`, `chromaticDispersal`) werden nie gelesen.
- **Auswirkung:** Farbsaum-Artefakte & tote Parameter.
- **Vorschlag:** CA in LDR nach dem Tonemapping anwenden; `flareParams.yz` verdrahten oder entfernen.

### S-18 · [NIEDRIG] `selection_ring.wgsl` ohne `fwidth`-AA & `sprite.wgsl` mit `pow(1/2.2)`
- **Ort:** `engine/src/gpu/shaders/selection_ring.wgsl:34-42`, `engine/src/gpu/shaders/sprite.wgsl:40-41`
- **Problem:** Fixes `smoothstep` flimmert bei weiter Kamera; `* 1.4 * pulse` löst Bloom-Halo aus; `pow(1/2.2)` weicht von exaktem sRGB ab.
- **Auswirkung:** Leichtes Aliasing / ungenaue Farbwerte.
- **Vorschlag:** `max(fwidth(r), 0.005)` und exaktes `linearToSrgb`.

### S-19 · [NIEDRIG] `skybox.wgsl`: statische Wolken & blockige Pixel-Sterne
- **Ort:** `engine/src/gpu/shaders/skybox.wgsl:112-137`
- **Problem:** Kein Zeit-Offset in `cloudProj`; binäre `starH > 0.9965` auf `floor(rotDir * 240)` erzeugt bei Kameradrehung quadratisch springende Sterne.
- **Auswirkung:** Sichtbar.
- **Vorschlag:** `timeSec` im `SkyboxUniforms` ergänzen; Sterne als geglättete Punkt-Distanzen im 3D-Cell-Space rendern.

### S-20 · [NIEDRIG] Uniform-Doku-Drift & hartcodierte Magic-Bitmasks in Shadern
- **Ort:** `engine/src/gpu/Uniforms.hpp:77-78, 101, 124`, `Skybox.hpp:22`, `pbr.wgsl:6, 17, 20, 146, 824, 837`, `shadow.wgsl:51`
- **Problem:** Veraltete Feld-Kommentare; Flag-Bits (`67108864u`, `262144u`, `16777216u`) als rohe Zahlen dupliziert; `SceneLightingUniforms` nicht in `common/uniforms.wgsl` geteilt.
- **Auswirkung:** Wartbarkeit / Risiko bei zukünftigen Shader-Änderungen.
- **Vorschlag:** Benannte `const FLAG_* : u32` und gemeinsame Structs nach `common/uniforms.wgsl`.

---

## 4. Post-Process, Schatten & Raytracing

Geprüfte Dateien: `engine/src/gpu/ShadowPass.*`, `PostProcessPass*.{hpp,cpp}`, `PostProcessHelpers.hpp`, `RayTracing*.{hpp,cpp}`, `rt_*.wgsl`, `common/rt_*.wgsl`, `engine/web/shaders/shadow.wgsl`.

### PP-01 · [KRITISCH] `ShadowPass::Render`: Wind-Cache-Early-Out fehlt der `windStrength`-Guard `[BEKANNT]`
- **Ort:** `engine/src/gpu/ShadowPass.cpp:283-286`
- **Problem:** `const bool windAnimating{std::abs(windTimeSec - lastWindTime_) > 0.016f};` prüft **nicht**, ob `std::abs(windStrength) > 1e-4f` ist! Selbst bei windstiller Szene wird die komplette `2048²`-Shadow-Map bei >60 Hz jeden Frame neu gezeichnet; `lastWindStrength_` fehlt komplett.
- **Auswirkung:** Permanenter unnötiger Full-Shadow-Pass bei Windstärke `0`.
- **Vorschlag:** `lastWindStrength_` cachen + `windChanged || (abs(windStrength) > 1e-4f && abs(windTimeSec - lastWindTime_) > 0.016f)`.

### PP-02 · [KRITISCH] `PostProcessPass`: Fehlende/veraltete Linear-Depth für SSR, God Rays & RT-AO `[BEKANNT]` (neues Detail)
- **Ort:** `engine/src/gpu/PostProcessPassRender.cpp:121-124, 304-310`, `tonemap.wgsl:146, 196, 288`, `EngineCore.cpp:196`
- **Problem:** `needsLinearDepth` (`{(enableSsao_ && !externalAoView_) || enableDof_}`) vergisst `enableSsr_` und `enableGodRays_`. Im FXAA-Pfad (`Z. 304-310`) fehlt die `preparedDepthThisFrame_`-Prüfung → **stale bzw. uninitialisierte Tiefe nach Resize**! Im Path-Tracing-Pfad (`depthReadView == nullptr`) liefert `fallbackDepthView_` (`1e6`) für jedes Pixel „Himmel“ → God Rays scheinen durch Wände.
- **Auswirkung:** Kaputte SSR, durch Wände scheinende God Rays, Tiefen-Ghosting mit FXAA.
- **Vorschlag:** `needsLinearDepth` um `(enableSsr_ && !suppressSsr_) || enableGodRays_` erweitern, `preparedDepthThisFrame_` im FXAA-Pfad prüfen, God Rays ohne Tiefenpuffer deaktivieren.

### PP-03 · [KRITISCH] `RayTracingPass` + `rt_shadows.wgsl` + `pbr.wgsl`: Inkonsistente Punktlicht-Zuordnung
- **Ort:** `engine/src/gpu/RayTracingPass.cpp:74-103`, `rt_shadows.wgsl:67-99`, `pbr.wgsl:899-905`
- **Problem:** `PopulateUniformTemplate` packt die **ersten 4 Lichter in Baum-Reihenfolge** (inkl. Directional!) in `lightsPos[0..3]` — `pbr.wgsl` indexiert `rtPunctualShadows.g/.b/.a` jedoch über `li = 0..2` aus dem **frustum-gecullten, distanzsortierten `lights[32]`-Array**!
- **Auswirkung:** Falsche/flimmernde Punktlicht-Schatten im RT-Modus; verschwendeter Schattenkanal für Directional.
- **Vorschlag:** Dieselbe frustum-gecullte & distanzsortierte Lichtliste zwischen `PipelineRender.cpp` und `RayTracingPass.cpp` teilen; Directional aus den 3 Punktlicht-Slots ausschließen.

### PP-04 · [KRITISCH] `rt_composite.wgsl`: Additive RT-Reflexionen ohne IBL-Ersatz & ohne bilaterales Upsampling
- **Ort:** `engine/src/gpu/RayTracingPassPipelines.cpp:307-319`, `rt_composite.wgsl:26-35`
- **Problem:** `BlendFactor::One, One` addiert ungefilterte Half-Res-RT-Reflexionen über die bereits gerenderte GGX-IBL-Spekularität → **doppelte spekulare Energie** & Ausbluten an Silhouetten.
- **Auswirkung:** Überbelichtete, ausgefranste Reflexionen.
- **Vorschlag:** Im `pbr.wgsl`-Pass bei `UseRtReflections` IBL-Specular entsprechend `rtWeight` ausblenden; 2×2-bilaterales Depth/Normal-Upsampling ergänzen.

### PP-05 · [KRITISCH] `rt_denoise.wgsl` + `rt_denoise_hdr.wgsl`: Nicht-lineare NDC-Tiefe & keine Disocclusion-Prüfung
- **Ort:** `engine/src/gpu/shaders/rt_denoise.wgsl:55-76, 101, 119, 164-166`, `rt_denoise_hdr.wgsl:55-78, 131`
- **Problem:** (1) `exp(-abs(centerDepth - sDepth) * 450.0)` nutzt **nicht-lineare NDC-Tiefe** (nah: reines Rauschen; fern: verschmiert über 10-m-Kanten!). (2) `cs_temporal_8/16` ohne Depth-/Normal-Disocclusion und ohne Motion-Vectors. (3) `cs_temporal_16` reprojiziert Oberflächenpunkt statt virtuellem Reflexions-Hitpoint. (4) `cs_atrous_8` nutzt nur `dx, dy ∈ {-1..1}` → Kernel-Element `2` (`1/6`) tot (3×3 statt 5×5 À-Trous).
- **Auswirkung:** Rauschen nah, Schmier-Halos fern, Ghosting bei Bewegung.
- **Vorschlag:** Lineare View-Z mit relativem Tiefengewicht, Prev-Depth/Normal-Disocclusion, virtuelle Hit-Distanz für Reflexionen, echtes 5×5-À-Trous (+ optional Variance-Guided SVGF).

### PP-06 · [KRITISCH] `RayTracingPass::ExecutePathTrace`: Endlose Wiederholung von Sample #4096
- **Ort:** `engine/src/gpu/RayTracingPass.cpp:509-511`, `common/rt_pathtrace_core.wgsl:78, 237-241`
- **Problem:** `if (pathSampleIndex_ < 4096u) { ++pathSampleIndex_; }` friert `sampleIdx` bei `4096` ein — jeder weitere Frame zieht **denselben RNG-Seed & dasselbe Sample** und akkumuliert es endlos weiter.
- **Auswirkung:** Sample-Bias, FP32-Präzisionsverlust, 100 % sinnlose GPU-Last im Standbild.
- **Vorschlag:** Bei `pathSampleIndex_ >= kMaxPathSamples` `Pass_RT_PathTrace` überspringen und nur `Pass_RT_PathTracePresent` ausführen.

### PP-07 · [KRITISCH] `rt_pathtrace_core.wgsl` + `rt_traversal.wgsl`: Falsche Glas-Refraktion & BSDF-Energieverletzung
- **Ort:** `common/rt_traversal.wgsl:235-238`, `common/rt_pathtrace_core.wgsl:181-190, 215-218`
- **Problem:** Kein `frontFace`-Flag → beim Austritt aus Glas wird `1/ior` statt `ior` gebrochen; dielektrische Reflexion wird fälschlich mit `baseCol` eingefärbt; Diffus-Zweig vergisst `(1.0 - F_est)`.
- **Auswirkung:** Falsche Glasbrechung, gefärbte Reflexionen, zu helle Ränder im Path-Tracer.
- **Vorschlag:** `bool frontFace` in `RtHit`, `eta = select(ior, 1.0/ior, hit.frontFace)`, achromatische Glas-Reflexion, `(1 - F_est)` im Diffus-Zweig.

### PP-08 · [HOCH] `RayTracingScene`: BindGroup-Churn (128-Slot-Array), In-Place-Overwrite & fehlendes TLAS-Refit
- **Ort:** `engine/src/gpu/RayTracingScene.cpp:23-45, 352-361, 387-452`, `RayTracingSceneBvh.cpp:336-420`
- **Problem:** Jede `transformVersion_`-Erhöhung baut den kompletten TLAS per `O(N log N)` neu, überschreibt Buffer an Offset 0 (Race bei Frames-in-Flight!), zerstört/erstellt `sceneBindGroup_` **und** die 128-Slot-Bindless-`BindGroup`. Skelette bleiben in Bind-Pose; Texturen >127 werden still auf Weiß gemappt.
- **Auswirkung:** CPU-Spikes, Driver-BindGroup-Churn, gefrorene Animationen im RT.
- **Vorschlag:** Member-Scratch-Vektoren, Per-Frame-Ringbuffer, Bindless-Rebuild nur bei Textur-Generation-Wechsel, schnelles TLAS-Refit statt Rebuild.

### PP-09 · [HOCH] `RayTracingSceneBvh.cpp`: SAH prüft nie Leaf-Abbruch & doppelte CPU-Datenhaltung
- **Ort:** `engine/src/gpu/RayTracingSceneBvh.cpp:104-146`, `RayTracingScene.hpp:220-226`
- **Problem:** `PartitionSahOrMedian` prüft nie `split.cost < count` → tiefe, aufgeblähte BVHs bei überlappendem Laub/Gras. `vertices_`, `indices_`, `blasNodes_` verbleiben dauerhaft im RAM nach GPU-Upload.
- **Auswirkung:** Schlechtere Traversal-Rate & doppelter Geometrie-Speicher.
- **Vorschlag:** Leaf-Abbruch bei `split.cost >= count`; optionales `retainCpuData`-Flag (Default `false` im Release-Spiel).

### PP-10 · [HOCH] `RayTracingPassTargets.cpp`: `pathAccumBuffer_` immer allokiert & halbschwarzer Bild-Clamp
- **Ort:** `engine/src/gpu/RayTracingPassTargets.cpp:128-149`
- **Problem:** `15–33+ MiB` großer `pathAccumBuffer_` wird auch bei `pathTracing == false` belegt; bei Überschreiten von `maxStorageBufferBindingSize` bleiben untere Bildzeilen schwarz; `MemoryTracker` verbucht volle Größe auch bei fehlgeschlagenen `CreateTex2D`.
- **Auswirkung:** Unnötiges VRAM im Hybrid-Modus, falsche Telemetrie.
- **Vorschlag:** Lazy-Allokation (oder `RGBA32Float`-Texture2D statt SSBO), exaktes VRAM-Tracking.

### PP-11 · [HOCH] `ShadowPass.cpp`: 3D-Kugel-Culling statt Licht-Frustum & fehlende Kaskaden (CSM)
- **Ort:** `engine/src/gpu/ShadowPass.cpp:236-249, 298-311, 352-354`
- **Problem:** `glm::distance(focusCenter_, wb.Center()) > focusRadius_ + rad + 10.0f` wirft hohe Bäume/Türme zwischen Sonne und Kamera weg, obwohl ihr Schatten im Bild landet! Feste Tiefe `-70..+80` ignoriert `sceneBounds`; `lightEye` im Quadtree-Query weicht von `ComputeFocusedLightMatrix` ab. Nur 1 einzelne `2048²`-Map.
- **Auswirkung:** Abgeschnittene lange Schatten bei tiefem Sonnenstand, Zielkonflikt Schärfe vs. Reichweite.
- **Vorschlag:** Lichtraum-XY-Culling mit offenem Z-Korridor zur Sonne; mittelfristig 2–3-Kaskaden-CSM.

### PP-12 · [HOCH] `ShadowPass.cpp`: Eine `CullMode::None`-Pipeline mit FS, unsortiert & leerer Clear bei Ring-Fehler
- **Ort:** `engine/src/gpu/ShadowPass.cpp:382-446, 471-497`
- **Problem:** Alle Draws nutzen FS + `CullMode::None` (2× Overdraw bei geschlossenen Meshes); `drawItemsScratch_` ist unsortiert (Bind-State-Cache wirkungslos); `depthBias = 2` bei `Depth32Float` ist fast wirkungslos (`~2.4e-7`); schlägt `perDrawRing_.Upload()` fehl, löscht `LoadOp::Clear` die bisher gültige Shadow-Map trotzdem!
- **Auswirkung:** Performance-Overhead, Risiko auf gelöschte Shadow-Map bei Ring-Exhaustion.
- **Vorschlag:** Trennen in `shadowOpaquePipeline_` (kein FS, Back/Front-Cull) & `shadowAlphaPipeline_`; sortieren nach `(pipe, mat, vb, skin)`; bei Upload-Fehler früh `return` vor `BeginRenderPass`.

### PP-13 · [HOCH] `tonemap.wgsl`: SSR ohne Roughness-Maske (spiegelt Gras/Ziegel) & kein echtes Hi-Z
- **Ort:** `engine/src/gpu/shaders/tonemap.wgsl:196-274`
- **Problem:** Trotz Kommentar „Hi-Z“ nur 14 lineare Steps + 3 Binary-Refinements ohne Roughness-/Metallic-Buffer → Gras, Erde, Putz & Strohdächer erhalten additive Spiegelungen auf flachen Winkeln.
- **Auswirkung:** Plastikartiger Glanz & bis zu ~22 Extra-Taps/px.
- **Vorschlag:** An Roughness-/Normal-G-Buffer koppeln (`roughness < 0.4`) oder im RTS-Außenlevel standardmäßig `enableSsr_ = false`.

### PP-14 · [HOCH] `rt_ao.wgsl` + `rt_traversal.wgsl`: Ohne Child-AABB-Culling & ohne Alpha-Test
- **Ort:** `rt_ao.wgsl:52`, `common/rt_traversal.wgsl:112, 307, 384-398`
- **Problem:** `rt_ao.wgsl` nutzt volles `rtTraceClosest` nur für `hit.t`; `rtTraceAnyHit` pusht beide Kinder ungeprüft; fehlender Alpha-Test erzeugt rechteckige Laubschatten; `4096`-Step-Limit bricht still ab (Light Leaks).
- **Auswirkung:** Langsame RT-Shadows/AO, blockige Laubschatten.
- **Vorschlag:** Child-AABB-Check + Near-Far-Sort vor Push, schlankes `rtTraceDistance()`, optionales Bindless-Alpha-Test.

### PP-15 · [HOCH] `rt_gbuffer.wgsl` + `RayTracingPass.cpp`: Ohne Wind & LODs, unbedingte Textur-Samples
- **Ort:** `rt_gbuffer.wgsl:80-104, 126-128`, `RayTracingPass.cpp:200-270`
- **Problem:** Kein Wind-Displacement (`windStrength = 0.0f` übergeben), fest `GetLodSlice(0)`, fehlendes `IsZeroScale()`-Filter, unsortierte Draws, 3 unbedingte `textureSampleGrad`-Calls.
- **Auswirkung:** Geister-Halos an wehendem Laub im RT-Modus, LOD-Mismatch, verschwendete Bandbreite.
- **Vorschlag:** Gemeinsames `common/wind.wgsl`, Flag-Gating, LOD-Sync, Draw-Sortierung.

### PP-16 · [HOCH] `tonemap.wgsl` + `fxaa.wgsl`: Film Grain & Dither laufen *vor* FXAA
- **Ort:** `tonemap.wgsl:356-367`, `fxaa.wgsl:57-60`
- **Problem:** Rauschen/Dither in `ldrSceneTex_` überschreitet FXAA's `edgeThresholdMin = 0.0312` → FXAA sucht auf flachen Flächen nach Kanten und matscht Grain/Dither breit.
- **Auswirkung:** Deutlich höhere FXAA-Kosten & matschiges Bild.
- **Vorschlag:** Film Grain & Dither nach `fxaa.wgsl` verschieben (nur in `tonemap.wgsl` wenn `enableFxaa_ == false`).

### PP-17 · [HOCH] `auto_exposure.wgsl` sampelt nur 64 Einzelpixel über den gesamten Bildschirm
- **Ort:** `auto_exposure.wgsl:14-24`, `PostProcessPassRender.cpp:283`
- **Problem:** `(1, 1, 1)` Workgroup (8×8 Threads) mit je 1 Point-`textureLoad` auf Mip 0 → bei 1080p nur **0,003 %** aller Pixel!
- **Auswirkung:** Helligkeits-Pumpen/-Flackern sobald ein Sample auf Sonne/Laterne fällt.
- **Vorschlag:** Tiefes Bloom-Mip einlesen oder echtes 64-Bin-Luminanz-Histogramm (5–95 % Perzentil-Clamp).

### PP-18 · [MITTEL/NIEDRIG] Sammelbefunde Post-Process & RT
- **`PostProcessPass::MoveFrom` (`PostProcessPass.cpp:176-184`):** Vergisst `bloomSoftKnee_` & `bloomScatter_` beim Move.
- **Untracked VRAM & `RGBA8` statt `R8` (`PostProcessPassTargets.cpp:144-174`):** `linearDepthTex_`, `gtao*`, `ldrSceneTex_`, `bloomTex_` fehlen im `MemoryTracker`; `gtao*` nutzt `RGBA8` statt `R8Unorm` (**4× unnötige Bandbreite**).
- **`depth_linearize.wgsl:30-35`:** MSAA-Auflösung nimmt nur Sample `0`; `rawDepth >= 0.99995` schneidet bereits ab **~400 m** fälschlich als Himmel ab!
- **`tonemap.wgsl:178`:** Ruft `loadLinearDepth(tapUv)` im DoF-Loop 2× pro Tap (24 statt 12 Loads).
- **`RayTracingPass::PollGpuTimestamps` (`RayTracingPass.cpp:542-565`):** Liest `timestampHasPrePass_`/`PostPass_` erst Frames später im Callback statt per Value-Capture.
- **`rt_denoise.wgsl:164`:** Ungeschütztes `normalize(...)` in `cs_upsample_8`.
- **`rt_reflections_core.wgsl:82-86, 133-152`:** `u2 * 0.85`-Bias, keine Schatten-Rays für Punktlichter an sekundären Treffern.
- **`rt_*_bindless.wgsl:10`:** Ignorieren `texIndices.y/z` (MetallicRoughness/Normal), immer Mip `0.0`.
- **`prevViewProj_` (`RayTracingPass.cpp:42-48, 460`):** Bleibt bei Early-Return stehen → dauerhafter Smear.
- **`engine/web/shaders/shadow.wgsl`:** Veraltetes 3-Group-Layout ohne Wind/Morph/Instancing.

---

## 5. Core Engine

Geprüfte Dateien: `engine/src/core/**`, `engine/src/engine/**`, `engine/src/scene/**`, `engine/src/audio/SoundEngine.*`.

### C-01 · [KRITISCH] Umgekehrtes Pitch-Vorzeichen zwischen `Orbit`, `Fly` und `SetPositionAndTarget`
- **Ort:** `engine/src/core/Camera.cpp:177, 194, 207, 211`
- **Problem:** Im `Orbit`-Modus gilt `forward.y = -sin(pitch_)`, im `Fly`-Modus `forward.y = +sin(pitch_)`. `SetPositionAndTarget` (`Z. 177`) berechnet `pitch_` nach `Fly`-Konvention.
- **Auswirkung:** `ToggleMode()` kippt die Blickrichtung sofort über den Horizont; `SetPositionAndTarget({0,10,10},{0,0,0})` im Orbit-Modus teleportiert die Kamera auf `y = -10` (unter den Boden).
- **Vorschlag:** Einheitliche Vorzeichen-Konvention über alle Modi (bzw. Umrechnung `pitch_ = -pitch_` in `SetMode`).

### C-02 · [KRITISCH] `OcclusionBuffer::RasterizeOccluder` behandelt Laub/Instanzen/Glas als massive Wände
- **Ort:** `engine/src/scene/Quadtree.cpp:248-281, 359-360`
- **Problem:**
  ```cpp
  if (ndcArea > 0.035f) {
      occlusionBuf->RasterizeOccluder(itemNdcMin, itemNdcMax, itemMaxZ);
  }
  ```
  Jedes Item ohne Prüfung auf `AlphaMode::Opaque`, `instanceTransforms.empty()`, `IsZeroScale()` oder Geometrie-Solidität wird als solide Wand gerastert!
- **Auswirkung:** Eine einzige instanzierte Wald-Node spannt eine Riesen-AABB über das Tal und **cullt das gesamte Dorf dahinter weg**. Laubkronen, Zäune und Glas verdecken Gebäude/NPCs.
- **Vorschlag:** Nur explizit markierte (`bool isOccluder`), statische, nicht-instanzierte, opake Groß-Occluder rastern (langfristig: GPU-Hi-Z).

### C-03 · [HOCH] `Skin::ComputeJointMatrices`: `glm::inverse` ohne Singularitäts-Check (NaN-Poisoning)
- **Ort:** `engine/src/scene/Scene.cpp:487`
- **Problem:** `const glm::mat4 invWorld{glm::inverse(meshNodeWorldTransform)};` ohne Determinanten-Prüfung.
- **Auswirkung:** `scale = 0` produziert `NaN`/`Inf`-Joints → zerstörte Vertices & NaN-Propagation in Bloom/Auto-Exposure.
- **Vorschlag:** `std::abs(det) < 1e-8f` prüfen → Skinning-Upload überspringen / Identity.

### C-04 · [HOCH] `Skin::ResolveNodeGpuBinding`: Roher `const SceneNode*` als Cache-Key (ABA/VRAM-Leak)
- **Ort:** `engine/src/scene/Scene.cpp:421-464`, `engine/src/scene/Animation.hpp:118-120`
- **Problem:** `mutable std::unordered_map<const SceneNode*, NodeGpuBinding>` ohne Lifetime-Tracking oder Mutex in einer `const`-Methode.
- **Auswirkung:** ABA-Collisions (neuer Node erbt altes GPU-Binding), VRAM-Leak bei gelöschten Nodes, Data-Race bei Parallelzugriff.
- **Vorschlag:** Key auf `std::weak_ptr<const SceneNode>` / stabile ID umstellen; Buffer-Creation in explizite Prepare-Phase ziehen.

### C-05 · [HOCH] `Camera::Update`: Forward-Z mit `dynamicNear_` bis `0.0005` → massiver Depth-Verlust
- **Ort:** `engine/src/core/Camera.cpp:217-220`
- **Problem:** Bei nahem Zoom sinkt `dynamicNear_` auf `0.0005`, `dynamicFar_` bleibt `1000.0` (`far/near = 2.000.000 : 1` in Forward-Z!). Im `Fly`-Mode skaliert `dynamicNear_` unsinnig mit der Dummy-`distance_`.
- **Auswirkung:** Z-Fighting nah, schlechte Präzision fern (verschärft GTAO-, Nebel- und `OcclusionBuffer`-Artefakte).
- **Vorschlag:** Auf **Reverse-Z** (`Depth32Float`) umstellen; `dynamicNear_` konservativ clampen (`>= 0.05f` für RTS) und im `Fly`-Mode fix lassen.

### C-06 · [HOCH] `ThreadPool::ParallelFor`: Re-Entrancy-Deadlock, falsche Depth-Propagierung & Heap-Churn
- **Ort:** `engine/src/core/ThreadPool.hpp:97, 152, 206-225`
- **Problem:** `TryExecuteOneTask()` führt während des Wartens beliebige fremde Tasks aus (Lock-Inversion!); `t_parallelDepth` wird nicht an Worker vererbt (Limit `>= 2` ausgehebelt); jeder Aufruf allokiert `make_shared<ParallelState>`, `vector<function>` und kopiert `func` `N`-mal.
- **Auswirkung:** Deadlock-Risiko bei Verschachtelung & messbarer Dispatch-Overhead.
- **Vorschlag:** Counter-basiertes Job-System ohne fremde Side-Effect-Tasks; `depth` explizit übergeben; `ParallelState` auf Stack, `func` per Zeiger.

### C-07 · [HOCH] `NetworkFetcher::FetchAsync` blockiert zentrale `ThreadPool`-Worker bis zu 120 s
- **Ort:** `engine/src/core/NetworkFetcher.cpp:473, 536-546`
- **Problem:** HTTP-Downloads (`CURLOPT_TIMEOUT = 120L`) laufen auf `ThreadPool::Instance()` — derselbe Pool für Mesh-/Textur-`ParallelFor`!
- **Auswirkung:** Pool-Starvation / Deadlock bei wenigen langsamen URLs.
- **Vorschlag:** Eigener I/O-Thread oder `libcurl` multi-handle Event-Thread.

### C-08 · [HOCH] `DecimateTrianglesByArea` löscht kleinste Dreiecke als LOD-Fallback (Löcher in Meshes)
- **Ort:** `engine/src/scene/SceneMeshOps.cpp:105-142, 322-323`
- **Problem:** Verfehlt Vertex-Clustering das Ziel, löscht der Fallback einfach die kleinsten Dreiecke ohne Neuvernetzung.
- **Auswirkung:** Sichtbare Löcher/Risse in LOD1–LOD3 (Main & Schatten).
- **Vorschlag:** `meshoptimizer` (`meshopt_simplify` mit `LockBorder`) integrieren.

### C-09 · [HOCH] `EngineImpl::PollEvents`: Synchrones Drag&Drop & fehlendes HiDPI/`SIZE_CHANGED`-Handling
- **Ort:** `engine/src/engine/EngineImpl.cpp:147-154, 166-172`
- **Problem:** `LoadSceneFromUri()` läuft synchron im Event-Loop (inkl. 120-s-Fetch!); nur `SDL_WINDOWEVENT_RESIZED` mit logischen Koordinaten statt `SIZE_CHANGED` + `SDL_GetWindowDrawableSize()`.
- **Auswirkung:** OS-Hänger bei Drag&Drop; falsche Swapchain-Auflösung auf HiDPI/Wayland.
- **Vorschlag:** Async-Drop-Queue + `SDL_WINDOWEVENT_SIZE_CHANGED` + `DrawableSize`.

### C-10 · [MITTEL] `SceneTraversal.hpp` allokiert bei jedem Aufruf `vector` + `unordered_set` am Heap
- **Ort:** `engine/src/scene/SceneTraversal.hpp:34-36, 75-77, 121-123, 168-170`
- **Problem:** *(Korrektur zu `plan/13`: `Scene.cpp:UpdateTransformsImpl` ist bereits bereinigt, die echten `unordered_set`-Allokationen stecken hier!)* Mindestens 7 Hot-Paths (`PipelineRender`, `ShadowPass`, `AabbRenderer`, `RayTracingPass`, `RayTracingSceneBvh`, `GpuCuller`, `PipelineEffects`) rufen diese Funktionen pro Frame auf.
- **Auswirkung:** Dutzende Heap-Allokationen & Hash-Table-Churn pro Frame.
- **Vorschlag:** Generation-Counter `uint32_t visitGen` auf `SceneNode` + `thread_local`-Stack; in Hot-Paths direkt über flaches `scene.allNodes` iterieren.

### C-11 · [MITTEL] Dreifache CPU-RAM-Kopie beim Textur-Laden & fehlende In-Flight-Deduplizierung
- **Ort:** `TextureDecoder.cpp:505`, `FastGltfParser.cpp:389, 419`, `AssetManager.cpp:57-60, 73`
- **Problem:** `DecodeKTX2` doppelt Mip 0 in `rgbaData`; `AssetManager` hält eine volle Kopie (Cliff-Eviction bei 512 Einträgen per `clear()`); `scene.cpuImages` hält eine dritte Kopie; keine In-Flight-Deduplizierung.
- **Auswirkung:** 2–3× Spitzen-RAM beim Load, redundantes Decoding.
- **Vorschlag:** `shared_ptr<const DecodedImage>` teilen (Zero-Copy), LRU-Cache + In-Flight-`std::future`-Map, optionale CPU-Freigabe nach GPU-Upload.

### C-12 · [MITTEL] `Engine::LoadSpriteTexture` transkodiert KTX2 doppelt
- **Ort:** `engine/src/engine/Engine.cpp:135-144`
- **Problem:** Transkodiert erst zu BC7/ASTC/ETC2, verwirft das Ergebnis und transkodiert neu zu `RGBA32`.
- **Auswirkung:** Doppelte Ladezeit & RAM-Peak für KTX2-Sprites.
- **Vorschlag:** Vorab `IsKtx2Data` prüfen und direkt nach `Rgba32` transkodieren.

### C-13 · [MITTEL] `AssetManager::GetScratchArena()` exponiert unsynchronisierte Arena
- **Ort:** `engine/src/scene/AssetManager.hpp:72`, `AssetManager.cpp:96`
- **Problem:** Ungeschützte `monotonic_buffer_resource`-Referenz trotz `shared_mutex` in der Klasse; `Clear()` ruft `release()`.
- **Auswirkung:** Race / UAF bei parallelem Loading.
- **Vorschlag:** `thread_local` Arena statt geteiltem Member.

### C-14 · [MITTEL] `Scene::Update()` ohne Dirty-Flags, `IsZeroScale()` nicht vererbt, O(N)-`Entity::Set*`
- **Ort:** `Scene.cpp:150, 180, 211-218, 302, 324`, `Entity.cpp:38-40, 85, 110, 129`, `EntityOps.cpp:13-22`
- **Problem:** Jedes `Entity::SetPosition/Rotation/Scale` löst sofort ein komplettes `scene.Update()` (inkl. aller `cachedWorldInstanceAABBs`!) aus; `parentZeroScale` wird nicht auf Kinder vererbt; `DetachFromTree` scannt alle Nodes; `tmpWeights` wird pro Frame allokiert.
- **Auswirkung:** CPU-Verschleiß bei vielen dynamischen Entities/Animationen.
- **Vorschlag:** `transformDirty` + Parent-Zeiger, `parentZeroScale`-Propagation, Batched Update 1×/Frame.

### C-15 · [MITTEL] `Quadtree`: volle `RecomputeLooseBounds()` & `shared_ptr`-Refcount-Churn pro Frame
- **Ort:** `Quadtree.hpp:33`, `Quadtree.cpp:25-44, 128, 359, 435, 488`
- **Problem:** `Refit(true)` recomputet den gesamten Baum; `ComputeItemWorldAABB` ignoriert `cachedWorldInstanceAABBs`; `QuadtreeItem::node` als `shared_ptr` erzeugt atomaren Refcount-Churn bei jedem sichtbaren Primitive; statische Zero-Scale-Nodes werden beim `Insert` dauerhaft verworfen; `relocated` wird frisch allokiert.
- **Auswirkung:** Cacheline-Bouncing & unnötige Culling-CPU-Last.
- **Vorschlag:** Nicht-besitzender `SceneNode*`/Index, `dirtyBounds`-Pfad, `cachedWorldInstanceAABBs` wiederverwenden, Member-Scratch-Vector.

### C-16 · [MITTEL] `RayPicker::Pick` ignoriert Instancing, Zero-Scale & Skinning
- **Ort:** `engine/src/scene/RayPicker.cpp:52, 63, 66-123`
- **Problem:** Inkonsistente Broad- vs. Narrow-Phase-Matrix, kein Instancing-/Zero-Scale-/Skinning-Support, `unordered_set` am Heap, transformiert jedes Dreieck nach World-Space statt Ray nach Local-Space.
- **Auswirkung:** Falsche/fehlende Pick-Treffer & unnötige CPU-Arbeit.
- **Vorschlag:** Ray nach Local-Space transformieren, `instanceTransforms` + `cachedWorldInstanceAABBs` durchlaufen, `IsZeroScale()` überspringen.

### C-17 · [MITTEL] `InputState`/`InputBackendSdl`: verlorene Sub-Frame-Klicks & überschriebener `FOCUS_LOST`-Reset
- **Ort:** `InputState.hpp:29-33, 46-53`, `InputBackendSdl.cpp:92-93`, `EngineImpl.cpp:188`
- **Problem:** Press+Release im selben Frame löscht beide Edge-Events; `SyncKeyboardState()` überschreibt direkt nach `FOCUS_LOST` den Reset.
- **Auswirkung:** Verschluckte schnelle Klicks, klebende Tasten nach Alt-Tab.
- **Vorschlag:** Unabhängige `pressedThisFrame_`/`releasedThisFrame_`-Latches; `SyncKeyboardState()` bei fehlendem Fokus überspringen.

### C-18 · [MITTEL] `TextureDecoderHdr`: ignoriert `+Y`/`-X` Orientierung & lehnt komprimierte EXRs ab
- **Ort:** `engine/src/scene/TextureDecoderHdr.cpp:111-134, 363`
- **Problem:** Atypische `.hdr`-Dateien werden gespiegelt; nur unkomprimiertes EXR (`compression == 0`) funktioniert — fast alle realen HDRIs (PolyHaven/Blender) nutzen ZIP/ZIPS/PIZ.
- **Auswirkung:** Gespiegelte/nicht ladbare Environment-Maps.
- **Vorschlag:** `flipX`/`flipY` berücksichtigen; `tinyexr` für ZIP/PIZ ergänzen.

### C-19 · [NIEDRIG] `SoundEngine::PlaySound3D`: synchrone Disk-I/O & fehlendes Cleanup <16 Sounds
- **Ort:** `engine/src/audio/SoundEngine.cpp:71-88, 100`
- **Problem:** `is_regular_file` + `ma_sound_init_from_file` synchron am Main-Thread; Cleanup erst ab 16 aktiven Sounds; unnötige `std::string`-Kopie trotz `TransparentStringHash`.
- **Auswirkung:** Kurze Frame-Hänger bei Sound-Triggern.
- **Vorschlag:** `MA_SOUND_FLAG_ASYNC` / Preload-Cache (`ma_sound_init_copy`) + `SoundEngine::Update()`.

### C-20 · [NIEDRIG] `App.cpp`: fehlender Fixed-Timestep, divergierendes `dt`-Clamp & ignorierte CLI-Args
- **Ort:** `engine/src/engine/App.cpp:13-15, 25, 46`, `EngineCore.cpp:146`
- **Problem:** Kein Accumulator/`OnFixedUpdate`; `rawDt = 0` vs. internes `0.0005f`-Clamp; `argc`/`argv` ignoriert.
- **Auswirkung:** Nicht-deterministische Simulation bei variabler Framerate.
- **Vorschlag:** Optionaler Fixed-Timestep-Accumulator + `--log-level`/`--backend` CLI-Flags.

### C-21 · [NIEDRIG] `EngineCore`: `selectedNode_` in `Shutdown()` vergessen & hardcoded Settlement-Bounds
- **Ort:** `EngineCore.cpp:348-375, 383`, `EngineCoreScene.cpp:121-137, 194`
- **Problem:** `selectedNode_` hält Szene nach `Shutdown()` lebendig; `[-140,-30,-140]..[140,50,140]` in Engine gehardcodet; `PickNodeAt()` prüft `std::filesystem::exists("assets/audio/click.wav")` synchron bei jedem Klick; `g_registeredGuiAnchor` global thread-lokal.
- **Auswirkung:** Wartbarkeit & unnötiger Syscall beim Picking.
- **Vorschlag:** `ClearSelection()` in `Shutdown()`, `RebuildSpatialIndex(bounds)`, `exists()`-Check beim Init cachen.

### C-22 · [NIEDRIG] `FastGltf*`, `TextureDecoder`, `MorphTargets`, `Gamepad`, `Camera` Edge-Cases
- **Ort:** `FastGltfParser.cpp:227-231, 257`, `FastGltfLoader.cpp:179`, `TextureDecoder.cpp:488`, `SceneMeshOps.cpp:354-370`, `Gamepad.cpp:121, 148`, `Camera.cpp:122, 148, 179, 199`
- **Problem:** Ungültiger Index-Accessor rendert als Triangle-Soup; Tangenten nur an Vertex 0 geprüft; unnötige GLB-Pufferkopie; KTX2 bricht 2×2/1×1-Tail-Mips ab; Morph-Tangenten nicht renormiert; `Gamepad::Update` allokiert jeden Frame `std::string` bei Nicht-DualSense; `Camera`-Helper nutzen hartes `16/9` statt `lastAspect_`.
- **Vorschlag:** Alle 6 Kleinigkeiten en passant mitnehmen.

---

## 6. Naheliegende Verbesserungen & empfohlene Features

Über die reinen Bugfixes hinaus bieten sich folgende **direkt anknüpfende Engine- & Spiel-Features** an, die genau auf der vorhandenen Architektur aufbauen:

### A. Grafik & Atmosphäre (maximal sichtbarer Qualitätsgewinn)
| Prio | Feature | Nutzen für Engine & Spiel | Aufwand | Dateien / Ansatz |
|---|---|---|---|---|
| **P1** | **Einheitliches Beleuchtungs-, Wind- & Nebel-Shader-Core (`common/{lighting,wind,uniforms}.wgsl`)** | Terrain, Wasser, Outlines, G-Buffer, PBR & Schatten reagieren identisch auf Tag-/Nachtzyklus, Laternen-Punktlichter, Wetter und Wind. Beendet auch Drift zu `engine/web/shaders/`. | **M** | `common/lighting.wgsl`, `common/wind.wgsl`, `terrain.wgsl`, `water.wgsl`, `pbr.wgsl`, `shadow.wgsl`, `outline.wgsl` |
| **P1** | **AgX „Punchy“-Look + kontrollierter Dual-Kawase-Bloom + Histogram-Auto-Exposure** | Kinoreife, warme Mittelalter-Farben ohne flaues Gamma, weicher auflösungsunabhängiger Glanz auf Laternen/Ofen/Glühwürmchen, flackerfreie Tag↔Nacht-Anpassung. | **S–M** | `tonemap.wgsl`, `bloom.wgsl`, `auto_exposure.wgsl`, `PostProcessPassRender.cpp` |
| **P2** | **2–3 Kaskaden-Shadow-Maps (CSM) mit Texel-Snapping + Contact-Shadows** | Knackscharfe Schatten im `4.2 m`-Nahzoom (Dorfplatz, Figuren) *und* stabile Tal-/Bergschatten bis zum Horizont. Contact-Shadows (6–8 Screen-Space-Taps) verankern Zäune, Fässer, NPC-Füße und Gras am Boden. | **M–L** | `ShadowPass.*`, `shadow.wgsl`, `pbr.wgsl`, `terrain.wgsl` |
| **P2** | **TAA (Temporal Anti-Aliasing) + Motion-Vectors (optional FSR2/Temporal Upsampling)** | Eliminiert das feine Kanten-/Laubflimmern viel besser als FXAA; liefert gleichzeitig die Motion-Vectors, die RT-Denoising (SVGF) erst artefaktfrei machen. | **L** | `PostProcessPass*`, Camera-Jitter, Velocity-Target in `pbr.wgsl` & `rt_gbuffer.wgsl` |
| **P2** | **Echtes 2-Horizont-GTAO (Ambient-only) + `R8Unorm`** | Plastischere Gebäude-/Dachecken ohne Verdunkelung von Sonne, Emissive-Fenstern oder Glühwürmchen; 4× geringere AO-Bandbreite. | **M** | `gtao.wgsl`, `gtao_blur.wgsl`, `pbr.wgsl`, `PostProcessPassTargets.cpp` |
| **P3** | **Echter Wolken-/Himmels- & Atmosphären-Pass (bewegte FBM-Wolken, weiche Sterne, Wolken-Schatten)** | Lebendiger Himmel im Tag-/Nacht-Zeitraffer, sanft wandernde Wolkenschatten über Wiesen & Weizenfeldern (enormer „Siedler/Foundation“-Flair!). | **S–M** | `skybox.wgsl`, `terrain.wgsl`, `pbr.wgsl` (`cloudShadowMask` per 2D-Noise in `lighting.wgsl`) |
| **P3** | **Volumetrischer Half-Res-Talnebel + echte Regen-/Schnee-Partikel** | Sanfte Morgennebelschwaden über dem Mühlteich/Fluss (höhenabhängig) statt teurem 128-Hash-`fbm3D` pro Opaque-Pixel; Regen vor dem Himmel sichtbar. | **M** | `weather.wgsl`, `PostProcessPass*`, `SpriteRenderer` |
| **P3** | **Fließwasser-Upgrades: Ufer-Wetness-Band, Brücken-/Pfeiler-Schaum, Regen-Ringe & Tiefen-Refraktion** | Kombiniert mit dem bereits geplanten `OpaqueSnapshot`: dunkleres nasses Ufer/Steine im `terrain.wgsl`, weich einblendender Schaum um Felsen/Stege/Wassermühlrad. | **S–M** | `water.wgsl`, `terrain.wgsl`, `WaterPass.cpp` |
| **P4** | **Echtes Wiesen-/Gras-Windfeld & Spieler-Verformung** | Globaler 2D-Wind-Noise (Böen, die sichtbar als Welle durch Weizenfeld, Bäume und Blumen laufen) + optional leichte Wegdrück-Deformation unter laufenden Siedlern. | **S–M** | `common/wind.wgsl`, `FloraSystem.cpp` |

### B. Performance & Engine-Architektur
| Prio | Feature | Nutzen | Aufwand | Dateien / Ansatz |
|---|---|---|---|---|
| **P1** | **Per-Frame-Resource-Rings + Vulkan `DeletionQueue` + Staging-Ring + `VkPipelineCache`** | Schaltet echtes `kMaxFramesInFlight = 2` frei, eliminiert Lade-Hitches (500→1 Submit) und beschleunigt Vulkan-Cold-Start deutlich. | **M–L** | `Vulkan*.cpp`, `Uniforms.hpp`, `DrawHelpers.hpp`, `AabbRenderer.cpp`, `SpriteRenderer.cpp` |
| **P1** | **GPU-Pass-Timestamp-Profiler im `[F3]`-Overlay** | Nutzt die bereits vorhandene Query-Infrastruktur auch für `Shadow`, `Opaque`, `Transparent`, `Outline`, `PostProcess` und `UI` → sofort echte ms-Zahlen pro Pass statt Raten. | **S** | `EngineCore.cpp`, `Context.cpp`, `GameHud.cpp` |
| **P2** | **Material-geteilte `@group(2)` BindGroups + `DepthPrePass` (oder grobe Sort-Buckets)** | Massiv weniger State-Switches und Overdraw auf laubreichen Diorama-Ansichten. | **M** | `PipelineScene.cpp`, `PipelineRender.cpp`, `Scene.hpp` |
| **P2** | **Reverse-Z (`Depth32Float`) + `meshoptimizer` (QEM-LODs + Vertex-Cache-Opt)** | Keine Löcher mehr in LOD1–3, kein Z-Fighting, bessere Shadow-/GTAO-Präzision, schnelleres Laden/Rastern. | **M** | `Camera.cpp`, `Context.cpp`, `SceneMeshOps.cpp` |
| **P3** | **GPU-Driven `MultiDrawIndexedIndirect` (macht den vorhandenen `GpuCuller` produktiv)** | Reduziert CPU-Draw-Overhead massiv bei 1.000+ Flora-/Dorf-Objekten; halbiert Per-Draw-Daten (128 B SSBO). | **L** | `GpuCuller.cpp`, `PipelineRender.cpp`, `rhi` |
| **P3** | **Render-Graph / Declarative Pass-Abhängigkeiten** | Automatische Barrieren auf Vulkan, automatischer Verzicht auf `OpaqueCopy`/Depth-Linearize/MSAA-Store wenn kein Consumer aktiv ist. | **L** | `EngineCore.cpp`, `Pipeline.cpp`, `VulkanCommand.cpp` |
| **P3** | **Async Texture/GLB-Streaming + BC7/KTX2-Build-Pipeline + `tinyexr`** | Kürzere Startzeiten, deutlich weniger RAM/VRAM (4–6× kleinere Texturen), saubere PBR-HDRIs. | **M** | `AssetManager.*`, `FastGltfParser.cpp`, `TextureDecoderHdr.cpp`, `game/tools/` |
| **P4** | **Hardware-Raytracing-Backend (`VK_KHR_ray_query`) + TLAS-Refit** | 5–20× schnelleres RT auf modernen Desktop-GPUs gegenüber aktuellem Software-BVH2-Compute-Traversal. | **L** | `rhi/vulkan/`, `RayTracingScene.*`, `RayTracingPass.*` |
| **P4** | **Flat-Handle-Scene / SoA-Transform-Array** | Langfristige Ablösung des `shared_ptr<SceneNode>`-Baums für optimale Cache-Lokalität in Culling, Animation, Skinning & Lichtsammlung. | **L** | `Scene.*`, `Quadtree.*`, `Entity.*`, `RayPicker.cpp` |

### C. Naheliegende Developer- & Debugging-Tools
- **Visual-Debug-Views im `[F3]`-Panel (`S`):** Ein Dropdown in `tonemap.wgsl` / `pbr.wgsl` zum direkten Umschalten auf *Albedo / Normal / Roughness / Metallic / AO / Shadow-Map / Cluster-Heatmap / Overdraw / LOD-Färbung* — macht künftige Grafik-Bugs in Sekunden sichtbar!
- **Screenshot-Golden-Tests mit SSIM/PSNR-Diff (`S`):** Auf dem bestehenden `--screenshot`-Flag aufbauen und für 4 Standard-Kamerawinkel (Dorfplatz, Wasser, Nacht-Bloom, Nahzoom) Regressionen bei Shader-Änderungen automatisch erkennen.
- **Shader-Hot-Reload-Hook für Game-Shader (`S`):** `OnShadersReloaded` in `EngineCore` + `kEmbeddedSpirvShaders`-Ergänzung für `terrain.wgsl`, `water.wgsl`, `selection_ring.wgsl` erlaubt Live-Tuning von Wasser/Terrain/Nebel ohne Neustart.
- **Deterministischer Fixed-Timestep + Replay-Input (`S–M`):** Macht Simulation, Animations-Übergänge und Performance-Benchmarks exakt reproduzierbar.
- **Preloaded Ambient-Soundscapes (`S`):** Mit `SoundEngine::Update()` + Preload-Cache nahtlose räumliche Dörfer-Atmosphäre (Bachrauschen an `RiverCenterZ`, Mühlrad-Klappern an `watermill`, Vögel tagsüber, Grillen abends, Schmiede-Hammer).

---

## 7. Priorisierte Umsetzungs-Roadmap

| Phase | Inhalt (ca. Aufwand) | Ergebnis |
|---|---|---|
| **Phase 1: Sofort-Bugfixes** *(~1 Tag, S)* | `S-01` (`AgX pow(2.2)`), `P-02` (`ClampToEdge`-Sampler), `PP-02` (`needsLinearDepth` + `preparedDepthThisFrame_`), `PP-01` (`windStrength`-Guard), `C-01` (`Camera` Pitch-Fix), `C-02` (`OcclusionBuffer`-Gating), `P-01` (`Skybox`-Gen-Sync), `P-03` (`AabbRenderer`), `S-02` (`evalIridescence`), `PP-06` (`4096`-Cap), `S-03`-Teil (`TerrainPass` sRGB-Mips), `C-03` (`glm::inverse` Guard) | Alle kritischen Grafik-, Crash- und Korrektheitsfehler behoben |
| **Phase 2: Schnelle Perf- & Look-Wins** *(~2–3 Tage, S–M)* | `P-07` (`hasTransmissiveItems_`), `P-09` (grobe Sort-Buckets + `isDoubleSided`), `P-10` (`pbr.wgsl` Flag-Gating), `P-04` (`outline.wgsl` Wind+Alpha), `PP-12` (`ShadowPass` 2 Pipelines + Sort + Ring-Guard), `PP-16` (Grain nach FXAA), `PP-17` (Auto-Exposure Mip/Histogram), `S-09` (Bloom-Normierung + `isFinite`), `S-04`/`S-05` (Glas-Specular & IBL-Multiscatter), `C-10` (`SceneTraversal` ohne Heap-`unordered_set`), `R-18` (`Context::Resize`), Pass-Timestamp-Overlay | Spürbar mehr FPS, deutlich saubereres Licht/Glas/Bloom, messbare Timings |
| **Phase 3: Einheitliche Welt-Atmosphäre** *(~3–5 Tage, M)* | `common/{lighting,wind,uniforms}.wgsl` für `terrain.wgsl`/`water.wgsl`/`pbr.wgsl`/`shadow.wgsl`/`outline.wgsl`, `S-06` (einheitlicher Shadow-Bias + `textureDimensions`), `P-08` (IBL-Mip-Prefilter), `S-07` (GTAO Ambient-only + `R8`), `P-11` (Material-geteilte BindGroups), `P-12` (Batched MipGen), `P-05` (Cluster-Projektion), `C-14`/`C-15` (Dirty-Flags & `Quadtree`-Entschlackung) | Stimmiger Tag-/Nachtzyklus über *alle* Objekte/Boden/Wasser, deutlich weniger CPU-/GPU-Overhead |
| **Phase 4: Fundament & Next-Gen-RHI** *(~1–2 Wochen, M–L)* | `R-01`/`R-02`/`R-05`/`R-06`/`R-09`/`R-12` (Vulkan Frame-Overlap, `DeletionQueue`, `DEVICE_LOCAL`, Staging-Ring, präzise Barrieren, `VkPipelineCache`) + `P-06` (Per-Frame-Rings), `C-05` (Reverse-Z), `C-08` (`meshoptimizer`), `PP-11` (CSM), `PP-05` (RT-Linear-Depth + Disocclusion + `PP-03`/`PP-04`/`PP-07`), `C-06`/`C-07`/`C-11` (Job-System, I/O-Thread, Zero-Copy-Texturen) | Skalierbare Core-Engine auf Produktionsniveau, volles Multi-Frame-Pipelining |
| **Phase 5: High-End-Features** *(optional, L)* | TAA + Motion-Vectors, `MultiDrawIndexedIndirect`, Render-Graph, `VK_KHR_ray_query`, Half-Res-Volumetric-Fog, bewegte Wolken + Wolkenschatten, Flat-Handle-Scene | Moderne AA-Qualität, maximale Skalierung für große Städte/Wälder |

---

## Anhang: Verifikation & offene Prüfpunkte

- **Direkt im Code gegengeprüft:** `tonemap.wgsl:51-90, 280-367`, `Pipeline.cpp:457-474`, `pbr.wgsl:24-29, 640-664, 925-988`, `AabbRenderer.cpp:250-320`, `PostProcessPassRender.cpp:119-130`, `EngineCore.cpp:101-106, 226-305`, `VulkanSwapchain.cpp:243-263`, `RayTracingPass.cpp:505-513`, `Camera.cpp:30-154`, `Quadtree.cpp:352-366`, `TerrainPass.cpp:38, 58`.
- **Empfohlene Tests nach Umsetzung der Fixes:**
  - `ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest`
  - `node engine/scripts/compile_shaders_spirv.mjs --check`
  - `python3 engine/scripts/check_shader_sync.py`
  - `python3 engine/scripts/check_layering.py`
  - Visuelle Prüfung via `--screenshot` für: (a) `AgX` Tageslicht (kein milchiges Doppel-Gamma), (b) Abend `19:30h` (Bloom + Punktlichter auf Terrain), (c) Glas/Wasser-Nahaufnahme, (d) Baum-Auswahl-Outline mit Wind, (e) Wald-Blickwinkel (kein Over-Occlusion-Popping).
