# 09 – Erster Prototyp („Lebendiges Dorf-Diorama v0.1“): Reviewter Detail-Blueprint

> **Navigation:** [← 08 – Ideen & Konzepte](./08_ideen_und_konzepte.md) · [Master-Übersicht](../Plan.md) · [Asset-Status (`assets.md`)](./assets.md) · [07 – Alle Arbeitspakete (`T01`–`T14`)](./07_implementierungsplan_arbeitspakete.md) · [Game-Ordner](../game/README.md) · [Engine-Doku](../engine/README.md)

Dieses Dokument ist der **unabhängig gegen den realen `engine/`-Code geprüfte Detail-Blueprint** für den ersten spielbaren Prototypen auf Basis der **`bgl`-Engine (`engine/`, SDL2 + Vulkan/WebGPU)**.  
Ziel ist **maximaler visueller „Wow“-Faktor im Stil von [`game/pics/`](../game/pics/)** ([`ingame_preview.png`](../game/pics/ingame_preview.png)) bei minimalem Code-Scope.

---

## 1. Ausgangslage & Bereits vorhandene Assets

- **Engine (`engine/`):** `EngineCore`, `Vulkan 1.3` + `wgpu-native`, `2048×2048` PCF-Schatten (`ShadowPass`), `Skybox` mit Tageszeit, `PostProcessPass` (GTAO, 5-Mip HDR Bloom, ACES/Neutral Tonemapping), `outline.wgsl`, `SpriteRenderer` (3D-Billboards), `FastGltfLoader` (inkl. `LOD0..LOD3`), `Quadtree`, `Weather::Rain`, `bgl::ui::UiContext` (Retained SDF-UI).
- **Bereits vorhandene 18 Spiel-`.glb`-Modelle & alle 10 PNG-Texturen** (Detailstatus in [`assets.md`](./assets.md), alle `.glb` per `validate_glb.mjs` validiert):
  - **Gebäude (4):** `bakery.glb` (`SmokeAnchor`), `windmill.glb` (`SailWheel`), `watermill.glb` (`WaterWheel`), `stonemason.glb` (`SmokeAnchor`)
  - **Charakter (1):** `villager.glb` (`3.716` Tris, `socket_carry`, Clips `Idle`, `Walk`, `WalkCarry`, `Work`)
  - **Natur (13):** `apple_tree.glb`, `oak_tree.glb`, `pine_tree.glb`, `birch_tree.glb`, `berry_bush.glb`, `forest_fern.glb`, `river_reeds.glb`, `sunflower_clump.glb`, `wildflower_cluster.glb`, `wheat_field.glb`, `vegetable_patch.glb`, `flower_billboard_clump.glb` (`36` Tris!), `grass_billboard_clump.glb` (`36` Tris!)
  - **Texturen (`game/assets/textures/`, 10/10 fertig via `gen_textures.py`):** `terrain_grass.png`, `terrain_dirt.png`, `terrain_cobble.png`, `terrain_rock.png`, `billboard_grass_tuft.png`, `billboard_wildflower.png`, `particle_smoke.png`, `particle_rain_drop.png`, `particle_spark.png`, `selection_ring.png`
- **Für Prototyp v0.1 fehlen nur noch 2 `.glb`-Dateien:** `cottage_thatch.glb` und `wooden_bridge.glb`.

---

## 2. Kritische Engine-Integrationsregeln (Aus Code-Review von `engine/`)

Damit beim Implementieren **kein günstiges KI-Modell raten oder Engine-Dateien suchen muss**, gelten exakt diese **7 geprüften Engine-Verträge** inklusive Copy-Paste-Patches:

