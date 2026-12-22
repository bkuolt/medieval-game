# AI-Instructions: Game-Engine, Physik, Runtime & Optimierungen (`bgl v1.6.0`)

**Rolle des Dokuments:** Technische **AI-Implementierungsanleitung** (für Gemini Neon / Coding-Agenten)  
**Status:** Neon-optimierte Bauanleitung (alle Dateipfade, Zeilennummern, Byte-Offsets, Structs und Verträge direkt am Code von `bgl v1.6.0` und `game/` verifiziert)  
**Verwandte Dokumente:** [`ai-instructions-grafik-sound.md`](ai-instructions-grafik-sound.md) (AI-Instructions: Grafik, Shader, Assets, HUD, Sound) · [`uebersicht-gameplay.md`](uebersicht-gameplay.md) (Übersicht: Gameplay, Track-JSON-Schema, Meilensteine)

---

## 0. Gemini-Neon Execution-Playbook (Reihenfolge & Thinking Effort)

> **Warum dieses Dokument für Gemini Neon aufgebaut ist:** Jedes Arbeitspaket nennt exakt die zu öffnenden Dateien, exakte `BEFORE → AFTER`-Edits oder C++-Header-Verträge, bekannte Fallen und genau **einen** Verifikationsbefehl. **Regel:** Immer genau **1 Paket** (oder 1 kleinen zusammengehörigen Block) pro Prompt an Neon geben.

| Reihenfolge | Paket-ID | Inhalt | Ziel-Dateien | **Neon Effort** |
| :-: | :--- | :--- | :--- | :---: |
| **1** | **`E1`** | `Camera` Roll, Richtungs-Getter & Clip-Planes | `Camera.hpp/.cpp`, `test_camera.cpp` | **Low** |
| **2** | **`E2-Spatial` + `E7`** | `Quadtree` `canOcclude`, adaptiver Occlusion-Bias, `SetQuadtreeBounds` | `Scene.hpp`, `Quadtree.*`, `EngineCore.*`, `test_quadtree_lod.cpp` | **Low–Med** |
| **3** | **`E3`** | `bgl::Key`-Erweiterung & `Gamepad` Edges/Disconnect/1D-Expo | `Input.hpp`, `InputBackendSdl.cpp`, `Gamepad.*`, `test_input_state.cpp` | **Low** |
| **4** | **`E2-Render` + `E3-Sky` + `E4-Shadow`** | `SceneLightingUniforms` (`6496 B`), `pbr.wgsl`, `Skybox`, `OnRenderShadow` | `Uniforms.hpp`, `test_rendering_features.cpp`, `Pipeline*`, `pbr.wgsl`, `Skybox*`, `ShadowPass*`, `EngineCore*` | **Medium** |
| **5** | **`E5`** | `SoundEngine::PlaySound2D`, `SetPitch`, `SetVolume`, `IsPlaying`, Cap `32` | `SoundEngine.hpp/.cpp` | **Low** |
| **6** | **`E4-CMake`** | Root-`CMakeLists.txt`, `check_layering.py`, `3d-racer/CMakeLists.txt` | `CMakeLists.txt`, `check_layering.py`, `3d-racer/CMakeLists.txt`, `test_smoke.cpp` | **Low** |
| **7** | **`UI-1` + `UI-2`** | Anti-Flicker-Loading, Shimmer (`ui.wgsl`), `tabularDigits` (+ Fast-Path!) | `UiContext.hpp`, `UiOverlays.cpp`, `UiTextShaper.*`, `UiTypes.hpp`, `ui.wgsl` | **Low** |
| **8** | **`UI-3`** *(für `-12°` Boost-Bar)* | `skewX` in `UiVertex`/`UiGpu`/`ui.wgsl` + `Mode 7` Kreis-Maske + Tweens | `UiTypes.hpp`, `UiGpu.cpp`, `ui.wgsl`, `UiContext.*` | **Medium** |
| **9** | **`WGPU-1a/1b/1c`** | `hasTransmissiveItems_`, `4 m`-Buckets, `pbr.wgsl` Early-Out, Zero-Copy `WriteTexture`, `5 s`-Timeout | `Pipeline*`, `EngineCore.cpp:270`, `pbr.wgsl`, `WebGpuResources.cpp`, `WebGpuBackend.cpp` | **Low** |
| **10** | **`S1` → `S4`** | `racer_sim`: `ConfigLoader`, `TrackSpline`, `ArcadeCar`, `RaceSession`, `RaceWorld` + GTests | `3d-racer/src/sim/*`, `3d-racer/tests/*` | **Medium** |
| **11** | **`A1` → `A3`** | `InputRouter`, `HapticMixer`, `ChaseCamController`, `SaveManager`, `RacerApp` | `3d-racer/src/app/*`, `3d-racer/data/*` | **Medium** |
| **12** | **`R1` → `R6`** | Alle Render-Passes, Blender-Assets, Audio & HUD (siehe [`ai-instructions-grafik-sound.md`](ai-instructions-grafik-sound.md)) | `3d-racer/src/render/*`, `3d-racer/tools/assets/*` | **Medium** |
| **13** | **`WGPU-1d/2/3` & `S5–S6`** | v0.2+ Polish: `P-01/P-02/P-06/P-12`, `GhostSystem`, `AiDriver`, `F4/F5`, WASM | `engine/`, `3d-racer/` | **Med–High** |

---

## 1. Architektur & Schichtentrennung (verbindliche Regeln)

```text
┌───────────────────────────────────────────────────────────────────────────┐
│  3d_racer (App / Runtime Layer — 3d-racer/src/app/)                       │
│  • RacerApp : bgl::engine::EngineCore (Staged Loading, SDL-Loop, CLI)     │
│  • SimulationClock (120 Hz Fixed-Timestep + Alpha-Render-Interpolation)   │
│  • InputRouter (SDL2 + Gamepad -> CarControlInput, Latching, HapticMixer) │
│  • ChaseCamController (Eye/Target/Roll/FOV + Arch-Clamp -> Camera)        │
│  • SaveManager (atomares records.json), ConfigHotReload (F5), F3/F4 UI    │
└───────────────┬───────────────────────────────────────────┬───────────────┘
                │ steuert & liest Snapshots                 │ nutzt generische Runtime
                ▼                                           ▼
┌───────────────────────────────────────────┐ ┌─────────────────────────────┐
│  racer_sim (Pure C++23 Static Lib)        │ │  bgl::engine / bgl::core    │
│  3d-racer/src/sim/                        │ │  (engine/src/ — agnostisch) │
│  • RacerTypes.hpp, ConfigLoader.*         │ │  • EngineCore, Camera       │
│  • TrackSpline.* (Catmull-Rom + 2D-Grid)  │ │  • Gamepad, InputState      │
│  • ArcadeCar.* (120 Hz Drift/Wall/Air)    │ │  • Scene, SceneNode         │
│  • RaceSession.*, RaceWorld.*             │ │  • Quadtree, OcclusionBuffer│
│  • GhostSystem.*, AiDriver.* (v0.2+)      │ │  • UiContext, SoundEngine   │
│  Abhängigkeiten: NUR bgl::core + json     │ │  • PipelineManager, Skybox  │
└───────────────────────────────────────────┘ └─────────────────────────────┘
```

