# 00 – Masterplan, Referenz-Entscheidungen & Projektstruktur

> **Navigation:** [← Master-Übersicht](../Plan.md) · **Weiter:** [01 – Dual-Target-Architektur](./01_architektur_wasm_host.md) · [07 – Arbeitspakete (`T01`–`T14`)](./07_implementierungsplan_arbeitspakete.md) · [Engine-Architektur](../engine/docs/ARCHITECTURE.md)

> **Zweck dieses Ordners (`/plan`):**  
> Alle Dokumente in diesem Verzeichnis sind als **widerspruchsfreie, maschinenlesbare Baupläne** auf Basis der bereits im Repository vorhandenen **`bgl`-Engine (v1.6.0, C++23)** verfasst. Jedes Arbeitspaket aus [07_implementierungsplan_arbeitspakete.md](./07_implementierungsplan_arbeitspakete.md) baut direkt auf den getesteten Engine-Modulen (`bgl_core`, `bgl_rhi`, `bgl_gpu`, `bgl_scene`, `bgl_ui`, `bgl_audio`, `bgl_engine`) auf.

---

## 1. Verbindliche Produkt- & Technik-Baseline (Abgeglichen mit `pics/` & `bgl`-Engine)

Die Konzeptbilder in [`pics/`](../game/pics/) definieren die verbindliche Vision: Ein lebendiges **3D-Mittelalter-Aufbau- & Siedlungsspiel** (im Stil von *Die Siedler* / *Foundation*).

| Bereich | Verbindliche Festlegung | Begründung |
|---|---|---|
| **Genre & Spielkern** | **3D-Mittelalter-Siedlungsbau & Warenlogistik („Dorf & Stein“)** | Bauen, Produktionsketten (Holz, Stein, Weizen → Mehl → Brot), autonomer Warentransport auf Wegen, lebendiges Dorf. |
| **Primärziel & Zielplattformen** | **Native Linux/Desktop (SDL2) zuerst**, anschließend **WebAssembly + WebGPU** | Schnelles C++23-Debugging, Headless-Smoke-Tests, ASan/UBSan & Vulkan/WebGPU-Validation lokal; plattformneutrale Simulation (`medieval::sim`) hält Web-Ziel sauber offen. |
| **Kamera & Steuerung** | **Frei schwenk- & zoombare RTS-Aufbaukamera** (`WASD` Pan, Mausrad Zoom mit Pitch-Kurve, `MMB`/`RMB`-Drag Orbit, `LMB` Auswählen/Bauen) – **kein Pointer Lock** | Ermöglicht direktes Anklicken von Gebäuden und UI-Buttons wie in [`pics/image copy.png`](../game/pics/image%20copy.png). |
| **Grafikstil** | **Warmes Stylized Low-Poly PBR + Wettereffekte** | Fachwerk, Stroh-/Ziegeldächer, Kaminrauch, weiche Schatten (`ShadowPass`), leichter Regen (`Weather::Rain`) mit nassen Wegen, warme Fenster-/Ofenglut (`Emissive` + `Bloom`). |
| **Sprache & Engine** | **C++23 (`-std=c++23`) + `bgl`-Engine** (`glm`, `fastgltf`, `spdlog`, `freetype`, `harfbuzz`, `miniaudio`, `gtest`) | Nutzt fertige RHI (**Vulkan 1.3** + **`wgpu-native`** + **`emdawnwebgpu`**), PBR/Shadow/IBL/PostFX-Pipeline, `FastGltfLoader`, `Quadtree`, `RayPicker` und Retained SDF-UI. |
| **Windowing & Input** | **SDL2 (nativ)** / **Emscripten HTML5 (Web)** – **GLFW ist strikt verboten** | Vorgabe der `bgl`-Engine (`InputBackendSdl.cpp`, `AGENT_INSTRUCTIONS.md`). |
| **Kollision & Picking** | **Leichtgewichtige eigene Grid- & Ray-Physik** (`256×256` Bau-Grid + Heightmap-Raymarch + `bgl::core::AABB`/Ray-Picking + A*-Pathfinding) | Keine schwere 3D-Physik-Engine nötig; deterministisch und sofort kompatibel mit Native & WASM. |
| **UI & Audio** | **Nativ:** `bgl::ui::UiContext` (Retained SDF-UI via `engine::FeedUiSdlEvent`) + `bgl::audio::SoundEngine` (`miniaudio`)<br>**Web:** HTML5/CSS-Overlay-HUD + Web Audio API (`PannerNode`) | Nativ zero-dependency im Fenster gerendert (direkt in `EngineCore`-Subklassen ohne `bgl::Engine`-Wrapper); Web nutzt DOM-/Audio-Brücke. |
| **Koordinatensystem** | **Rechtshändig, Y-Up** (`+X` rechts/Ost, `+Y` oben, `-Z` vorwärts/Nord), **1 Unit = 1 Meter**, WebGPU/Vulkan Clip-Depth `Z ∈ [0, 1]` | Einheitlich für glTF 2.0, `glm::perspective` (`GLM_FORCE_DEPTH_ZERO_TO_ONE` / Engine-Kamera), WGSL-Shader und Blender-Export. |

