# 07 – Atomarer Implementierungsplan (`T01`–`T14` auf Basis der `bgl`-Engine)

> **Navigation:** [← 06 – UI & Audio](./06_ui_hud_und_audio.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [08 – Ideen & Konzepte](./08_ideen_und_konzepte.md) · [Getting Started](../engine/docs/GETTING_STARTED.md)

Da die **`bgl`-Engine** (`bgl_core`, `bgl_rhi` mit Vulkan 1.3 + `wgpu-native` + `emdawnwebgpu`, `bgl_gpu` mit Shadow/Skybox/PBR/PostFX/Weather/Outlines/Sprites, `bgl_scene` mit `FastGltfLoader`/`Quadtree`/`RayPicker`, `bgl_ui` mit FreeType/HarfBuzz und `bgl_audio` mit `miniaudio`) bereits im Repository integriert und verifiziert ist, entfallen alle Low-Level-Aufbauarbeiten für Windowing, RHI, PBR-Shader, Post-Processing, Text-Rendering und Audio.

Jedes Arbeitspaket enthält **exakte Schritte**, **Fallstrick-Schutz** (damit auch kleine/günstige KI-Modelle nichts raten müssen) und ein **Verifikationskommando**. Fokus ist zunächst **Native SDL2 (`T01`–`T12`)**, gefolgt von **Web/WASM (`T13`)** und **Audit (`T14`)**.

---

## Phase A: Spiel-Target, Multi-Prefab-Scene & RTS-Kamera (Native SDL2)

### `T01` – `game/` CMake-Target, `medieval_sim`-Lib & SDL2-Smoke-Start
- **Dateien:** `game/CMakeLists.txt`, `engine/scripts/check_layering.py`, `game/src/main.cpp`, `game/src/MedievalApp.hpp/.cpp`, `game/src/sim/GameTypes.hpp`
- **Exakte Schritte:**
  1. [`engine/scripts/check_layering.py`](../engine/scripts/check_layering.py) erzwingt für `game/src/sim/` bereits strikte Plattform-Neutralität (keine SDL-, RHI-, GPU-, UI- oder Audio-Includes).
  2. In [`game/CMakeLists.txt`](../game/CMakeLists.txt) `medieval_sim` (`STATIC`, linkt `bgl::core`, außerhalb `if(NOT EMSCRIPTEN)`) und `medieval_game` (`if(NOT EMSCRIPTEN)`, linkt `medieval_sim`, `bgl::engine`) gemäß [00 – Masterplan](./00_masterplan_und_projektstruktur.md) registrieren. Zunächst nur die in `T01` angelegten `.cpp`-Dateien listen.
  3. `MedievalApp` erbt von `bgl::engine::EngineCore`, integriert `SDL_PollEvent` + `SDL_GetKeyboardState(nullptr)` + `engine::FeedUiSdlEvent(ev, uiInput_)` (`#include "engine/InputBackend.hpp"`), setzt `ShaderManager::Instance().SetShaderDirectory(...)` auf `engine/src/gpu/shaders`, parst `--backend auto|vulkan|webgpu`, `--headless`, `--validation`, `--frames N` und lädt als Smoke-Test via `ResolveAssetPath("engine/assets/ToyCar.glb")` (prüft `rel` & `"../" + rel`).
- **Fallstrick-Schutz:** Keine `<SDL2/SDL.h>`-Includes in `sim/`; bei `--headless` muss `EngineCoreConfig::headless = true` gesetzt sein; GLFW niemals verwenden.
- **Verifikation:** `python3 engine/scripts/check_layering.py && cmake --build build/Release -j$(nproc) && ./build/Release/medieval_game --headless --frames 5`.

### `T02` – Multi-Prefab glTF-Registry & RTS-Aufbaukamera
- **Dateien:** `engine/src/core/Camera.hpp` (`SetTarget`, `SetDistance`), `engine/src/engine/EngineCore.hpp/.cpp` (`RebuildSpatialIndex`), `game/src/render/PrefabRegistry.hpp/.cpp`, `game/src/MedievalApp.cpp`
- **Exakte Schritte:**
  1. `SetTarget()` und `SetDistance()` in `Camera.hpp` ergänzen; `EngineCore::RebuildSpatialIndex()` für dynamische `Quadtree`-Updates (`[-140,-30,-140]`..`[140,50,140]`) bereitstellen.
  2. `PrefabRegistry` lädt jedes `.glb` einmalig über `bgl::scene::FastGltfLoader::LoadFromFile` in einen Cache `std::unordered_map<std::string, std::shared_ptr<bgl::scene::Scene>>`.
  3. `InstantiatePrefab(id, targetScene, pos, rotYRad, scale)` klont den Node-Teilbaum mit geteilten `std::shared_ptr<bgl::scene::Mesh>`-Pointern in `targetScene.rootNodes` (und `allNodes`), remappt `materialIndex` + `cpuImages` in `targetScene.materials`, ruft **zwingend `targetScene.gpuTextures.resize(targetScene.cpuImages.size());`** vor `pipelineManager_.PrepareScene(targetScene)` auf und triggert `RebuildSpatialIndex()`. Für wiederholte Natur-Props füllt `AddInstance(id, glm::mat4)` direkt `SceneNode::instanceTransforms`.
  4. RTS-Kamera exakt nach der Formel (Smoothing + Pitch-Kurve `26°..56°`) in [04 – Gameplay](./04_gameplay_ecs_und_systeme.md#4-rts-aufbaukamera-medievalapp-auf-bglcorecamera) mit **unskaliertem `dt`** umsetzen (`EngineCore::UpdateSimulation(dt)` ruft `SyncCameraAndListener()` / `camera_.Update(aspect)` bereits automatisch auf!).
- **Fallstrick-Schutz:** `targetScene.gpuTextures.resize(...)` vor `PrepareScene` niemals vergessen (`PipelineScene.cpp:517` überspringt sonst neue Texturen!); Material-Indizes niemals ungemappt lassen; `SceneNode::scale` für Gebäude uniform `1.0f` halten.
- **Verifikation:** Mehrere Test-`.glb` (`ToyCar.glb`, `Soldier.glb`) erscheinen gemeinsam im SDL2-Fenster; Kamera schwenkt/zoomt auch im Pause-Zustand weich.

---

## Phase B: Terrain, Wasser, Picking & Navigation (`sim/` + `engine/src/gpu/`)

### `T03` – `256×256` Terrain, `4×4` Chunks & dynamische Splatmap (`terrain.wgsl`)
- **Dateien:** `engine/src/engine/EngineCore.hpp/.cpp`, `engine/src/gpu/Pipeline.hpp`, `game/src/sim/TerrainWorld.hpp/.cpp`, `engine/src/gpu/shaders/terrain.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `engine/scripts/compile_shaders_spirv.mjs`, `game/src/render/TerrainPass.hpp/.cpp`
- **Exakte Schritte:**
  1. In `EngineCore` die 2 virtuellen Hooks `OnRenderOpaque(hdrPass, frameView)` und `OnRenderTransparent(transparentPass, frameView)` sowie in `PipelineManager` `GetSceneGlobalsBindGroup()` / `GetSceneGlobalsBindGroupLayout()` ergänzen ([01 – Architektur](./01_architektur_wasm_host.md)).
  2. `TerrainWorld` mit exakter `ComputeValleyHeight`, `HeightAt` (bilinear) und `NormalAt` (zentrale Differenz) aus [03 – Welt & Terrain](./03_welt_terrain_und_physik.md) implementieren; initialisiert `256×256` RGBA8-Splatmap (`Grass`, `Dirt`, `Cobble`, `Rock`) + `PaintRoad(gx, gz, radius)`.
  3. `engine/src/gpu/shaders/terrain.wgsl` exakt nach [02 – Rendering-Pipeline (Abschnitt 3.1)](./02_webgpu_rendering_pipeline.md) erstellen (**eigenes `TerrainVertexInput` `@location(0..3)`**, nicht `VertexInput` mit Instancing `@location(6..9)`!), mit `--backend webgpu` direkt testen und für `--backend vulkan` via `compile_shaders_spirv.mjs` (`naga-wasm`) + `#embed` in `ShaderManager.cpp` registrieren.
  4. `TerrainPass` baut `4×4` Chunks (`65×65` Vertices aus `bgl::core::Vertex`, 96 B, Stride `sizeof(core::Vertex)`), holt `lightViewProj` per `pipelineManager_.GetShadowPass().GetLightViewProjMatrix()`, culls per `Frustum::IntersectsAABB`, lädt dirty Splatmap via `device.WriteTexture` hoch und rendert in `OnRenderOpaque`.
- **Fallstrick-Schutz:** Pipeline-Descriptor muss zwingend `RGBA16Float`, `Depth24Plus` (`depthWriteEnabled = true`, `rhi::CompareOp::Less`, nicht `CompareFunction`!) und `sampleCount = 4` verwenden, sonst Validation-Error!
- **Verifikation:** Unit-Test für `HeightAt` an Chunk-Grenzen, Terrain rendert unter `--backend webgpu` direkt fehlerfrei (sowie unter `--backend vulkan --validation` nach `naga-wasm`/SPIR-V-Compile).

### `T04` – Ray-Picking (`Picking`), `256×256` `NavGrid`, A\* & Bau-/Straßen-Platzierung
- **Dateien:** `game/src/sim/Picking.hpp/.cpp`, `game/src/sim/NavGrid.hpp/.cpp`, `game/src/MedievalApp.cpp`
- **Exakte Schritte:**
  1. In `MedievalApp` direkt `camera_.ScreenPointToRay(mouseX, mouseY, width, height)` nutzen; in `sim/Picking` `RayFromNdc`, `IntersectRayTerrain` (Step `1.0 m` bis `160 m`, 8× Binary Search, `< 4 mm` Fehler) & `IntersectRayBuilding` (`bgl::core::AABB::Intersects`).
  2. `NavGrid` (`256×256`, `Grass=3`, `Road=1`, `Water/Cliff/Building=Blocked`) + 8-Wege-A\* ohne Corner-Cutting (max. `4096` Knoten, Oktile-Heuristik).
  3. Bauplatz-Ghost (grün `[0.35, 1.0, 0.45]` / rot `[1.0, 0.3, 0.3]`, `[R]` dreht `90°`), Straße per Mauszug (Bresenham -> `NavGrid` + `TerrainWorld::PaintRoad`).
- **Fallstrick-Schutz:** Vor jedem Terrain-Klick `hudUi_.Update(...)` und danach `if (hudUi_.WantsMouse()) return;` prüfen; Gebäude-Footprint erst nach Kostenabzug und `CanPlace()`-Prüfung sperren.
- **Verifikation:** GTest-Unit-Tests für A\* (Straße schlägt Gras, kein Corner-Cutting) & Ray-Terrain-Schnitt; Gebäude & Wege interaktiv setzbar.

---

## Phase C: Animation, Wirtschaft & Siedler-Logistik

### `T05` – Per-Siedler-Skinning, `RotatingPart` & `socket_carry`-Attachment
- **Dateien:** `game/src/render/VillagerAnim.hpp/.cpp`
- **Exakte Schritte:**
  1. Jeder Siedler erhält beim Instanziieren **geklonte Skelett-Joint-Nodes** in `targetScene.allNodes` sowie einen eigenen `Skin`-Eintrag mit geoffsetteten `joints[j]` (da `Skin::ComputeJointMatrices` aus `allNodes[joints[j]]->worldTransform` liest!), eigenen Clip (`Idle`, `Walk`, `WalkCarry`, `Work`) und eigene `animTime`.
  2. `VillagerAnim` evaluiert die lokalen Joint-Transforms für den Siedler und berechnet `socketCarryWorld = villagerWorld * boneGlobalTransforms[socketCarryIdx]` (**ohne** `inverseBindMatrices`!) auf das Kind-Prop (`crate_goods` / `wheelbarrow`).
  3. `RotatingPart` rotiert `SailWheel` (Windmühle) und `WaterWheel` (Wassermühle) um ihre lokale Drehachse.
- **Fallstrick-Schutz:** Niemals alle Siedler auf dieselbe globale `Scene::animationTime` zeigen lassen, sonst laufen alle synchron im selben Frame!
- **Verifikation:** Mehrere Siedler (`Soldier.glb` / `villager.glb`) laufen gleichzeitig mit verschiedenen Clips und sauber mitbewegtem Attachment.

### `T06` – Datengetriebene Welt (`items.json`, `buildings.json`, `world_01.json`) & PointLights
- **Dateien:** `conanfile.py` (`nlohmann_json/3.11.3`), `CMakeLists.txt` (`find_package(nlohmann_json REQUIRED)`), `game/assets/data/items.json`, `game/assets/data/buildings.json`, `game/assets/data/world_01.json`, `game/src/sim/WorldLoader.hpp/.cpp`
- **Exakte Schritte:**
  1. `self.requires("nlohmann_json/3.11.3")` in `conanfile.py` ergänzen (liegt bereits im lokalen Conan-Cache) und an `medieval_sim` linken.
  2. `WorldLoader` parst die 3 JSONs strikt aus `std::string_view` / `std::span<const uint8_t>` (plattformneutral für späteres WASM!).
  3. Startgebäude, Startstraßen, Startressourcen und flackernde `bgl::scene::PunctualLight`s (`KHR_lights_punctual`) erzeugen.
- **Verifikation:** `conan install` + Build grün; Unit-Test lädt die 3 JSONs aus Speicher-Strings; Startdorf spawnt komplett datengetrieben.

### `T07` – Produktions-System (`Economy`) & Siedler-Logistik (`Logistics`-FSM)
- **Dateien:** `game/src/sim/Economy.hpp/.cpp`, `game/src/sim/Logistics.hpp/.cpp`, `game/src/sim/SettlementWorld.hpp/.cpp`
- **Exakte Schritte:**
  1. `Economy::Step(simDt)` exakt nach [04 – Gameplay (Abschnitt 3.1)](./04_gameplay_ecs_und_systeme.md) umsetzen (`maxPerGood = 8`).
  2. `Logistics::Step(simDt)` setzt die 5-Zustands-FSM (`Idle -> WalkToPickup -> PickUp -> WalkToDropoff -> DropOff`) mit `reservedOutputs`/`reservedInputs` und Abriss-Fail-Safe um.
  3. Schwerlast (`Logs`, `RawStone`, `CutStone`, `Wheat`) nutzt `wheelbarrow`, sonst `crate_goods`.
- **Fallstrick-Schutz:** Bei Gebäude-Abriss während eines laufenden Transports immer laufende Träger sauber zurücksetzen (`Idle`), um hängende Reservierungen auszuschließen.
- **Verifikation:** GTest prüft Vorab-Reservierung gegen Doppel-Abholung und vollständigen Weizen → Mehl → Brot-Kreislauf.

---

## Phase D: Auswahl-Visuals, Wasser, Wetter, Native UI & Audio

### `T08` – Gebäude-Auswahlring (`selection_ring.wgsl`) & Outline
- **Dateien:** `engine/src/gpu/shaders/selection_ring.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `engine/scripts/compile_shaders_spirv.mjs`, `game/src/render/Overlay3D.hpp/.cpp`
- **Exakte Schritte:**
  1. Selektiertes Gebäude als `EngineCore::selectedNode_` setzen → `PipelineManager::RenderSelectionOutline` (`outline.wgsl`) zeichnet automatisch die Kontur.
  2. `selection_ring.wgsl` (`RGBA16Float`, `4× MSAA`, `Depth24Plus` mit `depthWriteEnabled = false`, `rhi::CompareOp::LessEqual`, `rhi::BlendState::AlphaBlend()`) zeichnet in `OnRenderTransparent` den animierten goldenen Segment-Ring (`RingUniforms`, `96` Bytes) am Boden (`Y = terrainHeight + 0.06 m`).
- **Verifikation:** Selektierte Bäckerei zeigt goldene Kontur + Bodenring (wie `pics/image copy.png`); `RMB`/`Esc` hebt Auswahl auf.

### `T09` – Flusswasser (`water.wgsl`), Kaminrauch & Regen-Atmosphäre
- **Dateien:** `engine/src/gpu/shaders/water.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `engine/scripts/compile_shaders_spirv.mjs`, `game/src/render/WaterPass.hpp/.cpp`, `game/src/MedievalApp.cpp`
- **Exakte Schritte:**
  1. `WaterPass` erzeugt das Fluss-Mesh (`Y = -0.8 m`) mit vorgespeicherter `bedDepth = waterLevel - terrainHeight` im Vertex-`tangent.x` (vermeidet MSAA-Depth-Readback-Fehler!) und rendert in `OnRenderTransparent` (`Depth24Plus`, `depthWriteEnabled = false`, `CompareOp::LessEqual`, `BlendState::AlphaBlend()`).
  2. `SmokeEmitter` der aktiven Häuser/Bäckerei lädt `particle_smoke.png` einmalig via `NetworkFetcher::FetchSync` + `TextureDecoder::DecodePNG` + `core::SpriteTexture::FromRGBA8` und ruft `SubmitBillboard(bgl::core::Billboard{...})` auf `bgl::gpu::SpriteRenderer` auf (Wind-Drift + Skalierung + Fade-Out).
  3. Wetter-Toggle schaltet `pipelineManager_.SetWeatherMode(WeatherMode::Rain / None)` und speist `rainWetness` in `TerrainPass` (`G`-Kanal-Pfützenglanz!).
- **Verifikation:** Bach fließt mit Uferschaum unter der Brücke; Kaminrauch und Regen-Pfützen laufen unter `--backend webgpu` (bzw. `--backend vulkan --validation` nach `.spv`-Build) mit 0 Errors.

### `T10` – Vollständiges Natives Siedlungs-HUD (`bgl::ui::UiContext`)
- **Dateien:** `game/src/render/GameHud.hpp/.cpp`
- **Exakte Schritte:**
  1. Alle Widgets einmalig in `GameHud::Initialize()` über `bgl::ui::UiContext` (`gpuContext_.GetDevicePtr()`, `gpuContext_.GetPreferredFormat()`, `sampleCount = 1`, `SetAccentColor(glm::vec3{...})`, `CreatePanel`, `AddTabs`, `AddButton`, `AddProgress`, `AddSparkline`, `ShowLoadingScreen`) aufbauen.
  2. Event-Loop füttert `uiInput_.BeginFrame()` → `engine::FeedUiSdlEvent(ev, uiInput_)` → `hudUi_.Update(dt, w, h, uiInput_)`. Pro Frame ruft `GameHud::Sync(UiSnapshot)` nur `SetText`/`SetProgress`/`SetEnabled`/`SetVisible` auf, `OnPrepareOverlay()` setzt `hudUi_.SetBackdropTextureView(pipelineManager_.GetUiBackdropView())` und `OnRenderOverlay()` ruft `hudUi_.Render(swapchainPass, w, h)` auf (**niemals** `Clear()` im Render-Loop!).
  3. `F3` schaltet Debug-Telemetry-Panel (`FPS`, `Frame ms`, `Draw Calls`, `Tris`, `Siedler`) um.
- **Verifikation:** Bauen, Straße ziehen, Gebäude pausieren/abreißen und Speed/Wetter steuern funktioniert komplett über das SDL2-HUD; `hudUi_.WantsMouse()` verhindert Durchklicken.

### `T11` – 3D Spatial Audio (`bgl::audio::SoundEngine` / `miniaudio`)
- **Dateien:** `game/src/render/AudioAdapter.hpp/.cpp`, `game/assets/audio/` (Basis-SFX `.wav`)
- **Exakte Schritte:**
  1. `AudioAdapter` konsumiert `std::vector<AudioEvent>` aus `SettlementWorld` und ruft `soundEngine_.PlaySound3D`, `SetEmitterPosition` oder `StopSound` auf.
  2. `EngineCore::SyncCameraAndListener()` aktualisiert den 3D-Listener automatisch; fehlende Audio-Dateien loggen einmalig eine Warnung ohne Abbruch.
- **Verifikation:** `bgl_unit_tests --gtest_filter="*Audio*"` grün; 3D-Panning beim Kamera-Schwenk im SDL2-Build hörbar.

### `T12` – Blender-`bpy`-Pipeline (`asset_template.py`, `medieval_kit.py`, `validate_glb.mjs`) & restliche Assets
- **Dateien:** `game/tools/templates/medieval_kit.py`, `game/tools/assets/gen_*.py`, `game/tools/validate_glb.mjs`, `game/assets/models/**`, `game/assets/textures/**`
- **Exakte Schritte:**
  1. Bestehende Basis (siehe [assets.md](./assets.md): **18 validierte `.glb`-Modelle** inkl. `bakery`, `windmill`, `watermill`, `stonemason`, `villager`, `wheat_field`, `vegetable_patch`, Bäume & Billboards + **alle 10 Texturen** via `gen_textures.py` + `medieval_kit.py` + `validate_glb.mjs`) übernehmen.
  2. Fehlende 11 `.glb`-Modelle (`cottage_thatch.glb`, `wooden_bridge.glb`, `quarry.glb`, `cottage_tile.glb`, `village_well.glb`, `woodcutter_shed.glb`, `rock_01.glb`, `crate_goods.glb`, `wheelbarrow.glb`, `fence_segment.glb`, `lantern_post.glb`) per `blender -b -P game/tools/assets/gen_<asset>.py` ergänzen.
- **Verifikation:** `node game/tools/validate_glb.mjs game/assets/models/*/*.glb` meldet `0` Fehler über alle erzeugten `.glb`-Dateien; Startdorf rendert im Stil von `pics/` (`ingame_preview.png`).

---

## Phase E: Web/WebGPU-Ziel & Gesamt-Audit

### `T13` – Browser-/WebAssembly-Build (`emdawnwebgpu` / `web/`) & Web Audio API
- **Dateien:** `CMakeLists.txt` (`EMSCRIPTEN`-Targets), `engine/profiles/emscripten_wasm`, `engine/src/wasm/`, `web/`
- **Exakte Schritte:**
  1. `medieval_sim` unter Emscripten (`engine/profiles/emscripten_wasm`) kompilieren und gemäß [ADR 0003](../engine/docs/ADR/0003-wasm-emdawnwebgpu-unification.md) über `--use-port=emdawnwebgpu` (oder über `engine/src/wasm/` + `engine/web/js/renderer.js`) in den Browser bringen.
  2. Manifest-Preloader (`manifest.json`), Browser-HUD (`UiSnapshot` / `UiCommand`) und Web Audio API (`PannerNode`) anschließen.
- **Verifikation:** `bash engine/scripts/build_wasm.sh && python3 engine/scripts/serve_web.py` laden das Spiel fehlerfrei im WebGPU-Browser; `node tests/test_web_unit.js` & `node tests/test_webgpu_path.js` bleiben 100 % grün.

### `T14` – Finales Performance-, Sanitizer- & Validation-Audit (Native + Web)
- **Verifikations-Checkliste:**
  - `python3 engine/scripts/check_layering.py && python3 engine/scripts/check_shader_sync.py`
  - `node engine/scripts/compile_shaders_spirv.mjs --check` *(falls `naga-wasm` installiert)*
  - `ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest`
  - `cmake --preset sanitizers && cmake --build build/sanitizers && ctest --test-dir build/sanitizers --output-on-failure -R "Medieval|AllUnitTests"`
  - Headless-Smoke-Run (`--backend vulkan --validation --headless` + `--backend webgpu --headless`)
  - F3-Budgets: `<= 120` Draw Calls, `<= 350.000` Dreiecke/Frame, `<= 16.6 ms` Frame-Zeit (60 FPS).

---

## Verwandte Dokumente
- **Projektstruktur & CMake-Vorlage:** [00 – Masterplan](./00_masterplan_und_projektstruktur.md)
- **System- & Engine-Grundlagen:** [01 – Dual-Target-Architektur](./01_architektur_wasm_host.md) · [Getting Started](../engine/docs/GETTING_STARTED.md)
- **Ideen-Backlog:** [08 – Ideen & Konzepte](./08_ideen_und_konzepte.md)
