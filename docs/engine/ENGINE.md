# `bgl` Engine — Architecture, Getting Started, Contracts & Decisions

> **Navigation:** [← Docs Index](../README.md) · [Game Guide](../game/GAME.md) · [Web Build](WEB_BUILD.md) · [Changelog](CHANGELOG.md) · [Audit & Roadmap (`flaws.md`)](../../flaws.md)

This handbook consolidates the engine architecture, build/usage quickstart, API cheatsheet, WGSL shader contracts, Architecture Decision Records (ADR 0001–0003), and open engine roadmap items.

---

## 1. Architecture & Module Layers

```mermaid
flowchart TD
    SAMPLES["samples/* (only <bgl/bgl.hpp>)"] --> PUBLIC
    VIEWER["tools/asset_inspector (Application : EngineCore)"] --> CORE_E
    PUBLIC["include/bgl (Engine, App, Input, Settings, Gui, Entity)"] --> IMPL["src/engine (Engine::Impl : EngineCore)"]
    IMPL --> CORE_E["EngineCore (window, RHI GPU, scene, render loop)"]
    CORE_E --> LIBS["bgl_scene / bgl_gpu / bgl_ui / bgl_audio"]
    LIBS --> RHI["bgl_rhi (C++23 RHI: Vulkan 1.3 & WebGPU backends)"]
    RHI --> CORE["bgl_core"]
```

### Layering Rules
Enforced automatically by [`engine/scripts/check_layering.py`](../../engine/scripts/check_layering.py) (CTest `LayeringCheck`):
1. **Public headers (`include/bgl/`)** may only include `core/*` and `bgl/*` — never `webgpu.h`, `vulkan.hpp`, `vk_mem_alloc.h`, or `SDL*`.
2. **Samples (`samples/`)** may only include `<bgl/bgl.hpp>`.
3. **Engine core (`src/engine/`)** must never reference viewer code (`Application` / `tools/asset_inspector/`).
4. **Core (`src/core/`)** depends on no other `src/*` module.
5. **RHI (`src/rhi/`)** depends only on `core/`; raw `<webgpu/webgpu.h>`, `<vulkan/vulkan.hpp>`, and `<vk_mem_alloc.h>` stay strictly inside `src/rhi/`.
6. **Scene (`src/scene/`)** depends only on `core/`, `rhi/`, and `audio/`; **Audio (`src/audio/`)** only on `core/`.
7. **UI & Fonts (`src/ui/`, `src/ui/font/`)** depend only on `core/` and `rhi/`.
8. **GPU (`src/gpu/`)** depends only on `core/`, `rhi/`, and `scene/`.

### Component Responsibilities

| Component | Location | Responsibility |
| :--- | :--- | :--- |
| Public SDK | `include/bgl/*.hpp` | Backend-free API: `App`, `Engine`, `Entity`, `Gui`, `Input`, `RenderSettings`, `Sprite`, `Types` (`BackendType`) |
| Core & Math | `src/core/` | `Camera`, `CrashHandler`, `Gamepad`, `MemoryPool`, `MemoryTracker`, `NetworkFetcher` & `NetworkUri`, `Sprite`, `ThreadPool` |
| C++23 RHI | `src/rhi/{,vulkan,webgpu}/` | `Device`, `CommandEncoder`, generational `Handle<Tag>` / `Unique<H>`, `SlotPool`, descriptors, Vulkan 1.3 (`vulkan.hpp` + VMA) & WebGPU (`wgpu-native`) backends |
| GPU Renderer | `src/gpu/` | `Context`, `Pipeline*`, `RayTracingScene*`, `RayTracingPass*`, `PostProcessPass*`, `ShadowPass`, `Skybox`, `SpriteRenderer`, `AabbRenderer`, `GpuCuller`, `ShaderManager` (WGSL + SPIR-V `#embed`), `Owned*` handles |
| Scene & glTF | `src/scene/` | `FastGltfLoader*`, `Scene.*` & `SceneMeshOps.cpp`, `SceneTraversal.hpp`, `Animation`, `Quadtree`, `RayPicker`, `TextureDecoder*` |
| UI & Fonts | `src/ui/{,font}/` | `UiFontLibrary`, `UiFontAtlas` (SDF + icons), `UiTextShaper` (LRU + rich text), `UiContext` / `UiWidget` |
| `EngineCore` | `src/engine/EngineCore*` | Reusable runtime: SDL2 window, RHI context, scene loading, picking, sun/sky, full HDR + desktop RT render sequence |
| `Engine::Impl` | `src/engine/EngineImpl.*`, `Engine.cpp`, `Gui*.cpp` | Pimpl implementation of `bgl::Engine`: settings diffing, event pumping, default camera controls, retained UI facade |
| `Application` | `tools/asset_inspector/` | Reference viewer app inheriting from `EngineCore` (`--backend vulkan\|webgpu\|auto`) |
| Web Runtime | `web/app.js`, `web/js/`, `web/shaders/`, `src/wasm/` | Zero-bundler ES2022 browser modules, standalone `.wgsl` shaders, Web Worker, freestanding `bgl_engine.wasm` bridge |