1. **`engine/` enthält null Rennspiel-Begriffe** (`Track`, `Drift`, `Car`, `Boost`, `Lap` verboten).
2. **`3d-racer/src/sim/` (`racer_sim`) ist plattform-, deterministisch- und rendering-frei:** Keine Includes aus `rhi/`, `gpu/`, `ui/`, `audio/`, `engine/`, `render/`, `SDL`, `webgpu`, `vulkan` (erzwungen via `engine/scripts/check_layering.py`). Kein `std::random_device`.
3. **Zero-Heap-Allocations im Tick-/Render-Loop:** Event-Queues, Scratch-Vektoren, Partikel-, Skidmark- und Ghost-Buffer beim Init mit `.reserve()` vorallokieren.
4. **Partielles `SceneNode`-Update:** In `RacerApp` pro Frame **nicht** `activeScene_->Update()` aufrufen, sondern **nur** `carRoot_->UpdateLocalTransform()`, die 4 Rad-Nodes, `carRoot_->UpdateTransforms()` und `++activeScene_->transformVersion_` (damit `quadtree_->Refit(true)` in `EngineCore::UpdateSimulation()` nur das Auto neu einhängt).

---

## 2. Exakte Engine-Patches (`engine/` — Pakete `E1` bis `E7`)

> **Pflicht-Checks nach jeder Änderung an `engine/`:**
> ```bash
> node engine/scripts/compile_shaders_spirv.mjs
> python3 engine/scripts/check_shader_sync.py
> python3 engine/scripts/check_layering.py
> ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
> ```

### Paket `E1` — `bgl::core::Camera`: Roll, Richtungs-Getter & Clip-Planes *(Neon: Low)*
* **Dateien:** `engine/src/core/Camera.hpp`, `engine/src/core/Camera.cpp`, `engine/tests/test_camera.cpp`
* **Edit 1 (`Camera.hpp:155`, direkt nach `SetPositionAndTarget`):**
  ```cpp
      void SetRoll(float rollRad) noexcept { roll_ = std::isfinite(rollRad) ? rollRad : 0.0f; }
      [[nodiscard]] float GetRoll() const noexcept { return roll_; }
      [[nodiscard]] glm::vec3 GetForward() const noexcept {
          const glm::vec3 d{target_ - position_};
          const float len{glm::length(d)};
          return (len > 1e-6f) ? (d / len) : glm::vec3{0.0f, 0.0f, -1.0f};
      }
      [[nodiscard]] glm::vec3 GetRight() const noexcept {
          const glm::vec3 f{GetForward()};
          const glm::vec3 r{glm::cross(f, glm::vec3{0.0f, 1.0f, 0.0f})};
          const float len{glm::length(r)};
          return (len > 1e-6f) ? (r / len) : glm::vec3{1.0f, 0.0f, 0.0f};
      }
      [[nodiscard]] glm::vec3 GetUp() const noexcept { return glm::cross(GetRight(), GetForward()); }
      void SetClipPlanes(float nearPlane, float farPlane, float minDynamicNear = 0.0005f) noexcept {
          if (std::isfinite(nearPlane) && nearPlane > 0.0f) nearPlane_ = nearPlane;
          if (std::isfinite(farPlane) && farPlane > nearPlane_) farPlane_ = farPlane;
          if (std::isfinite(minDynamicNear) && minDynamicNear > 0.0f) minDynamicNear_ = minDynamicNear;
      }
  ```
  Und in `private:` nach `float pitch_{0.3f};` (`Camera.hpp:170`):
  ```cpp
      float roll_{0.0f};
      float minDynamicNear_{0.0005f};
  ```
* **Edit 2 (`Camera.cpp:216–220`) — BEFORE → AFTER:**
  ```cpp
  // BEFORE:
      viewMatrix_ = glm::lookAt(position_, target_, glm::vec3{0.0f, 1.0f, 0.0f});
      dynamicNear_ = std::max(0.0005f, std::min(nearPlane_, distance_ * 0.01f));
  // AFTER:
      const glm::vec3 forwardDir{SafeNormalize(target_ - position_, glm::vec3{0.0f, 0.0f, -1.0f})};
      glm::vec3 upVec{0.0f, 1.0f, 0.0f};
      if (std::abs(roll_) > 1e-6f) {
          const glm::vec3 right{SafeRightFromForward(forwardDir)};
          const glm::vec3 orthoUp{SafeNormalize(glm::cross(right, forwardDir), upVec)};
          upVec = orthoUp * std::cos(roll_) + right * std::sin(roll_);
      }
      viewMatrix_ = glm::lookAt(position_, target_, upVec);
      dynamicNear_ = std::max(minDynamicNear_, std::min(nearPlane_, distance_ * 0.01f));
  ```
* **Tests (`test_camera.cpp`):** (1) `SetRoll(glm::radians(15.0f))` kippt `viewMatrix` (`view[1][0] != 0`); (2) `SetClipPlanes(0.25f, 2500.0f, 0.25f)` bei `distance = 5.8f` hält `GetNearPlane() == 0.25f`.
* **Verify:** `cmake --build build/Release --target bgl_unit_tests -j && ./build/Release/bgl_unit_tests --gtest_filter="*Camera*"`