---

## 2. Verbindliche CMake- & Conan-2.x-Konfiguration (Bestandteil von `bgl`-Engine)

Dependencies werden deterministisch über [`conanfile.py`](../conanfile.py) und [`conan.lock`](../conan.lock) verwaltet (`fastgltf/0.7.2`, `glm/1.0.3`, `spdlog/1.15.3`, `libpng/1.6.59`, `libjpeg-turbo/3.2.0`, `libwebp/1.6.0`, `ktx/4.4.2`, `miniaudio/0.11.25`, `freetype/2.13.2`, `harfbuzz/11.4.1`, `vulkan-headers/1.4.357.0`, `vulkan-memory-allocator/3.3.0`, `gtest/1.17.0`). Für die JSON-Weltdaten (`T06`) wird **`nlohmann_json/3.11.3`** (bereits im lokalen Conan-Cache vorhanden) ergänzt.

### Architektur- & Layering-Regeln ([`engine/scripts/check_layering.py`](../engine/scripts/check_layering.py))
1. Alle Spiel- & Engine-Quellen nutzen `bgl::core::Result<T>` (`std::expected<T, std::string>`) ohne Exceptions über Modulgrenzen.
2. `engine/include/bgl/` darf **niemals** `<vulkan/vulkan.hpp>`, `<webgpu/webgpu.h>` oder `<SDL2/SDL.h>` einbinden.
3. Direkte RHI-/Backend-Header sind strikt auf `engine/src/rhi/` beschränkt.
4. Die Spiel-Simulation (`game/src/sim/`) darf **niemals** SDL2-, RHI-, GPU-, UI- oder Audio-Header einbinden (`engine/scripts/check_layering.py` prüft dies direkt mit; maximal `"core/Types.hpp"` + STL/`glm`/`nlohmann_json`) und keine Filesystem-Pfade erzwingen, damit derselbe C++23-Code nativ und im Browser läuft.
5. `bgl::core` und `bgl::engine` exportieren über `bgl_common_settings` bereits `engine/src` als Public-Include-Pfad (`#include "engine/EngineCore.hpp"`, `"engine/InputBackend.hpp"`, `"ui/UiContext.hpp"` funktionieren in `game/` direkt ohne manuelle Pfad-Hacks).
6. Shader-Änderungen an `pbr.wgsl` / `uniforms.wgsl` müssen weiterhin `python3 engine/scripts/check_shader_sync.py` bestehen. Neue Spiel-WGSL-Shader (`terrain.wgsl`, `water.wgsl`, `selection_ring.wgsl`) laufen mit `--backend webgpu` direkt aus `.wgsl`; für `--backend vulkan` ist vorab `node engine/scripts/compile_shaders_spirv.mjs` (erfordert `naga-wasm`) + `#embed`-Registrierung in `ShaderManager.cpp` erforderlich.