1. **UI in `EngineCore`-Subklassen über `bgl::ui::UiContext` + `engine::FeedUiSdlEvent` (`UiContext` hat KEIN `ProcessSdlEvent`!):**
   - `bgl::gui::CreatePanel(...)` funktioniert nur mit `bgl::Engine` (`bgl::App`).
   - `MedievalApp` hält stattdessen direkt `bgl::ui::UiContext hudUi_{}` + `bgl::ui::UiInputState uiInput_{}` (`#include "ui/UiContext.hpp"`, `#include "engine/InputBackend.hpp"`):
     ```cpp
     // Initialize(): Swapchain-Format + sampleCount = 1!
     hudUi_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(), 1);
     hudUi_.SetAccentColor(glm::vec3{0.85f, 0.62f, 0.22f}); // Nimmt glm::vec3!

     // Frame-Loop vor Picking:
     uiInput_.BeginFrame();
     while (SDL_PollEvent(&ev)) {
         engine::FeedUiSdlEvent(ev, uiInput_);
         if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_RESIZED &&
             ev.window.data1 > 0 && ev.window.data2 > 0) {
             gpuContext_.Resize(uint32_t(ev.window.data1), uint32_t(ev.window.data2));
             pipelineManager_.GetPostProcessPass().InvalidateBindGroup();
         }
         // ... weitere SDL-Events ...
     }
     hudUi_.Update(dt, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_);
     if (!hudUi_.WantsMouse()) { /* Picking / Bau-Klick */ }

     // Overrides in MedievalApp:
     void OnPrepareOverlay() override { hudUi_.SetBackdropTextureView(pipelineManager_.GetUiBackdropView()); }
     void OnRenderOverlay(rhi::RenderPassEncoder& pass) override { hudUi_.Render(pass, gpuContext_.GetWidth(), gpuContext_.GetHeight()); }
     ```
2. **Direkte `SDL_PollEvent` + `SDL_GetKeyboardState(nullptr)` Schleife in `MedievalApp`:**
   - `EngineCore` besitzt keine eigene `PollEvents()`-Schleife; Kamera (`SetMode`/`SetTarget`/`SetDistance`/`SetYawPitch`) wird mit unskaliertem `dt` gesteuert; `EngineCore::UpdateSimulation(dt)` ruft `SyncCameraAndListener()` (`camera_.Update(aspect)`) danach **automatisch** auf!
3. **Verbindliche 3 kleine Engine-Vorbereitungs-Patches (`P01`):**
   - [`engine/src/core/Camera.hpp`](../engine/src/core/Camera.hpp):
     ```cpp
     void SetTarget(const glm::vec3& target) noexcept { target_ = target; }
     void SetDistance(float distance) noexcept { distance_ = std::clamp(distance, 0.1f, 2000.0f); }
     ```
   - [`engine/src/gpu/Pipeline.hpp`](../engine/src/gpu/Pipeline.hpp) (public):
     ```cpp
     [[nodiscard]] rhi::BindGroupLayoutHandle GetSceneGlobalsBindGroupLayout() const noexcept { return sceneGlobalsBgl_.Get(); }
     [[nodiscard]] rhi::BindGroupHandle GetSceneGlobalsBindGroup() const noexcept { return sceneGlobalsBindGroup_.Get(); }
     ```
   - [`engine/src/engine/EngineCore.hpp`](../engine/src/engine/EngineCore.hpp) (`public` `RebuildSpatialIndex`, `protected` 2 Render-Hooks) & `EngineCore.cpp::Render()` (`OnRenderOpaque(hdrPass, frameView)` direkt nach `RenderOpaqueScene`, `OnRenderTransparent(transparentPass, frameView)` direkt vor `spriteRenderer_.Render3D(...)`):
     ```cpp
     void RebuildSpatialIndex() {
         if (!activeScene_) return;
         core::AABB bounds{.minBound = {-140.0f, -30.0f, -140.0f}, .maxBound = {140.0f, 50.0f, 140.0f}};
         quadtree_ = std::make_unique<scene::Quadtree>(bounds);
         quadtree_->InsertNodes(activeScene_->rootNodes);
         cachedQuadtreeNodeCount_ = quadtree_->GetNodeCount();
         lastQuadtreeTransformVersion_ = activeScene_->transformVersion_;
     }
     ```