### Desktop vs. Browser Feature Parity

| Capability | Native Desktop (`asset_inspector`, Vulkan 1.3 / `wgpu-native`) | Browser WebGPU (`web/app.js` + `bgl_engine.wasm`) |
| :--- | :--- | :--- |
| glTF 2.0 PBR, MikkTSpace, POM & Mipmaps | Full (4-group layout + KTX2/WebP/HDR/EXR) | Full (7-binding UBO + GPU sRGB/normal mipmaps + Worker) |
| Skinning, Animation & 4-Tier LOD | Full (+ morph targets & GPU compute culling) | Full (`STEP`/`LINEAR`/`CUBICSPLINE` + LOD + frustum cull) |
| Shadows, IBL & Skybox | 2048² 12-tap Poisson PCF + Split-Sum HDR IBL | 2048² 3×3 PCF + 5-mip procedural cubemap + Early-Z sky |
| Post-FX (GTAO, Bloom, SSR, DoF, Tonemap) | Multi-pass HDR (`RGBA16Float`) | Single-pass analytic Khronos PBR Neutral + bloom/weather |
| Compute BVH Ray Tracing & Path Tracer | Full (2-level SAH BVH, 128-slot bindless, À-Trous) | Desktop-only (`BGL_PLATFORM_NATIVE`) |
| 3D Audio & Retained SDF UI | Full (`miniaudio` + FreeType/HarfBuzz) | HTML5/CSS HUD + delegated CSP events |

---

## 2. Getting Started & Build

```bash
# Quick build via Taskfile
task build

# Manual Conan + CMake build
conan install . -s build_type=Release --build=missing --lockfile=conan.lock
cmake -B build/Release -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=build/Release/generators/conan_toolchain.cmake
cmake --build build/Release -j"$(nproc)"

# Run samples & reference viewer
./build/Release/sample_01_hello_engine
./build/Release/sample_02_entities_and_lights
./build/Release/sample_03_sprites_and_billboards
./build/Release/asset_inspector --backend auto   # or vulkan | webgpu

# Run tests & layering checks
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
```

To embed the engine in another CMake project: `add_subdirectory(bgl-engine)` and `target_link_libraries(my_app PRIVATE bgl::engine)`, include `<bgl/bgl.hpp>`, subclass `bgl::App`, and terminate with `BGL_RUN(MyApp)`.

---

## 3. API Cheatsheet

```cpp
#include <bgl/bgl.hpp>

class MyApp : public bgl::App {
public:
    bgl::EngineConfig Configure() override {
        return {.width = 1280, .height = 720, .title = "My App", .backend = bgl::BackendType::Auto};
    }
    void OnStart() override {
        (void)GetEngine().LoadModel("assets/ToyCar.glb");
        auto win = bgl::gui::CreateWindow("Controls");
        win.AddSlider({.label = "EV", .min = 0.2f, .max = 4.0f, .bind = &GetEngine().Settings().exposure});
    }
    void OnUpdate(float dt) override { /* game/camera logic */ }
};
BGL_RUN(MyApp)
```

| Task | Snippet |
| :--- | :--- |
| Load glTF/GLB (file, URL, memory) | `GetEngine().LoadModel("assets/ToyCar.glb");` / `LoadModel(bytes, "memory.glb");` |
| Frame scene / control camera | `GetEngine().FrameAll();` / `cam.Orbit(0.5f * dt, 0.0f); cam.SetMode(bgl::CameraMode::Fly);` |
| Render & RT settings | `GetEngine().Settings().exposure = 1.4f;` / `.bloom = false;` / `.rayTracing = true;` |
| Keyboard / mouse polling | `bgl::Input::IsKeyPressed(bgl::Key::Escape)` / `bgl::Input::MouseDelta()` |
| UI containers, buttons, modals | `bgl::gui::CreatePanel({.title = "Card"})`, `AddContainer`, `AddGroup`, `AddToggle`, `ShowToast("Saved!")`, `ShowLoadingScreen(...)` |
| Tabs, search, fonts, styling | `win.AddTabs()`, `t.AddSearchBox(...)`, `btn.SetStyle({.cornerRadius = 8.0f})`, `bgl::gui::LoadFont("code", "mono", 20.0f)` |
| 2D animated sprite & 3D billboard | `bgl::AnimatedSprite s; ... GetEngine().DrawSprite(s);` / `bgl::Billboard b; ... GetEngine().DrawBillboard(b);` |
| Entity + point light + reparent | `auto e = GetEngine().CreateEntity("Lamp"); e.SetPosition({0,1,0}); e.AddLight({.intensity = 5.0f}); e.SetParent(car);` |