### Paket `E2-Spatial` + `E7` — `Quadtree`, `OcclusionBuffer` & `EngineCore` Bounds *(Neon: Low–Medium)*
* **Dateien:** `engine/src/scene/Scene.hpp`, `engine/src/scene/Quadtree.hpp`, `engine/src/scene/Quadtree.cpp`, `engine/src/engine/EngineCore.hpp`, `engine/src/engine/EngineCore.cpp`, `engine/tests/test_quadtree_lod.cpp`
* **Edits:**
  1. `Scene.hpp` (`struct SceneNode`): `bool canOcclude{true};` *(Default `true` erhält bestehende Tests wie `HierarchicalOcclusionCullingAndFrontToBackOrdering`!)*.
  2. `Quadtree.hpp` (`struct QuadtreeItem`): `bool canOcclude{true};`.
  3. `Quadtree.cpp` (`Insert` & `QueryFrustum`):
     * In `Insert`: `item.canOcclude = n->canOcclude && n->instanceTransforms.empty() && !nodeDynamic;`.
     * In `QueryFrustum`: `RasterizeOccluder(...)` nur aufrufen, wenn `item.canOcclude && ndcArea > 0.035f`.
  4. `Quadtree.cpp:240` (`OcclusionBuffer::IsOccluded`) — **BEFORE → AFTER:** *(NDC `[0..1]` API bleibt identisch, damit `OcclusionBufferDirectTileOperationsAndEdgeCases` grün bleibt!)*
     ```cpp
     // BEFORE:
     constexpr float kBias{0.002f};
     return (minZ > maxTileDepth + kBias);
     // AFTER:
     const float bias{std::clamp((1.0f - maxTileDepth) * 0.05f, 1e-5f, 0.002f)};
     return (minZ > maxTileDepth + bias);
     ```
  5. `EngineCore.hpp:190` + `EngineCore.cpp:380–392`:
     * Ergänze `void SetQuadtreeBounds(const core::AABB& bounds) noexcept { quadtreeWorldBounds_ = bounds; }` + Member `core::AABB quadtreeWorldBounds_{{-140.0f, -30.0f, -140.0f}, {140.0f, 50.0f, 140.0f}};`.
     * `void RebuildSpatialIndex(std::optional<core::AABB> customBounds = std::nullopt);`
     * In `RebuildSpatialIndex`:
       ```cpp
       core::AABB bounds{customBounds.value_or(quadtreeWorldBounds_)};
       if (activeScene_->sceneAABB.IsValid()) {
           bounds.Expand(activeScene_->sceneAABB);
       }
       quadtree_ = std::make_unique<scene::Quadtree>(bounds);
       ```
* **Tests (`test_quadtree_lod.cpp`):** (1) Instanced-Node mit riesiger AABB okkludiert kein Objekt dahinter; (2) `OcclusionBuffer::IsOccluded` trennt `z = 200 m` vs `z = 1200 m` bei `near = 0.25, far = 2500` korrekt.
* **Verify:** `cmake --build build/Release --target bgl_unit_tests -j && ./build/Release/bgl_unit_tests --gtest_filter="*Quadtree*:*Occlusion*"`

### Paket `E3` — `bgl::Key` & `Gamepad` *(Neon: Low)*
* **Dateien:** `engine/include/bgl/Input.hpp`, `engine/src/engine/InputBackendSdl.cpp`, `engine/src/core/Gamepad.hpp`, `engine/src/core/Gamepad.cpp`, `engine/tests/test_input_state.cpp`
* **Edits:**
  1. `bgl::Key` + `ToScancode()`: `RightShift`, `RightCtrl`, `RightAlt`, `Comma`, `Period`, `Slash`, `Minus`, `Equal`, `Grave`, `KpEnter` direkt vor `Count` ergänzen.
  2. `Gamepad`: `enum class GamepadButton` (`South, East, West, North, LeftShoulder, RightShoulder, Start, Back, DpadUp, DpadDown, DpadLeft, DpadRight`), `prevState_` in `SetRawState()` sichern, und ergänzen:
     * `IsButtonPressed(btn)` / `IsButtonReleased(btn)` / `IsButtonDown(btn)`
     * `JustConnected()` / `JustDisconnected()`
     * `static float ApplyAxisDeadzone(float val, float dz) noexcept`
     * `static float ApplySteeringCurve(float axis, float deadzone, float expo) noexcept` *(für 1D-Lenkung weiter ungeglättetes `leftStick.x` nutzen, nicht `smoothedMove`!)*
* **Verify:** `cmake --build build/Release --target bgl_unit_tests -j && ./build/Release/bgl_unit_tests --gtest_filter="*Input*:*Gamepad*"`

### Paket `E2-Render` — `SceneLightingUniforms` & `pbr.wgsl` + Test-Sync *(Neon: Medium)*
* **Dateien:** `engine/src/gpu/Uniforms.hpp`, `engine/tests/test_rendering_features.cpp`, `engine/src/gpu/Pipeline.hpp`, `engine/src/gpu/PipelineRender.cpp`, `engine/src/gpu/shaders/pbr.wgsl`
* **Edit 1 (`Uniforms.hpp:124–126`):**
  ```cpp
      glm::vec4 renderParams{7.0f, 0.0015f, 1.0f, 0.0f}; // x = envMipCount, y = shadowBias, z = aoIntensity, w = opaqueMipMax
      glm::vec4 horizonFogColor{0.76f, 0.81f, 0.74f, 54.0f};   // xyz = linear haze color, w = startDistanceM
      glm::vec4 horizonFogParams{0.0085f, 0.56f, 28.0f, 1.0f}; // x = density, y = maxBlend, z = heightFadeTopM, w = heightFadeEnabled
      glm::vec4 styleParams{0.42f, 0.0f, 1.0f, 0.0f};          // x = dayEmissiveScale, y = rimLightStrength, z = foliageWindScale, w = shadowFillBoost
  };
  static_assert(sizeof(SceneLightingUniforms) == 6496, "SceneLightingUniforms must be 6496 bytes");
  ```
* **Edit 2 (`test_rendering_features.cpp:782–787` — ZWINGEND!):**
  ```cpp
      EXPECT_EQ(sizeof(gpu::SceneLightingUniforms), 6496u);
      EXPECT_EQ(alignof(gpu::SceneLightingUniforms), 16u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, weatherParams), 6384u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, cameraPos), 6400u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, lightDir), 6416u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, renderParams), 6432u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, horizonFogColor), 6448u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, horizonFogParams), 6464u);
      EXPECT_EQ(offsetof(gpu::SceneLightingUniforms, styleParams), 6480u);
  ```
* **Edit 3 (`Pipeline.hpp` & `PipelineRender.cpp`):**
  * In `Pipeline.hpp` (`public:` nach `SetWeatherTime`):
    ```cpp
    struct HorizonFogConfig {
        glm::vec3 color{0.76f, 0.81f, 0.74f};
        float startDistance{54.0f};
        float density{0.0085f};
        float maxBlend{0.56f};
        float heightFadeTop{28.0f};
        bool heightFadeEnabled{true};
    };
    struct StyleConfig {
        float daytimeEmissiveScale{0.42f};
        float rimLightStrength{0.0f};
        float foliageWindScale{1.0f};
        float shadowFillBoost{0.0f};
    };
    void SetHorizonFog(const HorizonFogConfig& cfg) noexcept { horizonFog_ = cfg; }
    [[nodiscard]] const HorizonFogConfig& GetHorizonFog() const noexcept { return horizonFog_; }
    void SetStyleConfig(const StyleConfig& cfg) noexcept { styleConfig_ = cfg; }
    [[nodiscard]] const StyleConfig& GetStyleConfig() const noexcept { return styleConfig_; }
    ```
  * In `PipelineRender.cpp` (beim Füllen von `sl`): `sl.horizonFogColor`, `sl.horizonFogParams`, `sl.styleParams` befüllen und an `shadowPass_.Render(...)` `windStrength_ * styleConfig_.foliageWindScale` übergeben.