4. **RHI-Enums, Vertex-Layout & Shader-Regel (`P02` / `P03`, extrem wichtig!):**
   - `rhi::DepthStencilState` nutzt **`.format = rhi::Format::Depth24Plus`** und **`.depthCompare = rhi::CompareOp::Less`** (bzw. `CompareOp::LessEqual`) – das Enum heißt `CompareOp` (NICHT `CompareFunction`), Blend-Preset ist `rhi::BlendState::AlphaBlend()`.
   - **`terrain.wgsl` verwendet ein eigenes `TerrainVertexInput` (`@location(0..3)` matching `core::Vertex`, Stride `96`, Offsets `0/16/32/48`)** – niemals `VertexInput` aus `common/uniforms.wgsl` (würde `@location(6..9)` Instancing erwarten!).
   - **`WebGpuBackend` (`--backend webgpu`) kompiliert neue `.wgsl` direkt; `VulkanBackend` (`--backend vulkan`) verlangt `.spv` (`naga-wasm`)!** Deshalb im Prototyp neue Shader zuerst mit `--backend webgpu` entwickeln & verifizieren, und in `MedievalApp::Initialize()` `gpu::ShaderManager::Instance().SetShaderDirectory(...)` auf `engine/src/gpu/shaders` setzen (inkl. Repo-Root/Fallback-Check!).
5. **Kritische `PipelineScene.cpp:517`-Regel in `PrefabRegistry::PrepareScene`:**
   - `PrepareScene` überspringt Texturen mit `i >= scene.gpuTextures.size()`! Nachdem `PrefabRegistry` neue `cpuImages` in `targetScene` kopiert hat, **zwingend `targetScene.gpuTextures.resize(targetScene.cpuImages.size());`** aufrufen vor `pipelineManager_.PrepareScene(targetScene)`.
6. **Unabhängige Per-Siedler-Animation über geklonte Skeleton-Nodes (`P05`):**
   - `Skin::ComputeJointMatrices` liest `scene.allNodes[joints[j]]->worldTransform`. Deshalb klont `PrefabRegistry::InstantiatePrefab("villager", ...)` für jeden Siedler seine Skelett-Node-Hierarchie in `targetScene.allNodes`, legt einen eigenen `Skin`-Eintrag mit geoffsetteten `joints[j]` an und bindet nur `std::shared_ptr<scene::Mesh>` geteilt ein.
7. **Fertige Engine-Helfer statt Eigenbau (`Camera` & `SpriteTexture` & Pfad-Auflösung):**
   - Picking nutzt direkt `camera_.ScreenPointToRay(mouseX, mouseY, width, height)`.
   - Rauch-Textur lädt über `core::NetworkFetcher::FetchSync(...)` → `scene::TextureDecoder::DecodePNG(...)` → `core::SpriteTexture::FromRGBA8(img.rgbaData, img.width, img.height, false, true)` → `spriteRenderer_.SubmitBillboard(...)`.
   - Asset-Pfade über `ResolveAssetPath(rel)` (`rel` oder `"../" + rel`) auflösen.

---

## 3. Visuelles Zielbild & Triangle-Budget (`diorama_01`)

### 3.1 Startdorf-Layout
- **Terrain (`256×256 m`):** Flacher Dorfplatz in der Mitte (`Y = 0`), Bach (`Y = -0.8 m`, Mitte bei `Z ≈ 18 m`) mit Uferschaum und `river_reeds.glb`, überquert von `wooden_bridge.glb` bei `(0, 18)`.
- **Gebäude:** `bakery.glb` `(0, 0)` (Ofenglut + `SmokeAnchor`), `windmill.glb` `(-11, -13)` (`SailWheel`), `watermill.glb` `(11, 14)` (`WaterWheel`), `stonemason.glb` `(-26, -18)` (`SmokeAnchor`), `2× cottage_thatch.glb`, `wheat_field.glb`, `vegetable_patch.glb`.
- **Bewegung & Atmosphäre:** 3–4 `villager.glb` laufen auf der geschwungenen Erdstraße entlang; Wetter-Toggle (`Sonne` ↔ `Regen` mit spiegelnden Weg-Pfützen) und Tageszeit-Slider (`0..24h`).