### Verbindlicher `game/CMakeLists.txt`-Block für `T01` (plattformneutral für `medieval_sim`)
```cmake
add_library(medieval_sim STATIC
    src/sim/TerrainWorld.cpp
    src/sim/NavGrid.cpp
    src/sim/Picking.cpp
    src/sim/Economy.cpp
    src/sim/Logistics.cpp
    src/sim/WorldLoader.cpp
    src/sim/SettlementWorld.cpp
)
target_include_directories(medieval_sim PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_link_libraries(medieval_sim PUBLIC bgl::core)

if(NOT EMSCRIPTEN)
    add_executable(medieval_game
        src/main.cpp
        src/MedievalApp.cpp
        src/render/PrefabRegistry.cpp
        src/render/TerrainPass.cpp
        src/render/WaterPass.cpp
        src/render/Overlay3D.cpp
        src/render/VillagerAnim.cpp
        src/render/AudioAdapter.cpp
        src/render/GameHud.cpp
    )
    target_link_libraries(medieval_game PRIVATE medieval_sim bgl::engine)
endif()
```
*(Hinweis: Zu Beginn in `T01` zunächst nur die bereits existierenden `.cpp`-Dateien eintragen und mit jedem Arbeitspaket `T02`–`T11` die jeweilige neue `.cpp` ergänzen, damit der Build nach jedem Paket grün bleibt!)*

---

## 3. Projektstruktur (Klare Trennung: `engine/` vs. `game/` vs. `plan/`)

```text
medieval-game/
├── README.md                           # Schlankes Projekt-Portal
├── Plan.md / Fragen.md                 # Master-Übersicht & offene Startfragen
├── CMakeLists.txt / CMakePresets.json  # Root-Build (add_subdirectory(engine) + add_subdirectory(game))
├── conanfile.py / conan.lock           # Gemeinsame Conan-2.x-Abhängigkeiten
├── Taskfile.yml                        # Task-Runner (build, test, check-layering, validate-assets)
│
├── engine/                             # === SAUBER GEKAPSELTE bgl-ENGINE (v1.6.0) ===
│   ├── CMakeLists.txt                  # Baut bgl_core..bgl_engine, asset_inspector, samples, bgl_unit_tests
│   ├── VERSION / LICENSE / Doxyfile / lsan.supp / AGENT_INSTRUCTIONS.md / CHANGELOG.md
│   ├── include/bgl/                    # Öffentliches C++23-SDK (App, Engine, Entity, Gui, Input, Settings, Sprite)
│   ├── src/                            # core/, rhi/, gpu/ (+ shaders/ + spirv/), scene/, ui/, audio/, engine/, wasm/
│   ├── third_party/wgpu-native/        # Native WebGPU-Runtime
│   ├── tools/asset_inspector/          # Engine-Asset-Inspektor (asset_inspector)
│   ├── samples/                        # Engine-Minimalbeispiele (01..03)
│   ├── tests/                          # Engine-Testsuite (bgl_unit_tests) + Web/WebGPU-Tests
│   ├── scripts/                        # check_layering.py, check_shader_sync.py, compile_shaders_spirv.mjs, build_wasm.sh
│   ├── profiles/ & docker/             # Conan-Profile & CI-Container
│   ├── docs/                           # Engine-Doku & ADRs (0001..0003)
│   ├── assets/                         # Engine-Test-Fixtures (ToyCar.glb, RobotExpressive.glb, Soldier.glb, fonts/)
│   └── web/                            # Engine-WebGPU-Client (app.js, js/, shaders/, dist/bgl_engine.wasm)
│
├── game/                               # === SPIEL (Mittelalter-Siedlungsspiel) ===
│   ├── CMakeLists.txt                  # Baut medieval_sim + medieval_game (linkt bgl::engine)
│   ├── src/
│   │   ├── main.cpp                    # Einstiegspunkt (CLI-Parsing + SDL2 / EngineCore-Start)
│   │   ├── MedievalApp.hpp / .cpp      # Loop, RTS-Kamera, Input-Dispatch, Rendering- & Audio-Hooks
│   │   ├── sim/                        # Plattformneutrales C++23-Gameplay (keine SDL-/RHI-Header!)
│   │   │   ├── GameTypes.hpp           # ItemKind, Buildings, WorldConfig, UiSnapshot, UiCommand, AudioEvent
│   │   │   ├── TerrainWorld.hpp / .cpp # 256×256 Heightmap, 4×4 Chunks, dynamische Splatmap-Daten
│   │   │   ├── NavGrid.hpp / .cpp      # 256×256 Bau-/Navigationsgrid + A*-Pathfinding
│   │   │   ├── Picking.hpp / .cpp      # Ray-Terrain (Binary Search) + Ray-Building-AABB
│   │   │   ├── Economy.hpp / .cpp      # Gebäude-Rezepte, Lager, Produktions-Timer
│   │   │   ├── Logistics.hpp / .cpp    # 5-Zustands-Träger-FSM + Vorab-Reservierung
│   │   │   ├── SettlementWorld.hpp/.cpp# Zentrale Spielwelt-Fassade (Init, Step, Commands, Snapshot)
│   │   │   └── WorldLoader.hpp / .cpp  # JSON-Loader (items.json, buildings.json, world_01.json)
│   │   └── render/                     # Spielspezifische Render-, Audio- & UI-Adapter auf bgl::*
│   │       ├── PrefabRegistry.hpp/.cpp # Multi-GLB-Prefab-Instancing in bgl::scene::Scene
│   │       ├── TerrainPass.hpp / .cpp  # Terrain-Mesh- & Splatmap-Render-Pass (terrain.wgsl)
│   │       ├── WaterPass.hpp / .cpp    # Flusswasser-Render-Pass (water.wgsl)
│   │       ├── Overlay3D.hpp / .cpp    # Auswahlring (selection_ring.wgsl) & Bau-Ghost-Visuals
│   │       ├── VillagerAnim.hpp / .cpp # Per-Siedler-Skin-Evaluation & socket_carry-Attachment
│   │       ├── AudioAdapter.hpp / .cpp # Übersetzt AudioEvent-Queue auf bgl::audio::SoundEngine
│   │       └── GameHud.hpp / .cpp      # Natives Siedlungs-HUD via bgl::ui::UiContext (Topbar, Baumenü, Inspektor)
│   ├── pics/                           # Visuelle Konzeptbilder des Ziel-Looks
│   ├── assets/
│   │   ├── fonts/                      # LiberationMono-Regular.ttf
│   │   ├── data/                       # manifest.json, items.json, buildings.json, world_01.json
│   │   ├── textures/                   # 10 PNGs (terrain_*, billboard_*, particle_*, selection_ring.png)
│   │   ├── audio/                      # 3D-SFX & Ambience (.wav)
│   │   └── models/                     # gebaeude/*.glb, natur/*.glb, charaktere/*.glb, props/*.glb
│   └── tools/
│       ├── validate_glb.mjs            # glTF/GLB Budget- & Pivot-Validator
│       ├── assets/                     # Asset-Generator-Skripte (gen_<asset>.py)
│       └── templates/
│           ├── asset_template.py       # Blender bpy Basis-Template & Export-Helfer
│           └── medieval_kit.py         # Wiederverwendbarer Fachwerk-/Dach-/Prop-Baukasten
│
└── plan/                               # === SPEZIFIKATION & UMSETZUNGSPLÄNE (00..09) ===
```