* **Edit 4 (`pbr.wgsl`):**
  * `SceneLightingUniforms` (`pbr.wgsl:20–21`): ergänze `horizonFogColor : vec4<f32>,`, `horizonFogParams : vec4<f32>,`, `styleParams : vec4<f32>,`.
  * Wind (`pbr.wgsl:147`): `sceneLighting.weatherParams.z * sceneLighting.styleParams.z`.
  * Tag-Emissive (`pbr.wgsl:801`): `mix(sceneLighting.styleParams.x, 2.05, eveningFactor);`.
  * Nach `var finalColor = directLighting + ambientDiffuse + ambientSpecular + emissive;` (`pbr.wgsl:955`):
    ```wgsl
        if (sceneLighting.styleParams.w > 0.001) {
            let skyFill = vec3<f32>(0.55, 0.72, 0.95) * sceneLighting.styleParams.w * max(0.35 + 0.65 * N.y, 0.25);
            finalColor += baseColor.rgb * skyFill * (1.0 - metallic) * ao;
        }
        if (sceneLighting.styleParams.y > 0.001) {
            let rimTerm = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.2);
            let rimLight = rimTerm * sceneLighting.styleParams.y * (0.4 + 0.6 * max(dot(N, sunL) * 0.5 + 0.5, 0.0));
            finalColor += mix(baseColor.rgb, vec3<f32>(0.82, 0.92, 1.0), 0.55) * rimLight;
        }
    ```
  * Horizont-Fog (`pbr.wgsl:1000–1002`):
    ```wgsl
        let fogStart = sceneLighting.horizonFogColor.w;
        let fogDensity = sceneLighting.horizonFogParams.x;
        let fogMax = sceneLighting.horizonFogParams.y;
        let fogHeightTop = sceneLighting.horizonFogParams.z;
        let heightWeight = select(1.0, smoothstep(fogHeightTop, -2.0, in.worldPos.y), sceneLighting.horizonFogParams.w > 0.5);
        let horizonFog = clamp((1.0 - exp(-max(horizonDist - fogStart, 0.0) * fogDensity)) * heightWeight, 0.0, fogMax);
        let hazeBase = select(sceneLighting.horizonFogColor.rgb, vec3<f32>(0.48, 0.54, 0.62), weatherMode == 1.0);
        finalColor = mix(finalColor, hazeBase * max(diurnalAmbientScale, vec3<f32>(0.35)), horizonFog);
    ```
* **Verify:** `node engine/scripts/compile_shaders_spirv.mjs && python3 engine/scripts/check_shader_sync.py && cmake --build build/Release --target bgl_unit_tests -j && ./build/Release/bgl_unit_tests --gtest_filter="*RenderingFeatures*"`

### Paket `E3-Sky` — `bgl::gpu::Skybox`: Biom-Farben & Wolken-Zeit *(Neon: Medium)*
* **Dateien:** `engine/src/gpu/Skybox.hpp`, `engine/src/gpu/Skybox.cpp`, `engine/src/gpu/shaders/skybox.wgsl`
* **Edits:**
  1. `Skybox.hpp`: `SkyboxUniforms` (`20–24`) von `112` auf **`144` Bytes** erweitern:
     `glm::vec4 zenithColor{0.11f, 0.32f, 0.78f, 0.49f};` (`xyz` = zenith, `w` = coverageBias) + `glm::vec4 horizonColor{0.52f, 0.71f, 0.92f, 0.0f};` (`xyz` = horizon, `w` = cloudTimeSec) + `static_assert(sizeof(SkyboxUniforms) == 144)`.
     Methoden: `SetForceProcedural(bool force)`, `SetProceduralStyle(glm::vec3 zenith, glm::vec3 horizon, float coverageBias)`, `AdvanceCloudTime(float dt)`.
  2. `Skybox.cpp:253`: `const bool useCubemap = !forceProcedural_ && hasCustomCubemap_;` (`uniforms.params.z = useCubemap ? 1.0f : 0.0f;`). *(Ohne dieses Flag überdeckt die 128×128-IBL-Cubemap von `EngineCore` den prozeduralen Wolkenhimmel!)*
  3. `skybox.wgsl:1–6, 98–118`: `SkyboxUniforms` synchron erweitern; `rayleighZenith = ubo.zenithColor.rgb;`, `rayleighHorizon = mix(ubo.horizonColor.rgb, vec3<f32>(1.15, 0.48, 0.22), twilight);`, `coverageBias = select(ubo.zenithColor.w, 0.32, ...)`, `cloudProj` um `vec2<f32>(ubo.horizonColor.w * 0.012, ubo.horizonColor.w * 0.005)` verschieben.
* **Verify:** `node engine/scripts/compile_shaders_spirv.mjs && python3 engine/scripts/check_shader_sync.py`

### Paket `E4-Shadow` — `OnRenderShadow`-Hook *(Neon: Medium)*
* **Dateien:** `ShadowPass.hpp/.cpp`, `Pipeline.hpp`, `PipelineRender.cpp`, `EngineCore.hpp/.cpp`
* **Edits:**
  1. `ShadowPass.hpp`: `#include <functional>`; `Render(...)` letzter Parameter `const std::function<void(rhi::RenderPassEncoder&, const glm::mat4&)>& extraCasters = {}`.
  2. `ShadowPass.cpp:293`: `if (!extraCasters && !dirty_ && ...)` und direkt vor `pass.End()` (`ShadowPass.cpp:456`): `if (extraCasters) { extraCasters(pass, lightViewProj_); }`.
  3. `Pipeline.hpp` + `PipelineRender.cpp:300`: `RenderShadowPass` leitet `extraCasters` weiter.
  4. `EngineCore.hpp` + `EngineCore.cpp:241`: `virtual void OnRenderShadow(rhi::RenderPassEncoder& shadowPass, const glm::mat4& lightViewProj) {}` per Lambda übergeben.
  * **KRITISCHER VERTRAG:** Im `OnRenderShadow` ist `shadowMap` Write-Target → Custom-Shadow-Pipelines dürfen **nicht** `GetSceneGlobalsBindGroup()` binden!

### Paket `E5` — `bgl::audio::SoundEngine` *(Neon: Low)*
* **Dateien:** `engine/src/audio/SoundEngine.hpp`, `engine/src/audio/SoundEngine.cpp`
* **Edits:**
  1. `SoundEngine.hpp`: `PlaySound2D(id, filePath, loop=false, volume=1.0f, pitch=1.0f)`, `SetPitch(id, pitch)`, `SetVolume(id, volume)`, `IsPlaying(id)`.
  2. `SoundEngine.cpp`: Gemeinsame `PlaySoundInternal(..., const glm::vec3* pos3d, bool loop, float volume, float pitch)`; **Cleanup-Cap (`SoundEngine.cpp:81`) von `16` auf `32` erhöhen**; miniaudio-Dateiprüfung (`std::filesystem::is_regular_file`) beibehalten; bei `!pos3d`: `ma_sound_set_spatialization_enabled(sound.get(), MA_FALSE)`; `ma_sound_set_volume` & `ma_sound_set_pitch` (geclampt `[0.0f..4.0f]` bzw. `[0.1f..4.0f]`); `#else` No-Op-Stubs für `BGL_PLATFORM_WASM` pflegen.

