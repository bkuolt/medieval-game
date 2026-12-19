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

Damit beim Implementieren keine versteckten Engine-Fallen auftreten, gelten **exakt diese 5 geprüften Fakten**:

1. **UI in `EngineCore`-Subklassen läuft über `bgl::ui::UiContext` (NICHT `bgl::gui`!):**
   - `bgl::gui::CreatePanel(...)` funktioniert nur mit `bgl::Engine` (`bgl::App`), nicht in einer direkten `EngineCore`-Subklasse (`activeUiContext` wäre dort `nullptr`).
   - `MedievalApp` besitzt daher wie [`engine/tools/asset_inspector/Application.hpp`](../engine/tools/asset_inspector/Application.hpp) direkt ein `bgl::ui::UiContext hudUi_{}`, initialisiert es in `Initialize()`, füttert SDL2-Events über `hudUi_.ProcessSdlEvent(ev)`, prüft `hudUi_.WantsMouse()` vor Terrain-Klicks und rendert es in `OnRenderOverlay(swapchainPass)`!
2. **SDL2-Event-Loop direkt in `MedievalApp::Run()`:**
   - `EngineCore` besitzt keine eigene `PollEvents()`-Schleife (`bgl::Input` gehört zu `bgl::Engine`).
   - `MedievalApp` implementiert die schlanke `SDL_PollEvent`-Schleife + `SDL_GetKeyboardState(nullptr)` (für glattes `WASD`/`Q`/`E`/`Shift`) analog zu [`engine/tools/asset_inspector/Application.cpp`](../engine/tools/asset_inspector/Application.cpp).
3. **`bgl::core::Camera` um `SetTarget` & `SetDistance` ergänzen (`P01`):**
   - [`engine/src/core/Camera.hpp`](../engine/src/core/Camera.hpp) hat aktuell `SetYawPitch` und `SetPositionAndTarget`, aber noch **kein** `SetTarget()` / `SetDistance()`. In `P01` werden diese 2 Einzeiler sauber in `Camera.hpp` ergänzt.
4. **`Quadtree`-Rebuild nach dynamischem Gebäudebau (`P01` / `P06`):**
   - `EngineCore::UpdateSimulation()` ruft nur `quadtree_->Refit()` auf (fügt keine neuen Nodes ein!).
   - Sobald `P05` das Dorf spawnt oder `P06` ein neues Haus platziert, muss `RebuildSpatialIndex()` in `EngineCore` den `Quadtree` mit festen Tal-Grenzen (`[-140, -30, -140]` bis `[+140, +50, +140]`) neu mit `activeScene_->rootNodes` befüllen!