---

## 4. Verifikations-Kommandos (Nach jedem Arbeitspaket Pflicht)

1. **Layering & Shader-Verträge:**
   `python3 engine/scripts/check_layering.py && python3 engine/scripts/check_shader_sync.py`
2. **Nativer Build (Release):**
   `cmake --build build/Release -j$(nproc)`
3. **Native Unit- & Smoke-Tests (inkl. neuer Spiel-Tests):**
   `ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest`
4. **Nativer Spiel-Smoke-Test (SDL2 / Headless):**
   `./build/Release/medieval_game --headless --frames 10` *(und interaktiv mit `--backend vulkan` sowie `--backend webgpu`)*
5. **WASM / Web-Prüfung:**
   `bash engine/scripts/build_wasm.sh && (cd engine && node tests/test_web_unit.js && node tests/test_webgpu_path.js)`
6. **Asset-Validierung:**
   `node game/tools/validate_glb.mjs game/assets/models/*/*.glb`
7. **Performance-Budgets (F3-Telemetry):**
   `<= 120` Draw Calls, `<= 350.000` Dreiecke/Frame, `<= 16.6 ms` Frame-Zeit (60 FPS), `0` Vulkan/WebGPU-Validation-Errors.

---

## Verwandte Dokumente
- **Architektur & Lebenszyklus:** [01 – Dual-Target-Architektur](./01_architektur_wasm_host.md)
- **Umsetzungsplan:** [07 – Arbeitspakete (`T01`–`T14`)](./07_implementierungsplan_arbeitspakete.md)
- **Engine-Grundlagen:** [Engine Architecture](../engine/docs/ARCHITECTURE.md) · [Getting Started](../engine/docs/GETTING_STARTED.md) · [Agent Instructions](../engine/AGENT_INSTRUCTIONS.md)