### Paket `E4-CMake` — CMake-Gerüst & Layering-Guard *(Neon: Low)*
* **Dateien:** `CMakeLists.txt`, `engine/scripts/check_layering.py`, neu: `3d-racer/CMakeLists.txt`, `3d-racer/src/sim/RacerTypes.hpp`, `3d-racer/tests/test_smoke.cpp`
* **Edit 1 (`CMakeLists.txt` nach `add_subdirectory(game)`):**
  ```cmake
  option(BUILD_RACER "Build 3D Arcade Racer prototype" ON)
  if(BUILD_RACER)
      add_subdirectory(3d-racer)
  endif()
  ```
* **Edit 2 (`engine/scripts/check_layering.py:114` analog zu `game_sim_dir`):** Prüfe auch `ROOT.parent / "3d-racer" / "src" / "sim"` gegen `forbidden_in_sim`.
* **Edit 3 (`3d-racer/CMakeLists.txt`, analog zu `game/CMakeLists.txt`):**
  ```cmake
  find_package(nlohmann_json REQUIRED)

  add_library(racer_sim STATIC
      src/sim/ConfigLoader.cpp
      src/sim/TrackSpline.cpp
      src/sim/ArcadeCar.cpp
      src/sim/RaceSession.cpp
      src/sim/RaceWorld.cpp
  )
  target_include_directories(racer_sim PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>)
  target_link_libraries(racer_sim PUBLIC bgl::core nlohmann_json::nlohmann_json)

  if(NOT EMSCRIPTEN)
      find_package(PNG REQUIRED)
      add_executable(3d_racer
          src/app/main.cpp
          src/app/RacerApp.cpp
          src/app/InputRouter.cpp
          src/app/ChaseCamController.cpp
          src/app/SaveManager.cpp
          src/app/ConfigHotReload.cpp
          src/render/TrackMeshBuilder.cpp
          src/render/TrackPass.cpp
          src/render/BeachTerrainPass.cpp
          src/render/OceanPass.cpp
          src/render/SkidmarkPass.cpp
          src/render/RacerVfx.cpp
          src/render/RacerAudio.cpp
          src/render/MinimapPass.cpp
          src/render/RacerHud.cpp
      )
      target_link_libraries(3d_racer PRIVATE racer_sim bgl::engine PNG::PNG)

      if(BGL_BUILD_TESTING)
          find_package(GTest REQUIRED)
          add_executable(racer_sim_tests
              tests/test_smoke.cpp
              tests/test_track_spline.cpp
              tests/test_arcade_car.cpp
              tests/test_race_session.cpp
          )
          target_link_libraries(racer_sim_tests PRIVATE racer_sim GTest::gtest_main)
          include(GoogleTest)
          gtest_discover_tests(racer_sim_tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
      endif()
  endif()
  ```
* **Verify:** `python3 engine/scripts/check_layering.py && cmake --build build/Release --target racer_sim_tests -j && ctest --test-dir build/Release -R racer_sim`

---

## 3. UI- & WebGPU-Optimierungen (`UI-1..3`, `WGPU-1..3`)

### 3.1 `bgl::ui` Verbesserungen (`UI-1` bis `UI-3`)

1. **`UI-1` — Staged Loading, Anti-Flicker & Shimmer *(Neon: Low)*:**
   * `UiContext.hpp:340` (`PersistentLoadingState`): ergänze `float delayShowSec{0.12f}; float minVisibleSec{0.45f}; bool hideRequested{false};`.
   * `UiOverlays.cpp:190` (`EmitLoadingScreenOverlay`): Wenn `loadingState_.elapsedSec < loadingState_.delayShowSec`, sofort `return;`.
   * `HideLoadingScreen(bool immediate)`: Wenn `!immediate && elapsedSec < delayShowSec + minVisibleSec`, setze `hideRequested = true` statt sofort `alpha = 0`; `TickAnimations(dt)` fadet erst nach `minVisibleSec` auf `0.0f`.
   * `ui.wgsl` (auf Fortschrittsbalken in `Mode 0`/`Mode 2`): `let shimmer = exp(-pow(fract(in.uv.x * 0.5 - ubo.sdfParams.w * 0.9) - 0.5, 2.0) * 48.0) * 0.22;` + `compile_shaders_spirv.mjs`.
2. **`UI-2` — `tabularDigits` & `uiScale` *(Neon: Low)*:**
   * `UiTextShaper.hpp:37` (`TextShapeOptions`) & `UiTypes.hpp:37` (`TextStyle`): `bool tabularDigits{false};`.
   * **`UiTextShaper.cpp:323–325` (KRITISCH — Fast-Path BEFORE → AFTER):**
     ```cpp
     // BEFORE:
     if (!options.wordWrap && options.maxLines == 0 && options.align == TextAlign::Left &&
         std::abs(options.lineHeightScale - 1.0f) < 1e-4f && std::abs(options.letterSpacing) < 1e-4f &&
         !options.richText) {
     // AFTER:
     if (!options.wordWrap && options.maxLines == 0 && options.align == TextAlign::Left &&
         std::abs(options.lineHeightScale - 1.0f) < 1e-4f && std::abs(options.letterSpacing) < 1e-4f &&
         !options.richText && !options.tabularDigits) {
     ```
   * In `ShapeSingleSpan`: `maxDigitAdv` über `'0'..'9'` ermitteln; jede Ziffer zentriert in `[cursorX, cursorX + maxDigitAdv * scale]` platzieren.
3. **`UI-3` — `skewX` (`-12°` Boost-Balken), `Mode 7` Kreis-Clip & Tweens *(Neon: Medium)*:**
   * `UiTypes.hpp:69–76` (`UiVertex`): `float extra{0.0f};` ergänzen.
   * `UiGpu.cpp:364–371`: `vertAttrs` von `6` auf `7` erweitern (`{.format = rhi::VertexFormat::Float32, .offset = offsetof(UiVertex, extra), .shaderLocation = 6}`).
   * `ui.wgsl`: `@location(6) extra : f32` an `VertexInput`/`VertexOutput`; im `vs_main` `pos.x -= in.uv.y * in.extra` (für `-12°`: `extra = -0.21f` im Mode `0`/`2`); im `fs_main` `Mode == 7`: `let r = length(in.uv - vec2<f32>(0.5)) * 2.0; if (r > 1.0) { discard; }` + `1 px` AA-Rand über `fwidth(r)`. Danach `compile_shaders_spirv.mjs`.
   * `UiWidget::PulseScale` / `Shake` (`DRIFT +PTS`, `COMBO LOST`) + `UiContext::MoveFocus` / `ActivateFocused`.