5. **Unabhängige Per-Siedler-Animation über geklonte Skeleton-Nodes (`P05`):**
   - `Skin::ComputeJointMatrices` liest `scene.allNodes[joints[j]]->worldTransform`. Teilen sich mehrere Siedler dieselben Joint-Nodes, bewegen sich alle identisch!
   - Deshalb klont `PrefabRegistry::InstantiatePrefab("villager", ...)` für jeden Siedler seine eigene Skelett-Node-Unterhierarchie in `targetScene.allNodes`, legt einen eigenen `Skin`-Eintrag mit geoffsetteten `joints[j]` an und bindet nur die `Mesh`-Geometrie (`std::shared_ptr<scene::Mesh>`) geteilt ein.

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
  1. Die 2 fehlenden Setter in `Camera.hpp`, die 2 Render-Hooks + `RebuildSpatialIndex()` in `EngineCore` und `GetSceneGlobalsBindGroup*()` in `PipelineManager` ergänzen.
  2. `game/CMakeLists.txt` für `medieval_sim` + `medieval_game` aktivieren.
  3. `MedievalApp` mit eigener `SDL_PollEvent` + `SDL_GetKeyboardState`-Schleife implementieren (`--backend auto|vulkan|webgpu`, `--headless`, `--validation`, `--frames N`).
  4. `PrefabRegistry` lädt `.glb` einmalig via `FastGltfLoader`, überträgt `cpuImages` + `materials` (inkl. Image-Index-Offset) einmalig pro Prefab-Typ in die Master-`Scene`, teilt `std::shared_ptr<scene::Mesh>` und ruft `PrepareScene` + `RebuildSpatialIndex` auf.
  5. RTS-Kamera nach [04 – Gameplay](./04_gameplay_ecs_und_systeme.md#4-rts-aufbaukamera-medievalapp-auf-bglcorecamera).
- **Verifikation:** `python3 engine/scripts/check_layering.py && cmake --build build/Release -j$(nproc) && ./build/Release/medieval_game` zeigt `bakery.glb` + `villager.glb` gemeinsam unter RTS-Kamera.

### `P02` – `256×256` Tal-Terrain & `terrain.wgsl`
- **Dateien:** `game/src/sim/TerrainWorld.hpp/.cpp`, `engine/src/gpu/shaders/terrain.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `engine/scripts/compile_shaders_spirv.mjs`, `game/src/render/TerrainPass.hpp/.cpp`
- **Exakte Schritte:**
  1. `TerrainWorld` mit `ComputeValleyHeight`, `HeightAt`, `NormalAt` und `256×256` RGBA8-Splatmap (`PaintRoad`) gemäß [03 – Welt & Terrain](./03_welt_terrain_und_physik.md).
  2. `terrain.wgsl` (`RGBA16Float`, `Depth24Plus`, `4× MSAA`) exakt nach [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md) einbauen + in `ShaderManager.cpp` (`#embed`) und `compile_shaders_spirv.mjs` (SPIR-V) registrieren.
  3. `TerrainPass` rendert `4×4` Chunks per `Frustum::IntersectsAABB` in `OnRenderOpaque`.
- **Verifikation:** `node engine/scripts/compile_shaders_spirv.mjs --check`, Tal rendert unter `--backend vulkan --validation` und `--backend webgpu` mit Schatten.

### `P03` – Flusswasser (`water.wgsl`), Kaminrauch (`SmokeAnchor`) & Auswahlring (`selection_ring.wgsl`)
- **Dateien:** `engine/src/gpu/shaders/water.wgsl`, `engine/src/gpu/shaders/selection_ring.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `engine/scripts/compile_shaders_spirv.mjs`, `game/src/render/WaterPass.hpp/.cpp`, `game/src/render/Overlay3D.hpp/.cpp`
- **Exakte Schritte:**
  1. `WaterPass` zeichnet das Bach-Mesh (`Y = -0.8 m`) mit vorgespeicherter `bedDepth` im Vertex in `OnRenderTransparent` (keine MSAA-Depth-Konflikte).
  2. `Overlay3D` zeichnet `selection_ring.wgsl` (4 goldene Bogen-Segmente) am Boden; `selectedNode_` aktiviert Engine-`RenderSelectionOutline`.
  3. `PrefabRegistry` merkt sich die lokale Position jedes Child-Nodes namens `"SmokeAnchor"` (in `bakery.glb` & `stonemason.glb` vorhanden) und speist damit `SpriteRenderer::SubmitBillboard` für aufsteigenden Rauch mit Wind-Drift.
- **Verifikation:** Bach mit Uferschaum, Kaminrauch und Auswahlring laufen ohne Validation-Errors.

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
  1. `RayFromNdc`, `IntersectRayTerrain` (8× Binary Search) & `IntersectRayBuilding` (`AABB::Intersects`).
  2. `GameHud` nutzt **`bgl::ui::UiContext`** direkt (einmalig aufgebaut in `Initialize()`, `Sync()` aktualisiert nur Texte/Sichtbarkeit, `hudUi_.WantsMouse()` blockt Terrain-Klicks!): Top-Leiste (Wetter `Sonne`/`Regen`, Tageszeit-Slider `0..24h`, `F3`-Stats), Bau-Dock (`Auswahl`, `Straße`, `Wohnhaus`), Gebäude-Inspektor.
  3. Im Modus `Straße`: Mauszug malt `PaintRoad` auf Splatmap & `NavGrid`; im Modus `Wohnhaus`: grüner/roter `cottage_thatch`-Ghost (`[R]` dreht `90°`), Klick platziert Haus + `RebuildSpatialIndex()`.
- **Verifikation:** Alle Interaktionen funktionieren flüssig im SDL2-Fenster ohne UI-Durchklicken.

### `P07` – Visueller Feinschliff & Qualitäts-Audit
- **Exakte Schritte:**
  1. Licht/Bloom auf [`game/pics/`](../game/pics/) abstimmen (`Environment::MediterraneanCourtyard`, Sonnen-Azimut `42°`, Elevation `40°`, Bloom-Threshold `0.95`, Regen-Pfützen auf Erdwegen).
  2. `python3 engine/scripts/check_layering.py && ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest`.
  3. Smoke-Run unter `--backend vulkan --validation` und `--backend webgpu`; `F3`-Budget prüfen (`<= 120` Draw Calls, `<= 350.000` Tris, `<= 16.6 ms` Frame-Zeit).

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