---

## 4. WGSL Shader Binding & Layout Contracts

### Alignment & ABI Rules
- All shared structs in `engine/src/gpu/shaders/common/uniforms.wgsl` are **16-byte aligned**, verified by `static_assert(sizeof(T) % 16 == 0)` in `Uniforms.hpp`.
- Dynamic uniform rings (`DynamicUniformRing<T>`) use a **256-byte** slot stride (`minUniformBufferOffsetAlignment`).
- Non-bindless WebGPU pipelines stay within `maxSampledTexturesPerShaderStage = 16`; desktop RT optionally binds a 128-slot `binding_array<texture_2d<f32>, 128>`.
- After editing any `.wgsl`, run `node engine/scripts/compile_shaders_spirv.mjs` (`spirv-val --target-env vulkan1.3`).

### Primary Forward+ PBR Bind Groups (`pbr.wgsl`)

| `@group` | Scope | Resource Bindings |
| :--- | :--- | :--- |
| `@group(0)` | **Scene / Frame Globals** | `(0)` `SceneLightingUniforms` (SH L2, `lights[32]`, 1024-cluster masks, camera/sun/weather); `(1)` `envCubemap`; `(2)` `shadowMap`; `(3)` `shadowSampler`; `(4)` `brdfLutTexture`; `(5)` `opaqueColorTexture`; `(6)` `rtShadowTex` |
| `@group(1)` | **Per-Draw Dynamic UBO** | `(0)` `PerDrawUniforms` (`hasDynamicOffset = true`, 256 B: `viewProj`, `model`, `lightViewProj`, morph weights, LOD/parallax/wind) |
| `@group(2)` | **Material & Morph Deltas** | `(0)` `MaterialUniforms`; `(1)` `defaultSampler`; `(2..9)` `baseColor`, `metallicRoughness`, `normal`, `emissive`, `occlusion`, `clearcoat`, `transmission`, `sheen`; `(10)` `morphDeltas` (`storage, read`) |
| `@group(3)` | **Skeletal Skinning** | `(0)` `jointMatrices` (`storage, read`, or dummy identity binding) |

### Auxiliary Passes & Conventions
- **`shadow.wgsl`:** `@group(0)` per-draw dynamic UBO, `@group(1)` material UBO + base-color alpha mask, `@group(2)` skinning SSBO.
- **`mipgen.wgsl`:** 3×3 polyphase filter (`fs_mip`) and unit-length normal renormalization (`fs_mip_normal`).
- **`aabb.wgsl`:** 16-slot, 256-byte dynamic-offset uniform ring.
- **Color space:** Linear `RGBA16Float` HDR (`4× MSAA` + `1×` resolve); sRGB color maps (`baseColor`, `emissive`, `sheenColor`, `specularColor`) use `RGBA8UnormSrgb`; data maps use linear `RGBA8Unorm`.
- **Depth:** Right-handed `[0, 1]` (`glm::perspectiveRH_ZO` / `orthoRH_ZO`); Naga translates WGSL→SPIR-V with `adjustCoordinateSpace = true` and `clampFragDepth = true`.
- **Browser client (`web/shaders/*.wgsl`):** 512-byte `Uniforms` at `@group(0) @binding(0)`, textures at `(1..6)`, `EnvUniforms` + 2048² shadow map + 5-mip cubemap at `@group(2)`.

---

## 5. Architecture Decision Records (ADRs)

### ADR 0001 — Generational 64-Bit RHI Handles & RAII Ownership *(Accepted)*
- `bgl::rhi::Handle<Tag>` packs `{uint32_t index, uint32_t generation}` into a 64-bit trivially-copyable non-owning handle; ownership lives strictly in `bgl::rhi::Unique<H>` (`bgl::gpu::Owned*`).
- Stale lookups fail in `O(1)` via generation mismatch; async callbacks (`MapReadAsync`) must retain an explicit ref (`wgpuBufferAddRef`) until unmapped.