### 3.2 WebGPU- & RHI-Optimierungen (`WGPU-1` bis `WGPU-3`)

1. **`WGPU-1a` — `P-07` (`hasTransmissiveItems_`) + `P-09` (`4 m`-Buckets) *(Neon: Low)*:**
   * `Pipeline.hpp:520,802`, `Pipeline.cpp:122`, `PipelineRender.cpp:367,489`: `bool hasTransmissiveItems_{false};` pro Frame zurücksetzen und nur bei `transmissionFactor > 0.001f` auf `true` setzen.
   * `EngineCore.cpp:270`: `HasTransparentItems()` → `HasTransmissiveItems()`.
   * `PipelineRender.cpp:542–543`: `std::floor(a.distance * 5.0f)` → `std::floor(a.distance * 0.25f)` (`4 m` Buckets) + `isDoubleSided` vor `materialIndex` sortieren.
2. **`WGPU-1b` — `P-10` `pbr.wgsl` Texture-Fetch Early-Out *(Neon: Low)*:**
   * `pbr.wgsl:635–656`: Lade zuerst nur `baseColorTexture` (wenn `(flags & 1u) != 0u`), prüfe sofort `if (matUbo.alphaMode == 1u && baseColor.a < matUbo.alphaCutoff) { discard; }` und `if ((flags & 256u) != 0u) { return baseColor; }`, und sample die übrigen 7 Texturen nur, wenn ihr jeweiliges Flag-Bit (`2u, 4u, 8u, 16u, 32u, 64u, 128u`) gesetzt ist. Danach `compile_shaders_spirv.mjs && check_shader_sync.py`.
3. **`WGPU-1c` — `R-06` Zero-Copy `WriteTexture` + `R-10` Safe Callbacks & `5 s` Timeout *(Neon: Low)*:**
   * `WebGpuResources.cpp:319–349`: Entferne `if ((srcRowBytes % 256u) == 0u)` inkl. `std::vector<std::byte> staged(...)` → immer direkt `wgpuQueueWriteTexture(...)`.
   * `WebGpuBackend.cpp:159–164` & `:348–354`: `i < 1000` → `i < 50000` (`5,0 s`).
   * `WebGpuBackend.cpp:308,317`: `BackendHealth` per `std::shared_ptr` kapseln statt rohem `health_.get()`.
4. **`WGPU-1d` *(v0.2, Neon: Medium)*:** `P-01` (`envCubemapGeneration_` Sync zu `Skybox`), `P-02` (`clampLinearSampler_` an `@binding(7)` in `SceneGlobals_BGL` `7 → 8` für `brdfLutTexture` & `opaqueColorTexture`).
5. **`WGPU-2` *(v0.2, Neon: Medium)*:** `P-06` 2-Frame `CpuRing`, `P-12` Batched `EncodeGpuMipChain`, `S-01`/`PP-16` AgX-Linear & Dither nach FXAA.
6. **`WGPU-3` *(v0.3–v0.4, Neon: High)*:** `RenderBundle` für statische Track-/Terrain-Draws, Reverse-Z (`C-05`), WASM (`R-07`/`R-16` + WebAudio).

---

## 4. `racer_sim` Exakte C++-Header-Verträge (`3d-racer/src/sim/` — Pakete `S1–S4`)

### Paket `S1` — `RacerTypes.hpp` & `ConfigLoader` *(Neon: Low)*
* **`RacerTypes.hpp`** enthält ausschließlich POD-Structs (nur `<glm/glm.hpp>`, `<array>`, `<vector>`, `<string>`, `<cstdint>`):
  * `enum class BarrierType : uint8_t { None = 0, ConcreteCyanWhite, MetalGuardrail, ConcreteWithRail };`
  * `enum class DriftState : uint8_t { NormalGrip = 0, DriftInitiation, ActiveDrift, DriftExitBoost, WallSlide, Airborne };`
  * `enum class ExitBoostTier : uint8_t { None = 0, Mini, Super, Ultra };`
  * `struct TrackControlPoint { glm::vec3 pos{}; float width{14.0f}; float bankDeg{0.0f}; bool curbLeft{false}; bool curbRight{false}; BarrierType barrierLeft{BarrierType::ConcreteCyanWhite}; BarrierType barrierRight{BarrierType::ConcreteCyanWhite}; bool isElevatedBridge{false}; };`
  * `struct BoostPadDef { float sStart{0.0f}; float sEnd{0.0f}; float dCenter{0.0f}; float halfWidth{1.6f}; };`
  * `struct TrackThemeDef` (Himmel, Fog, Sonnenrichtung, Ozean-Aktivierung, Biom-ID) + `struct TrackPropPlacement` (Prefab-Name, `pos`, `yawDeg`, `scale`, `tint`).
  * `struct CarControlInput` (`steer`, `throttle`, `brake`, `driftHeld`, `driftPressed`, `brakeTapped`, `boostPressed`, `boostHeld`, `lookBack`, `respawnHeld`).
  * `struct ArcadeCarState` (inkl. getrenntem `trackGroundY`, `carY`, `verticalVel`, `s`, `d`, `yawRad`, `velAngleRad`, `slipAngleDeg`, `speedMs`, `speedKmh`, `gear`, `rpm01`, `boostPercent`, `boostActive`, `exitBoostTier`, `driftState`, `driftDir`, `pendingDriftPts`, `totalDriftPts`, `comboMult`, `wheelSpinRad[4]`, `frontSteerVisualRad`, `chassisPitchRad`, `chassisRollRad`, `onCurb`, `inWallSlide`, `wallHitAngleDeg`, `lastBoostPadId`).
  * `enum class SimEventType : uint8_t { CountdownTick, CountdownGo, StartBoost, GearShift, DriftBank, ComboLost, BoostIgnite, ExitBoost, BoostPad, WallSoftScrape, WallHardImpact, CheckpointSplit, WrongWayChanged, LapComplete, RaceFinish };`
  * `struct SimEvent { SimEventType type; float value0{0.0f}; float value1{0.0f}; int32_t intVal{0}; };`
* **`ConfigLoader`:** `LoadCarConfig(path)` & `LoadTrackDef(path)` liefern `bgl::core::Result<T>`, prüfen `std::isfinite` für alle Floats, `width >= 6.0f`, `controlPoints.size() >= 6`, `gearTopSpeedsKmh` streng monoton steigend.