### 3.2 Performance- & Triangle-Budget (`<= 350.000` Tris / Frame)
- `pipelineManager_.SetLodEnabled(true)` + `SetAutoLodEnabled(true)` aktivieren (`FastGltfLoader` erzeugt automatisch `LOD0..LOD3`).
- Hero-Bäume (`apple_tree`, `oak_tree`, `birch_tree`, `pine_tree` bis `40k` Tris) gezielt (`8–14` Stück) rund ums Dorf platzieren.
- Massen-Bewuchs ausschließlich über `grass_billboard_clump.glb` (`36` Tris!) und `flower_billboard_clump.glb` (`36` Tris!) via `SceneNode::instanceTransforms` instanziieren (`250` Instanzen = nur `9.000` Tris!).

---

## 4. Atomarer Umsetzungsplan (`P01`–`P07`)

### `P01` – `EngineCore`-Prep, `PrefabRegistry` & RTS-Kamera
- **Dateien:** `engine/src/core/Camera.hpp` (`SetTarget`, `SetDistance`), `engine/src/engine/EngineCore.hpp/.cpp` (`OnRenderOpaque`, `OnRenderTransparent`, `RebuildSpatialIndex`), `engine/src/gpu/Pipeline.hpp` (`GetSceneGlobalsBindGroup*()`), `game/CMakeLists.txt`, `game/src/main.cpp`, `game/src/MedievalApp.hpp/.cpp`, `game/src/render/PrefabRegistry.hpp/.cpp`
- **Exakte Schritte:**
  1. Die exakten Patches aus Abschnitt 2 (Punkt 3) in `Camera.hpp`, `EngineCore.hpp/.cpp` und `Pipeline.hpp` einfügen.
  2. `game/CMakeLists.txt` aktivieren (`medieval_sim` vor `if(NOT EMSCRIPTEN)` mit `bgl::core`; `medieval_game` in `if(NOT EMSCRIPTEN)` mit `medieval_sim bgl::engine`).
  3. `MedievalApp` mit eigener `SDL_PollEvent` + `engine::FeedUiSdlEvent` + `SDL_GetKeyboardState`-Schleife implementieren (`--backend auto|vulkan|webgpu`, `--headless`, `--validation`, `--frames N`) und `ShaderManager::Instance().SetShaderDirectory(...)` setzen.
  4. `PrefabRegistry` lädt `.glb` einmalig via `FastGltfLoader`, überträgt `cpuImages` + `materials` (inkl. Image-Index-Offset) in die Master-`Scene`, ruft **`targetScene.gpuTextures.resize(targetScene.cpuImages.size())`**, teilt `std::shared_ptr<scene::Mesh>` und ruft `PrepareScene` + `RebuildSpatialIndex` auf.
  5. RTS-Kamera nach [04 – Gameplay](./04_gameplay_ecs_und_systeme.md#4-rts-aufbaukamera-medievalapp-auf-bglcorecamera).
- **Verifikation:** `python3 engine/scripts/check_layering.py && cmake --build build/Release -j$(nproc) && ./build/Release/medieval_game` zeigt `bakery.glb` + `villager.glb` gemeinsam unter RTS-Kamera.

### `P02` – `256×256` Tal-Terrain & `terrain.wgsl`
- **Dateien:** `game/src/sim/TerrainWorld.hpp/.cpp`, `engine/src/gpu/shaders/terrain.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `game/src/render/TerrainPass.hpp/.cpp`
- **Exakte Schritte:**
  1. `TerrainWorld` mit `ComputeValleyHeight`, `HeightAt`, `NormalAt` und `256×256` RGBA8-Splatmap (`PaintRoad`) gemäß [03 – Welt & Terrain](./03_welt_terrain_und_physik.md).
  2. `terrain.wgsl` (`RGBA16Float`, `Depth24Plus`, `rhi::CompareOp::Less`, `4× MSAA`, eigenes `TerrainVertexInput` `@location(0..3)`) exakt nach [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md#31-terrain-splatmap-pass-terrainwgsl--terrainpass) erstellen; `sunDir` + `lightViewProj` (`GetShadowPass().GetLightViewProjMatrix()`) in `TerrainUniforms` (`160` Bytes) schreiben.
  3. `TerrainPass` rendert `4×4` Chunks per `Frustum::IntersectsAABB` in `OnRenderOpaque`.
- **Verifikation:** `./build/Release/medieval_game --backend webgpu --headless --frames 5` und interaktiv mit `--backend webgpu` rendert Tal mit Schatten (`0` Validation-Errors; für `--backend vulkan` vorher `.spv` über `compile_shaders_spirv.mjs` mit `naga-wasm` + `#embed` in `ShaderManager.cpp` ergänzen).

### `P03` – Flusswasser (`water.wgsl`), Kaminrauch (`SmokeAnchor`) & Auswahlring (`selection_ring.wgsl`)
- **Dateien:** `engine/src/gpu/shaders/water.wgsl`, `engine/src/gpu/shaders/selection_ring.wgsl`, `game/src/render/WaterPass.hpp/.cpp`, `game/src/render/Overlay3D.hpp/.cpp`
- **Exakte Schritte:**
  1. `WaterPass` zeichnet das Bach-Mesh (`Y = -0.8 m`, `bedDepth` in `tangent.x`) in `OnRenderTransparent` (`Depth24Plus`, `depthWriteEnabled = false`, `rhi::CompareOp::LessEqual`, `rhi::BlendState::AlphaBlend()`).
  2. `Overlay3D` zeichnet `selection_ring.wgsl` (`RingUniforms`, `96` Bytes, 4 goldene Bogen-Segmente) am Boden; `selectedNode_` aktiviert Engine-`RenderSelectionOutline`.
  3. `PrefabRegistry` merkt sich die lokale Position jedes Child-Nodes namens `"SmokeAnchor"` (in `bakery.glb` & `stonemason.glb`), lädt `particle_smoke.png` per `NetworkFetcher::FetchSync` + `TextureDecoder::DecodePNG` + `core::SpriteTexture::FromRGBA8` und speist `SpriteRenderer::SubmitBillboard`.
- **Verifikation:** `./build/Release/medieval_game --backend webgpu` zeigt Bach mit Uferschaum, Kaminrauch und Auswahlring mit 0 Validation-Errors.

### `P04` – Fehlende 2 Prototyp-Modelle erzeugen (`cottage_thatch` & `wooden_bridge`)
- **Dateien:** `game/tools/assets/gen_cottage_thatch.py`, `game/tools/assets/gen_wooden_bridge.py` → `game/assets/models/gebaeude/{cottage_thatch,wooden_bridge}.glb`
- **Exakte Schritte:**
  1. `gen_cottage_thatch.py` & `gen_wooden_bridge.py` auf Basis von `medieval_kit.py` per `blender -b -P ...` exportieren (`game/tools/assets/gen_textures.py` und alle 10 Texturen liegen bereits in `game/assets/textures/`).
  2. Alle 20 `.glb`-Modelle per Validator prüfen.
- **Verifikation:** `node game/tools/validate_glb.mjs game/assets/models/*/*.glb` meldet 0 Fehler.

### `P05` – Startdorf, Rotoren & unabhängige laufende `villager.glb`
- **Dateien:** `game/src/render/VillagerAnim.hpp/.cpp`, `game/src/MedievalApp.cpp`
- **Exakte Schritte:**
  1. Startdorf (`diorama_01` aus Abschnitt 3.1) spawnen + Startstraße in Splatmap malen + `RebuildSpatialIndex()`.
  2. `SailWheel` (`windmill.glb`) & `WaterWheel` (`watermill.glb`) kontinuierlich drehen.
  3. 3–4 `villager.glb` mit jeweils **geklonten Skelett-Nodes & eigenem `Skin`** auf der Dorfstraße laufen lassen (`VillagerAnim` evaluiert `Walk`-Clip pro Siedler-ID unabhängig).
- **Verifikation:** Alle Räder drehen, alle 3–4 Siedler laufen unabhängig auf der Straße bei `>= 60 FPS`.

### `P06` – Ray-Picking, Straße malen, Wohnhaus bauen & `UiContext`-HUD
- **Dateien:** `game/src/sim/Picking.hpp/.cpp`, `game/src/sim/NavGrid.hpp/.cpp`, `game/src/render/GameHud.hpp/.cpp`, `game/src/MedievalApp.cpp`
- **Exakte Schritte:**
  1. Direkt `camera_.ScreenPointToRay(mouseX, mouseY, width, height)` + `IntersectRayTerrain` (8× Binary Search) + `IntersectRayBuilding` (`AABB::Intersects`).
  2. `GameHud` nutzt **`bgl::ui::UiContext`** direkt (einmalig aufgebaut in `Initialize()` mit `GetPreferredFormat()`, `sampleCount = 1`, `SetAccentColor(glm::vec3{...})`; Event-Pump über `engine::FeedUiSdlEvent`; `Sync()` aktualisiert nur Texte/Sichtbarkeit; `hudUi_.WantsMouse()` blockt Terrain-Klicks!): Top-Leiste (Wetter `Sonne`/`Regen`, Tageszeit-Slider `0..24h`, `F3`-Stats), Bau-Dock (`Auswahl`, `Straße`, `Wohnhaus`), Gebäude-Inspektor.
  3. Im Modus `Straße`: Mauszug malt `PaintRoad` auf Splatmap & `NavGrid`; im Modus `Wohnhaus`: grüner/roter `cottage_thatch`-Ghost (`[R]` dreht `90°`), Klick platziert Haus + `RebuildSpatialIndex()`.
- **Verifikation:** Alle Interaktionen funktionieren flüssig im SDL2-Fenster ohne UI-Durchklicken.

### `P07` – Visueller Feinschliff & Qualitäts-Audit
- **Exakte Schritte:**
  1. Licht/Bloom auf [`game/pics/`](../game/pics/) abstimmen (`Environment::MediterraneanCourtyard`, Sonnen-Azimut `42°`, Elevation `40°`, Bloom-Threshold `0.95`, Regen-Pfützen auf Erdwegen).
  2. `python3 engine/scripts/check_layering.py && ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest`.
  3. Smoke-Run unter `--backend webgpu --headless` (und nach `compile_shaders_spirv.mjs` mit `naga-wasm` + `ShaderManager.cpp` `#embed` unter `--backend vulkan --validation`); `F3`-Budget prüfen (`<= 120` Draw Calls, `<= 350.000` Tris, `<= 16.6 ms` Frame-Zeit).

---

## 5. Aufwands-Einschätzung & Google-KI-Empfehlung

### Aufwand
- **Gesamt für Prototyp v0.1:** **~1 – 1,5 Tage (~17–19 fokussierte Prompts)**, da `engine/` und 18 validierte `.glb`-Assets bereits fertig im Repo liegen.

### Google-Modell & Thinking Effort (Preis/Leistung)
*(Thinking-Tokens zählen als Output-Tokens – die präzisen Baupläne sparen teures `High`/`XHigh`-Thinking.)*

| Aufgabentyp | Empfohlenes Google-Modell | Thinking Effort | Begründung |
|---|---|---|---|
| **Standard-Umsetzung** (`P01`–`P03`, `P05`–`P07`: C++23, WGSL, `UiContext`) | **Gemini Flash** *(in Antigravity: **Gemini Hydrogen**)* | **`Medium`** *(Sweet Spot)* | Beherrscht C++23, RHI-Lifetimes und WGSL-Bindings zuverlässig bei niedrigen Token-Kosten. |
| **Asset-Skripte** (`P04`: `gen_cottage_thatch.py`, `gen_wooden_bridge.py`) | **Gemini Flash-Lite** *(oder **Gemini Flash**)* | **`Low`** | Extrem günstig; alle Maße & `medieval_kit.py`-Bausteine sind fest vorgegeben. |
| **Nur bei harten Blockern** (Vulkan/WebGPU-Validation-Fehler, Skinning-Bug) | **Gemini Pro** *(in Antigravity: **Gemini Carbon** / **Neon**)* | **`High`** *(max. 1–2 Debug-Turns)* | Gezielter Fallback, falls Flash an einem Grafik-Backend-Detail hängt. |

### Drei Spar-Regeln
1. **Genau ein `P0x`-Paket (bzw. 1 Modul) pro Prompt.**
2. **Nur die betroffenen Plan- & Header-Dateien referenzieren.**
3. **Nach jedem Schritt sofort bauen & testen** (`python3 engine/scripts/check_layering.py && cmake --build build/Release -j$(nproc)`).