### ADR 0002 — Linear HDR Working Space & sRGB Surface Parity *(Accepted)*
- All lighting, post-processing, and grading execute in linear `RGBA16Float`.
- Final 8-bit triangular dithering runs on sRGB-encoded values; for `isSrgbSurface == 1u`, values convert back to linear before hardware sRGB encode, matching `Unorm` and `UnormSrgb` surfaces within 1 LSB.

### ADR 0003 — WASM & Native WebGPU Unification via `emdawnwebgpu` *(In Progress)*
- Converges `src/rhi/webgpu/` (`wgpu-native`) and browser WebGPU (`--use-port=emdawnwebgpu`) onto one C++23 RHI core (`WGPUEmscriptenSurfaceSourceCanvasHTMLSelector`, `WGPUCallbackMode_WaitAnyOnly` + `wgpuInstanceWaitAny`, `#if defined(BGL_PLATFORM_NATIVE)` around `wgpuSurfacePresent`).
- Replaces the standalone `wasm_bridge.cpp` stub once Emscripten ports for `fastgltf`, `freetype`, `harfbuzz`, and `ktx` are wired in.

---

## 6. Open Engine Roadmap (Summary)

Detailed, line-verified bugs and the prioritized execution roadmap live in [`flaws.md`](../../flaws.md). Remaining architectural highlights:
- **`bgl_rhi`:** `RenderBundle` support, `QueryRing<N=3>` async timestamps/occlusion queries, subgroup negotiation, Vulkan frame overlap (`DeletionQueue`, staging ring, `VkPipelineCache`, precise barriers).
- **`bgl_gpu`:** 4-cascade texel-snapped CSM, TAA + motion vectors, 256-bin luminance histogram auto-exposure, roughness-aware Hi-Z SSR & ambient-only GTAO, GPU-driven `DrawIndexedIndirect` + compute skinning, live diagnostic render modes (`asset_inspector`), 4K/8K offscreen capture.
- **`bgl_scene` / `bgl_ui` / `bgl_engine` / `bgl_audio`:** Pure CPU `GpuScene` decoupling, async KTX2 streaming, dirty-subtree UI batching, curve/gradient editors, DPI font-atlas rebuilds, `IWindowSurface` abstraction, `GpuServices` DI, and ray-occluded spatial audio.

## Reusable Cross-Game Components (Cleanup Refactor)

- **`bgl_core`:** `Vfs::FindProjectRoot()` / `Vfs::MountProjectDefaults()`, `FileWatcher`, `FrameStats`, `InputTypes.hpp` (`Key`, `MouseButton`, `GamepadButton`), `InputActionMap` + `KeyFromName` / `NameFromKey`.
- **`bgl_scene`:** `TextureDecoder::EncodePNG` / `SavePNG`, `SceneNode::WorldPosition` / `FindByName` / `AttachChild`, `Scene::DetachNode`, `PrefabLibrary` (multi-scene registration, 10-slot material remapping, skin cloning, spatial clustering), and `SubtreeAnimator` (crossfades, animation LOD, socket prop attachment).
- **`bgl_gpu`:** `ShaderManager::AddShaderDirectory()` (VFS + multi-dir + fresh external `.spv` loading, `std::to_array` embedded tables), `GraphicsPipelineBuilder` / `UniformBindGroup<T>`, `GpuTextureUtils` (exact sRGB-linear mip downsampling), `SelectionRingPass`, and `RibbonTrailPass`. Legacy `bgl::gpu::*Handle` aliases in `Handle.hpp` are `[[deprecated]]` in favor of `bgl::rhi::Unique*` / `bgl::gpu::Owned*`.
- **`bgl_ui`:** `UiThemePreset` (`DarkStudio`, `ParchmentOak`, `NeonArcade`), `UiContext::ProjectWorldToScreen()`, `UiContext::ComputeGridIconUv()`, and `UiLoadingOverlay`.
- **`bgl_engine`:** `ParseCommonCliArgs()`, `EngineCore::PumpPlatformEvents()`, `EngineCore::Run()`, `EngineCore::SaveScreenshot()`, `EngineCore::LoadSpriteTexture()`, HiDPI resize handling (`SDL_GetWindowSizeInPixels`), and full `bgl::Input` gamepad + sub-frame edge latch facade.