### Paket `S2` — `TrackSpline` (`TrackSpline.hpp/.cpp`, `test_track_spline.cpp`) *(Neon: Medium)*
* **Methoden:**
  * `bgl::core::Result<void> Build(const std::vector<TrackControlPoint>& points, const std::vector<BoostPadDef>& boostPads);`
  * `[[nodiscard]] float GetTotalLength() const noexcept;`
  * `[[nodiscard]] float WrapS(float s) const noexcept;`
  * `[[nodiscard]] float SignedDeltaS(float fromS, float toS) const noexcept;` (`d = WrapS(toS - fromS); return (d >= 0.5f * L) ? (d - L) : d;`)
  * `[[nodiscard]] TrackSample EvaluateAtS(float s) const noexcept;` (`pos, tangent T, up U, right R, width, curvature kappa, curbLeft/Right, barrierLeft/Right, isElevatedBridge`)
  * `[[nodiscard]] TrackProjection ProjectPoint(const glm::vec3& worldPos, float hintS = -1.0f) const noexcept;` (`s, d, trackY, sample, distSq`)
  * `[[nodiscard]] int32_t CheckBoostPad(float prevS, float currS, float d) const noexcept;` (Index oder `-1`)
* **Mathematik:** Centripetal Catmull-Rom ($\alpha = 0.5$) mit Barry-Goldman-Pyramide → 2-Pass-Resampling auf $\Delta s \approx 1.0\text{ m}$ (`N = max(16, floor(L))`).
* **Rechtshändiges Frame:** `flatRight = normalize(cross(T, worldUp))`, `flatUp = cross(flatRight, T)`, Banking um `T`: `R = flatRight * cos(bankRad) - flatUp * sin(bankRad)`, `U = cross(R, T)`.
* **Überkreuzungs-Schutz:** Im Fenster `[hintS - 40 m .. hintS + 40 m]` (mod $L$) gewichtete Distanz `dx*dx + dz*dz + 4.0f * dy*dy`; bei `hintS < 0` oder `bestDistSq > 900.0f` Lookup im `25 m × 25 m` **2D-Spatial-Grid** ($O(1)$).
* **Tests:** Geschlossenheit ($p(0) == p(L)$), `dot(T,U)≈0`, `SignedDeltaS`, **Achter-Überkreuzungs-Test** (`y = 0` vs `y = 12 m` trennt beide Ebenen fehlerfrei).

### Paket `S3` — `ArcadeCar` (`ArcadeCar.hpp/.cpp`, `test_arcade_car.cpp`) *(Neon: Medium)*
* **Koordinaten-Konvention (glTF `-Z` Vorwärts, Y-Up):**
  * `ForwardXZ(yaw) = { std::sin(yaw), 0.0f, -std::cos(yaw) }`, `RightXZ(yaw) = { std::cos(yaw), 0.0f, std::sin(yaw) }`, Chassis-Quat `glm::angleAxis(-yaw, {0,1,0})`.
  * `beta = WrapAnglePi(psi - theta)`.
* **Physik (`Step(float dt, const CarControlInput& in, const TrackSpline& track, std::vector<SimEvent>& outEvents)`):**
  * **Längsdynamik:** $a_\text{drive} = a_\text{base}(1 - (v/v_\text{max})^{\gamma}) \cdot \text{throttle}$ (`22.0`, `1.35`, Bremse `-34.0`, Coast `-5.5`), 6-Gang-Automatik mit `-8 km/h` Hysterese (`SimEvent::GearShift`).
  * **Drift-FSM:** `NormalGrip` → `DriftInitiation (0.14 s)` ab `v >= 90 km/h` & `|steer| >= 0.35` bei (`brakeTapped || throttleLift || driftHeld`) → `ActiveDrift` (Countersteer-Assist klemmt `|beta| <= 40°`, `speedRetention = 0.92`, Switch-Fenster `0.85 s`, Multiplikator `×1..×5`) → `DriftExitBoost` (`Mini 0.6s/+12`, `Super 1.5s/+22`, `Ultra 2.8s/+32 km/h`) ↔ `WallSlide`.
  * **`WallSlide` & Anti-Stuck:** `|d| <= width/2 - 1.05 m`; Streifer (`<= 25°`, `6 %/s` Verlust, Combo bleibt, `CLOSE!` bei `< 1.4 m`) vs. harter Einschlag (`> 25°`, `speed *= 0.65`, `0.25 s` Cooldown, `ComboLost`); Anti-Stuck (`speedKmh < 5.0` an Bande `> 1.5 s` oder `respawnHeld >= 0.6 s`) → Reset in Spurmitte bei `45 km/h`.
  * **`Airborne`-Vorbereitung:** `trackGroundY` getrennt von `carY` & `verticalVel` (v0.1: `carY = trackGroundY`).
  * **3D-Chassis & Räder:** Projektion auf gebanktes `U_track` + `SpringDamper1D` (Nick `-1.8°/+2.2°`, Wank `±3.2°`, Curb-Heave), `wheelSpinRad[0..3]` (hinten `×1.35` im Drift), `frontSteerVisualRad = clamp(-beta * 0.65 + steer * 0.15, -26°, +26°)`.
* **Tests:** FSM-Übergänge, `|beta| <= 40°`, `DriftSwitch`, `WallSlide`, **10.000-Tick-Zufalls-Fuzz-Test ohne `NaN`**.

### Paket `S4` — `RaceSession` & `RaceWorld` (`test_race_session.cpp`) *(Neon: Medium)*
* **Start:** `s = 2.0 m`, `lap = 1`, `sectorMask = 0b00`, Countdown `2.7 s` (Start-Boost `[-0.25..+0.08 s]` → `+22 km/h`).
* **Sub-Tick-Gates (`0.001 s` Genauigkeit):** Tore bei `0.33 L`, `0.66 L`, `0.00 L`; `delta = SignedDeltaS(prevS, currS)`; Übertritt bei `distToGate > 0 && distToGate <= delta` → Restzeitanteil `1.0 - distToGate/delta` sauber übertragen; Ziel zählt nur bei `sectorMask == 0b11`.
* **Wrong-Way:** `dot(ForwardXZ(psi), tangent) < -0.35f` für `> 0.60 s`.
* **`RaceWorld::ResetRace()`:** Setzt `ArcadeCar`, `RaceSession`, Events in-place zurück (`< 50 µs`, 0 Allokationen).
* **Tests:** `3 × LapTime == TotalTime` (`< 1 ms`), Rückwärts-Anti-Shortcut, Start-Boost-Fenster, deterministischer Reset.

---

## 5. App-Subsysteme (`3d-racer/src/app/` — Pakete `A1–A3`)

### Paket `A1` — `InputRouter` & `HapticMixer`
* **`controls.json`:** Bindings für Keyboard + Gamepad.
* **Substep-Latching & `100 ms`-Buffer:** Verhindert verlorene Tasten bei `240 FPS` und Mehrfach-Auslösung bei `30 FPS` (`boostBufferSec_ = 0.10f`, nach Zündung sofort geleert).
* **Keyboard-Lenk-Ramp:** `6.5 / s` rein, `9.0 / s` zurück zur Mitte, `13.0 / s` Gegenlenken.
* **Gamepad-Shaping:** `ApplySteeringCurve(pad.leftStick.x, 0.12f, 1.40f)`, `ApplyAxisDeadzone(triggers, 0.05f)`, Brake-Tap ab `brake >= 0.35f`.
* **`FocusLost`-Schutz:** Bei `SDL_WINDOWEVENT_FOCUS_LOST` / `MINIMIZED` / `uiWantsKeyboard` / `gamepad.JustDisconnected()` → `ResetTransientInput()` + Wechsel auf `Paused`.
* **`HapticMixer` (`20 Hz` HID-Throttle):** Kombiniert Curb (`18 Hz` Puls), Drift-Grip, WallSlide und One-Shot-Peaks an `Gamepad::Rumble()`.

### Paket `A2` — `ChaseCamController`, `SaveManager` & `ConfigHotReload`
* **`ChaseCamController`:** `camYaw` (`70 %` $\theta$ + `30 %` $\mathbf{T}(s)$, `7.5 rad/s`), Boden-Clipping-Schutz (`camPos.y >= trackY + 0.85 m`), v0.2+ `overheadBoxes_` Ray-Clamp (`core::AABB::Intersects`), `fov = 60° + 8°*speed01 + 10°*boostBlend`, `roll = clamp(-betaCam * 0.06, ±2.5°)`, Trauma²-Shake.
* **`SaveManager`:** Atomares Schreiben (`records.json.tmp` → `std::filesystem::rename` → `records.json`).
* **`ConfigHotReload` (`F5`):** Prüft `last_write_time` alle `0.5 s` auf `coupe.json` & `tracks/*.json`; baut bei Track-Änderung `TrackSpline` → `TrackMeshBuilder` → `BeachTerrainPass` → `OceanPass` neu auf.

### Paket `A3` — `RacerApp : public bgl::engine::EngineCore` (`RacerApp.*`, `main.cpp`)
* **Staged Loading (`LoadStage`):** `TrackData → TrackMesh → TerrainAndOcean → PrefabBatch (max. 2 .glb/Frame) → AudioAndVfx → ActivateWorld → Done` treibt `ui_.UpdateLoadingProgress(...)` bei 60 FPS!
* **Pflicht-Init-Sequenz (`RacerApp::Initialize()`):**
  1. `ShaderManager::Instance().SetShaderDirectory(...)` + `EngineCore::Initialize(coreCfg)` (`sampleCount = 4`, `1280×720`).
  2. `ActivateScene(masterScene, "coral_coast")` *(zwingend vor `SetClipPlanes`!)*.
  3. `SetQuadtreeBounds({{-1500, -50, -1500}, {1500, 300, 1500}})` + `RebuildSpatialIndex()`.
  4. `showBoundingBoxes_ = false; showSelectionBoundingBox_ = false; pipelineManager_.SetRayTracingEnabled(false);`
  5. `GetCamera().SetClipPlanes(0.25f, 2500.0f, 0.25f);`
  6. Beach-Preset (`skybox_.SetForceProcedural(true)`, `SetHorizonFog`, `SetStyleConfig`, `oceanPass_.SetEnvironmentCubemap(...)`, `PostProcessPass`: `ssr=false, grain=0, chroma=0, ACES`) aus [`ai-instructions-grafik-sound.md`](ai-instructions-grafik-sound.md) §3.7 setzen.
* **Runtime-Loop (`120 Hz` + Alpha-Interpolation):** `kFixedDt = 1/120`, `kMaxFrameDt = 0.10`, `kMaxSubsteps = 8`, `visualPos = mix(prev, curr, alpha)`, `visualRot = slerp(prev, curr, alpha)`, partielles `carRoot_->UpdateTransforms()` + `++activeScene_->transformVersion_`.
* **CLI-Flags:** `--headless`, `--frames N`, `--screenshot path.png`, `--backend vulkan|webgpu`, `--no-focus-pause`, plus `InstallCrashHandler()`.
* **Dev-Overlays:** `F3` Telemetrie (`ScopedTimer`, MemoryTracker), `F4` Live-Tuning-Drawer (`TuningPanel` + `Save coupe.json`), `F5` Track-Reload.

---

## 6. JSON-Schema `data/cars/coupe.json` & Verifikation

```json
{
  "id": "drift_coupe_01",
  "name": "Azure GT Coupe",
  "physics": {
    "topSpeedNormalKmh": 235.0, "topSpeedBoostKmh": 295.0,
    "baseAccelMs2": 22.0, "accelCurveExponent": 1.35,
    "brakeDecelMs2": 34.0, "coastDecelMs2": 5.5,
    "gearTopSpeedsKmh": [55.0, 98.0, 142.0, 188.0, 232.0, 295.0],
    "gearDownHysteresisKmh": 8.0, "carHalfWidthM": 1.05, "wheelRadiusM": 0.34
  },
  "drift": {
    "minEntryKmh": 90.0, "abortSpeedKmh": 70.0, "minSteerToInitiate": 0.35,
    "initiationDurationSec": 0.14, "minAngleDeg": 18.0, "maxAngleDeg": 40.0,
    "speedRetention": 0.92, "switchWindowSec": 0.85, "maxComboMultiplier": 5,
    "exitBoostTiersSec": [0.6, 1.5, 2.8],
    "exitBoostSpeedKmh": [12.0, 22.0, 32.0],
    "exitBoostDurationSec": [0.4, 0.7, 1.0]
  },
  "boost": {
    "minActivationPercent": 33.3, "drainPerSec": 18.5, "driftChargeBasePerSec": 16.0,
    "closeWallDistM": 1.4, "closeWallChargeBonus": 0.5, "curbChargeBonus": 0.25,
    "padChargePercent": 20.0, "startBoostImpulseKmh": 22.0
  },
  "wallSlide": { "softImpactMaxDeg": 25.0, "softSpeedLossPerSec": 0.06, "hardImpactSpeedMult": 0.65, "respawnStuckSec": 1.5 },
  "camera": { "chaseDistM": 5.8, "chaseHeightM": 2.15, "lookAheadM": 6.0, "lookHeightM": 1.05, "fovBaseDeg": 60.0, "fovTopSpeedAddDeg": 8.0, "fovBoostAddDeg": 10.0, "maxRollDeg": 2.5 }
}
```

### Verbindliche Gesamt-Verifikation (nach jedem Meilenstein)
```bash
node engine/scripts/compile_shaders_spirv.mjs
python3 engine/scripts/check_shader_sync.py
python3 engine/scripts/check_layering.py
node game/tools/validate_glb.mjs 3d-racer/assets/models/*/*.glb
cmake --build build/Release -j$(nproc)
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
task format
./build/Release/3d_racer --headless --frames 120 --screenshot /tmp/racer_v01.png --backend vulkan
./build/Release/3d_racer --headless --frames 120 --screenshot /tmp/racer_wgpu.png --backend webgpu
```
