# `bgl`-Engine & Games — Aufräum-, Vereinfachungs- und Wiederverwendbarkeitsplan

> **Ziel-Modell:** **Gemini Helium** · **Thinking Effort:** **`Medium`** für mechanische Migrationen (`Phase 1, 2, 6, 7, 8`), **`High`** für Architektur-/Lifetime-Phasen (`Phase 3, 4, 5`) · pro Phase **eine eigene Session**.
>
> **Status:** NUR PLAN — vor expliziter Freigabe durch den Nutzer keinen Produktivcode ändern.
>
> **Abgrenzung zu [`flaws.md`](flaws.md):** [`flaws.md`](flaws.md) dokumentiert tiefe RHI-/Shader-/Raytracing-Bugs (z. B. `AgX`, Vulkan Frame-Overlap, CSM). Dieser Plan fokussiert sich auf **Aufräumen, Vereinfachung, Beseitigung von Duplikaten und Verschiebung wiederverwendbaren Codes aus `games/*` in die `bgl`-Engine**. Wo bestehende Bugs aus [`flaws.md`](flaws.md) direkt Teil der migrierten Bausteine sind (`S-03`, `S-18`, `C-09`, `C-17`, `C-21`, `R-20`, `P-15`), werden sie sauber mitbehoben.

---

## H. Ausführungsprotokoll für Gemini Helium (VOR jeder Session lesen)

### H.1 Arbeitsweise pro Session
1. **Lies nur:** Abschnitt `H`, Abschnitt `0` und **die eine beauftragte Phase (`Phase N`)**. Andere Phasen nicht vorab umsetzen (Ausnahme: explizit genannte Abhängigkeiten in `H.4`).
2. **Pro Aufgabe exakt diese Schleife einhalten:**
   1. Referenzierte Dateien/Symbole per Suche lokalisieren — **Zeilennummern im Plan sind verifizierte Richtwerte; maßgeblich ist immer der Symbolname**.
   2. Änderung minimal-invasiv gemäß Spezifikation umsetzen.
   3. Betroffene Targets bauen: `cmake --build build/Release --target <targets> -j8` (nie `-j` ohne Zahl).
   4. Phasen-Gate (Unit-Tests, `check_layering.py`, `check_shader_sync.py`, Headless-Smoke) ausführen.
   5. Erst wenn das Gate grün ist, zur nächsten Aufgabe/Phase übergehen.
3. **Fortschritt protokollieren** in `plan-engine-progress.md` im Repo-Root (bei Phase 1 neu anlegen): pro Aufgabe `[x]`/`[ ]`, geänderte Dateien, abweichende Entscheidungen und Gate-Ergebnisse festhalten. Bei Session-Neustart zuerst `plan-engine-progress.md` lesen.
4. **Commit-Disziplin:** Nach einem grünen Phasen-Gate nur nach expliziter Nutzer-Freigabe oder gemäß Session-Auftrag committen (`git add <geänderte-dateien> && git commit ...`). **Kein `git push`.**

### H.2 Harte Schutzregeln (nie verletzen)
- **Achtung laufende Änderungen in `games/3d-racer/`:** Im Working Tree können uncommittete Änderungen in `games/3d-racer/src/sim/*`, `games/3d-racer/src/app/RacerApp.cpp`, `games/3d-racer/data/cars/*` und `games/3d-racer/plan-progress.md` liegen.
  - **NIEMALS** `git checkout -- .`, `git reset --hard` oder `git clean` auf dem gesamten Repo ausführen!
  - Vor jeder Bearbeitung von `RacerApp.cpp` oder `games/3d-racer/*` zuerst den aktuellen Dateistand lesen und bestehende Logik (insb. `LoadStage`-Staged-Loading und `120 Hz` `alpha`-Interpolation) erhalten.
- **Keine neuen externen Abhängigkeiten:** Keine neuen Conan-, apt-, npm- oder Header-Only-Pakete hinzufügen. Alles baut auf den vorhandenen Bibliotheken (`SDL2`, `glm`, `spdlog`, `fastgltf`, `libpng`, `miniaudio`, `freetype`, `harfbuzz`, `gtest`, sowie `nlohmann_json` ausschließlich in den Games).
- **Wichtiges Layering-Constraint für `engine/`:** `engine/CMakeLists.txt` linkt `nlohmann_json` **nur** in `medieval_sim` und `racer_sim`, **nicht** in `bgl_core` / `bgl_scene` / `bgl_engine`! Neue Dateien unter `engine/` dürfen **kein** `<nlohmann/json.hpp>` inkludieren.
- **C++23 & Compiler-Flags:** `engine/CMakeLists.txt` erzwingt `-std=c++23 -Wall -Wextra -Wpedantic -Wno-unused-parameter -Wformat -Wformat-security -Werror=format-security`. Keine ungenutzten lokalen Variablen, keine narrowing warnings, Fehlerbehandlung über `bgl::core::Result<T>` (`std::expected<T, std::string>`).
- **Layering-Regeln (`engine/scripts/check_layering.py`):**
  - `include/bgl/*` darf **nur** `core/*` und `bgl/*` inkludieren — niemals `rhi/*`, `gpu/*`, `scene/*`, `ui/*`, `audio/*`, `SDL*`, `webgpu*`, `vulkan*`, `png.h`.
  - `src/core` → `{core}`
  - `src/rhi` → `{core, rhi}`
  - `src/audio` → `{core, audio}`
  - `src/scene` → `{core, rhi, scene}`
  - `src/gpu` → `{core, rhi, gpu, scene}`
  - `src/ui` → `{core, rhi, ui}`
  - `src/engine` → `{core, rhi, gpu, scene, audio, ui, engine, bgl}`
  - `games/*/src/sim` darf **niemals** `rhi/`, `gpu/`, `ui/`, `audio/`, `engine/`, `render/`, `SDL`, `webgpu`, `vulkan` inkludieren.
- **Doppeltes Gamepad-Polling vermeiden:** `Gamepad::Update(dt)` wendet EMA-Glättung an und aktualisiert `prevState_`. Wenn `EngineCore::PumpPlatformEvents` das zentrale `gamepad_` pollt, darf keine App zusätzlich ein zweites Mal `Update()` pro Frame aufrufen!
- **Bestehende Tests nie abschwächen:** Alle existierenden Tests (`bgl_unit_tests`, `medieval_sim_tests`, `racer_sim_tests`, `LayeringCheck`, `ShaderSyncCheck`, `WebUnitTests`, `WebGPUPipelineTest`, `NativeHeadlessSmokeTest`) müssen nach jeder Phase unverändert bestehen. (Beachte: `bgl_unit_tests` linkt `bgl_asset_inspector_lib`!)

### H.3 Stop-/Eskalationsregel
- Scheitert ein Phasen-Gate **3×** an derselben Ursache:
  1. Nur die in dieser Aufgabe selbst veränderten Dateien per `git restore <datei>` (oder manuelles Zurücksetzen) wiederherstellen — **fremde uncommittete Änderungen in `games/3d-racer/` unangetastet lassen**.
  2. Ursache und getestete Ansätze in `plan-engine-progress.md` dokumentieren.
  3. An den Nutzer eskalieren bzw. mit einer unabhängigen Aufgabe fortfahren.

### H.4 Abhängigkeitsmatrix der Phasen

| Phase | Titel | Hängt ab von | Betroffene Targets |
| :--- | :--- | :--- | :--- |
| **Phase 1** | Core- & Scene-Basistools (`Vfs`, `FileWatcher`, `FrameStats`, `EncodePNG`, `SceneNode`-Helfer, `Vfs`-Support in `SoundEngine`) | — | `bgl_core`, `bgl_audio`, `bgl_scene` |
| **Phase 2** | Input, Gamepad-Fassade, fehlende `Key`-Codes & `InputActionMap` | Phase 1 (`InputTypes.hpp` unabhängig, `Vfs` optional) | `bgl_core`, `bgl_engine`, `include/bgl` |
| **Phase 3** | `PrefabLibrary` & `SubtreeAnimator` in `bgl_scene` | Phase 1 (`SceneNode`-Helfer) | `bgl_scene` |
| **Phase 4** | Runtime-Vereinheitlichung (`CommonCliOptions`, `EngineCore`-Loop/Resize/Screenshot/`LoadSpriteTexture`, `EngineImpl`/`App`, `asset_inspector`) | Phase 1 (`EncodePNG`, `Vfs`), Phase 2 (`Input`/`Gamepad`) | `bgl_engine`, `include/bgl`, `asset_inspector` |
| **Phase 5** | Shader-Multi-Dir, `compile_shaders_spirv.mjs`, `GraphicsPipelineBuilder`, `GpuTextureUtils`, `SelectionRingPass`, `RibbonTrailPass`, Shader-Umzug `terrain/water.wgsl` | Phase 1 (`FileWatcher`, `Vfs`) | `bgl_gpu`, `engine/scripts/`, `games/medieval` (Übergangs-Hook) |
| **Phase 6** | UI-Helfer (`ProjectWorldToScreen`, `ComputeGridIconUv`, `UiThemePreset`, `UiLoadingOverlay`) | Phase 1 (`FrameStats`) | `bgl_ui` |
| **Phase 7** | Migration `games/3d-racer` auf Engine-APIs & Entfernung toter Wrapper | Phase 1–6 | `games/3d-racer` |
| **Phase 8** | Migration `games/medieval` + End-Aufräumen (`Handle.hpp`, `check_layering.py`, `Taskfile.yml`, Docs) | Phase 1–6 (empfohlen nach Phase 7) | `games/medieval`, `engine/`, `docs/` |

---

## 0. Bestandsaufnahme & Architektur-Analyse (Ist- vs. Soll-Zustand)

### 0.1 Anwendungen im Repository
1. **`games/medieval/` (`medieval_game`, `medieval_sim`)**: Mittelalter-Aufbauspiel auf `bgl::engine::EngineCore` mit `PrefabRegistry`, `TerrainPass`, `WaterPass`, `Overlay3D`, `VillagerAnim`, `FloraSystem`, `AudioAdapter`, `GameHud`.
2. **`games/3d-racer/` (`3d_racer`, `racer_sim`)**: 3D-Arcade-Racer auf `bgl::engine::EngineCore` mit `RacerPrefabManager`, `TrackPass`, `BeachTerrainPass`, `OceanPass`, `SkidmarkPass`, `MinimapPass`, `RacerVfx`, `RacerHud`, `RacerAudio`, `InputRouter`, `ConfigHotReload`, `RacerPaths`, `ShaderLoader`.
3. **`engine/tools/asset_inspector/` (`asset_inspector`, `bgl_asset_inspector_lib`)**: Referenz-Viewer auf `bgl::engine::EngineCore` (`Application*`, `CommandLine`).
4. **`engine/samples/` (`sample_01..03`)**: Nutzen die öffentliche Fassade `bgl::App` + `bgl::Engine` (`include/bgl/bgl.hpp`).

### 0.2 Konkrete Duplikate & Architektur-Schwachstellen (verifiziert im Code)

| Bereich | Was aktuell doppelt / falsch platziert ist | Verifizierte Fundstellen | Ziel in der Engine |
| :--- | :--- | :--- | :--- |
| **1. Pfad-, VFS- & Shader-Auflösung** | Jede App hat eigene Pfad-Suchketten (`ResolveAssetPath`, `ResolveGamePath`, `ResolveShaderDirectory`, `ResolveEngineShaderDirectory`, `kSearchPaths`), obwohl `core::Vfs` existiert. `SoundEngine` löst keine `Vfs`-Pfade auf. | `MedievalApp.cpp:25`, `PrefabRegistry.cpp:39`, `RacerPaths.hpp`, `RacerApp.cpp:36,171`, `Application.cpp:104`, `SoundEngine.cpp` | `Vfs::FindProjectRoot` + `MountProjectDefaults`, VFS-Support in `SoundEngine` & `ShaderManager` |
| **2. PNG Screenshot Export** | `SaveScreenshotPng` mit `libpng` (`png_create_write_struct`) ist 1:1 kopiert; beide `games/*/CMakeLists.txt` suchen `find_package(PNG REQUIRED)`, obwohl `bgl_scene` bereits `PNG::PNG` linkt. | `MedievalApp.cpp:833-882`, `RacerApp.cpp:1277-1319`, `games/*/CMakeLists.txt` | `scene::TextureDecoder::EncodePNG` / `SavePNG` + `EngineCore::SaveScreenshot` |
| **3. Sprite-Texture-Loading** | `FloraSystem::LoadSpritePng` reimplementiert `NetworkFetcher` + `DecodePNG` + `SpriteTexture::FromRGBA8`, obwohl `Engine::LoadSpriteTexture` (in `Engine.cpp:122`) existiert. | `FloraSystem.cpp:16-28`, `Engine.cpp:122-151` | `EngineCore::LoadSpriteTexture` (von `Engine::LoadSpriteTexture` & Games gemeinsam genutzt) |
| **4. Multi-GLB Prefab-System & Clustering** | Laden per `FastGltfLoader`, `RegisterInScene` (Image/Material/Mesh-Remap aller 10 Textur-Indizes), `CloneSubtree`, `FindNodeByName` und **räumliches Sektor-GPU-Instancing** (`16m/24m` vs `150m` Zellen + `instanceCustomData`) sind in beiden Spielen separat gebaut. | `PrefabRegistry.hpp/.cpp`, `FloraSystem.cpp`, `RacerPrefabManager.hpp/.cpp` | `bgl::scene::PrefabLibrary` + `SceneNode::FindByName` / `AttachChild` / `WorldPosition` |
| **5. Per-Instance Skeletal Animation & Sockets** | `Scene::AddAnimator` / `CrossfadeAnimator` arbeiten nur auf globalen Indizes ohne Rest-Pose-Reset und Animation-LOD; `VillagerAnim` baut das komplett neu inkl. Socket-Attachment. | `VillagerAnim.hpp/.cpp` vs `Scene.hpp:386` / `Scene.cpp:525` | `bgl::scene::SubtreeAnimator` (`bgl_scene`) |
| **6. App-Loop, Events, HiDPI-Resize & CLI** | Alle Apps erben von `EngineCore` und duplizieren `SDL_PollEvent`, `FeedUiSdlEvent`, `SDL_WINDOWEVENT_RESIZED` (ohne HiDPI `SIZE_CHANGED`/`DrawableSize`, `flaws.md` C-09), Main-Loop-Clock, `--headless`/`--frames`/`--screenshot`/`--backend`/`--width`/`--height`. `RacerApp` baut eigenen Fixed-Timestep-Loop, weil `EngineCore` keinen `OnFixedUpdate`-Virtual-Hook hat. | `MedievalApp.cpp`, `RacerApp.cpp`, `Application.cpp`, `EngineImpl.cpp`, `App.cpp`, `games/*/src/main.cpp`, `CommandLine.cpp` | `EngineCore::PumpPlatformEvents`, `EngineCore::Run`, `OnFixedUpdate`/`OnUpdate`/`OnResize`, `CommonCliOptions` |
| **7. Input, fehlende `Key`s & Gamepad** | `bgl::Input` unterstützt kein Gamepad und keine `[`/`]`/`;`/`'`/`Numpad+-`-Tasten (`RacerApp` & `ApplicationInput` müssen deshalb `SDLK_*` nutzen!). Alle 3 Apps halten je ein eigenes `Gamepad` + Edge-Tracking. `InputState` verliert Sub-Frame-Klicks (`C-17`). `RacerApp` baut `InputRouter` für Action-Mapping + Digital-Steer-Ramping. | `Input.hpp`, `InputState.hpp`, `InputBackendSdl.cpp`, `MedievalApp.hpp`, `RacerApp.hpp`, `InputRouter.hpp`, `ApplicationInput.cpp` | `Key`-Erweiterung, zentrales Gamepad in `EngineCore` + `bgl::Input`, Sub-Frame-Latches, `bgl::core::InputActionMap` |
| **8. File-Watcher / Hot-Reload** | `ConfigHotReload` (`3d-racer`) und `ShaderManager::PollModifiedShaders` duplizieren `last_write_time`-Polling. | `ConfigHotReload.hpp/.cpp`, `ShaderManager.cpp` | `bgl::core::FileWatcher` |
| **9. Shader-Toolchain & Layering-Bruch** | `terrain.wgsl`, `water.wgsl`, `selection_ring.wgsl` liegen in `engine/src/gpu/shaders/` und sind in `ShaderManager.cpp` `#embed`ded (ohne SPIR-V für `selection_ring`, `terrain` & `water` als Spiel-Shader in Engine!). `3d-racer` dupliziert `ShaderLoader.hpp` + `compile_racer_shaders.mjs` (obwohl `compile_shaders_spirv.mjs` Zeile 224 bereits `3d-racer` baut!). `ShaderManager.cpp` nutzt manuell gezählte `std::array<..., 44>` / `34` statt `std::to_array`. | `ShaderManager.cpp`, `ShaderLoader.hpp`, `compile_racer_shaders.mjs`, `compile_shaders_spirv.mjs` | `ShaderManager::AddShaderDirectory` + `std::to_array`, generisches `compile_shaders_spirv.mjs`, Umzug `terrain.wgsl`/`water.wgsl` nach `games/medieval` |
| **10. RHI-Pass-Boilerplate & Effekte** | 8 Custom-Passes schreiben identischen Pipeline-/BGL-/UBO-/VertexLayout-Boilerplate; `3d-racer` nutzt veraltete `gpu::*Handle`-Aliases (`R-20`); `TerrainPass::LoadPngTexture` hat den sRGB-Mip-Bug (`S-03`); `Overlay3D` (Selection Ring) und `SkidmarkPass` (Decal-Ribbon) sind generisch wiederverwendbar. | `Overlay3D.*`, `TerrainPass.*`, `WaterPass.*`, `BeachTerrainPass.*`, `OceanPass.*`, `SkidmarkPass.*`, `TrackPass.*`, `MinimapPass.*`, `Handle.hpp` | `GraphicsPipelineBuilder`, `GpuTextureUtils`, `SelectionRingPass`, `RibbonTrailPass`, `[[deprecated]]` Legacy-Aliases |
| **11. UI-/HUD-Helfer** | FPS-EMA + Sparkline-History, World-to-Screen-Projektion, Grid-Atlas-UVs, Theme-Farbpaletten und Loading-Overlays sind 3× reimplementiert. | `GameHud.cpp`, `RacerHud.cpp`, `ApplicationUI.cpp` | `core::FrameStats`, `UiContext::ProjectWorldToScreen`, `UiContext::ComputeGridIconUv`, `UiThemePreset`, `UiLoadingOverlay` |

### 0.3 Ziel-Architektur nach Umsetzung

```
games/medieval (nur Simulation + Welt/Gebäude-Logik + Terrain/Water/Villager-Spezifika)
games/3d-racer (nur Simulation + CarRig/Track/Minimap/RacerHud-Spezifika)
engine/tools/asset_inspector (nur Studio-UI + Model-Catalog)
engine/samples/* (über schlanke public <bgl/bgl.hpp> Fassade)
        │
        ▼
  bgl_engine   ── EngineCore (PumpPlatformEvents, Run, HiDPI-Resize, SaveScreenshot, LoadSpriteTexture,
  (include/bgl)   Gamepad-Routing, Fixed-Step), CommonCliOptions, Engine::Impl, bgl::App, bgl::Input, bgl::gui
        │
        ├──► bgl_ui    ── UiContext (ProjectWorldToScreen, ComputeGridIconUv), UiThemePreset, UiLoadingOverlay
        ├──► bgl_gpu   ── PipelineManager, ShaderManager (Multi-Dir + VFS + extern .spv + std::to_array),
        │                 GraphicsPipelineBuilder, GpuTextureUtils, SelectionRingPass, RibbonTrailPass, IRenderFeature
        ├──► bgl_scene ── Scene (+ FindByName/DetachNode), PrefabLibrary (+ Clustered Instancing),
        │                 SubtreeAnimator (+ LOD + Sockets), TextureDecoder (+ EncodePNG/SavePNG)
        ├──► bgl_audio ── SoundEngine (+ VFS-Pfadauflösung)
        ├──► bgl_rhi   ── Vulkan / WebGPU RHI
        └──► bgl_core  ── Vfs (+ FindProjectRoot/MountProjectDefaults), FileWatcher, FrameStats,
                          InputTypes, InputActionMap, Camera, Gamepad
```

### 0.4 Standard-Gate-Kommandos (Referenz für alle Phasen)
- **Statische Checks:**
  ```bash
  python3 engine/scripts/check_layering.py
  python3 engine/scripts/check_shader_sync.py
  ```
- **Engine Build & Tests:**
  ```bash
  cmake --build build/Release --target bgl_unit_tests asset_inspector sample_01_hello_engine sample_02_entities_and_lights sample_03_sprites_and_billboards -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ```
- **Games Build & Tests:**
  ```bash
  cmake --build build/Release --target medieval_game medieval_sim_tests 3d_racer racer_sim_tests -j8
  ctest --test-dir build/Release --output-on-failure -R "medieval_sim|racer_sim"
  ```
- **Headless Smoke-Checks:**
  ```bash
  ./build/Release/asset_inspector --headless engine/assets/ToyCar.glb
  ./build/Release/medieval_game --headless --frames 6 --screenshot /tmp/smoke_medieval.png
  ./build/Release/3d_racer --headless --frames 12 --screenshot /tmp/smoke_racer.png
  ```

---

## Phase 1: Core-, Audio- & Scene-Basistools (`bgl_core`, `bgl_audio`, `bgl_scene`)

**Ziel:** Risikoarme Grundbausteine in der Engine anlegen (`Vfs`, `FileWatcher`, `FrameStats`, `EncodePNG`/`SavePNG`, `SceneNode`-Helfer), ohne bestehende Games anzufassen.

### Aufgabe 1.1 — Projekt-Root-Erkennung, VFS-Standard-Mounts & VFS-Support in `NetworkFetcher` / `SoundEngine`
- **Dateien:** `engine/src/core/Vfs.hpp`, `engine/src/core/Vfs.cpp`, `engine/src/core/NetworkFetcher.cpp`, `engine/src/audio/SoundEngine.cpp`
- **Details:**
  1. Neue Methoden an `bgl::core::Vfs`:
     ```cpp
     /// Sucht ausgehend von std::filesystem::current_path() aufwärts (max. 6 Ebenen) nach einem
     /// Verzeichnis, das `markerRelPath` enthält (Standard: "engine/CMakeLists.txt").
     [[nodiscard]] static std::optional<std::filesystem::path>
     FindProjectRoot(std::string_view markerRelPath = "engine/CMakeLists.txt");

     /// Mountet "engine://" auf <root>/engine (falls vorhanden), "assets://" auf <root>/engine/assets (Prio 5),
     /// sowie optional `appPrefix` auf <root>/<appRelDir> (Prio `priority`).
     /// Gibt true zurück, wenn mindestens ein Mountpunkt registriert wurde.
     bool MountProjectDefaults(std::string_view appPrefix = {}, std::string_view appRelDir = {},
                               int priority = 10);
     ```
  2. In `NetworkFetcher.cpp`: Prüfen, wie `ResolveRelativeUri(baseUri, relativeUri)` arbeitet, wenn `baseUri` ein VFS-Schema (`medieval://...` oder `racer://...`) trägt. Sicherstellen, dass `scheme://dir/file.gltf` + `tex.png` sauber zu `scheme://dir/tex.png` aufgelöst wird (ohne dass `IsHttpUrl` oder `IsFileUrl` benötigt wird).
  3. In `SoundEngine.cpp`: In `PlaySoundInternal(...)` vor dem `ma_sound_init_from_file`-Aufruf prüfen, ob `Vfs::Instance().Resolve(filePath)` einen Treffer liefert; falls ja, den aufgelösten Pfad an `miniaudio` übergeben. Damit funktionieren `medieval://assets/audio/...` und `racer://assets/audio/...` direkt in `SoundEngine`.

### Aufgabe 1.2 — Generischer `bgl::core::FileWatcher`
- **Dateien:** Neu `engine/src/core/FileWatcher.hpp`, `engine/src/core/FileWatcher.cpp`; editieren `engine/CMakeLists.txt` (`bgl_core` Quellen).
- **Details:**
  1. Klasse `bgl::core::FileWatcher`:
     ```cpp
     class FileWatcher {
     public:
         explicit FileWatcher(float pollIntervalSec = 0.5f) noexcept;
         void SetPollInterval(float seconds) noexcept;
         void Watch(std::string id, std::filesystem::path path);
         void Unwatch(std::string_view id);
         void Clear() noexcept;

         /// Prüft erst nach Ablauf von pollIntervalSec; liefert IDs geänderter Dateien.
         [[nodiscard]] std::vector<std::string> PollChanged(float dt);
         /// Erzwingt sofortige Prüfung ohne Timer.
         [[nodiscard]] std::vector<std::string> PollNow();
     };
     ```
  2. Speichert pro Eintrag `{id, path, existedOnDisk, lastWriteTime}`. Alle Dateisystem-Checks nutzen `std::error_code` (keine Exceptions bei kurzzeitig fehlender Datei während Atomic-Save/Rename).
  3. `Watch(id, path)` überschreibt einen bestehenden Eintrag gleicher `id` und liest den initialen Zeitstempel sofort neu ein.

### Aufgabe 1.3 — `bgl::core::FrameStats` (FPS-EMA & History-Ring)
- **Dateien:** Neu `engine/src/core/FrameStats.hpp` (Header-only unter `engine/src/core/`).
- **Details:**
  1. Ersetzt getrennte FPS-Glättung & Sparkline-Puffer in `GameHud`, `Application` und `RacerApp`:
     ```cpp
     class FrameStats {
     public:
         static constexpr size_t kDefaultHistorySize = 64;
         explicit FrameStats(size_t historyCapacity = kDefaultHistorySize,
                             float sampleIntervalSec = 0.06f) noexcept;

         void Reset() noexcept;
         void RecordFrame(float dtSec) noexcept;

         [[nodiscard]] float SmoothedFps() const noexcept;
         [[nodiscard]] float SmoothedFrameMs() const noexcept;
         [[nodiscard]] std::span<const float> FpsHistory() const noexcept;
         [[nodiscard]] std::span<const float> FrameMsHistory() const noexcept;
     };
     ```
  2. Nutzt fest reservierte `std::vector<float>` (`reserve(historyCapacity)` im Konstruktor → 0 Heap-Allokationen pro Frame). EMA mit Faktor `0.1f`, gesampelt alle `sampleIntervalSec`.

### Aufgabe 1.4 — PNG-Export in `bgl::scene::TextureDecoder`
- **Dateien:** `engine/src/scene/TextureDecoder.hpp`, `engine/src/scene/TextureDecoder.cpp`
- **Details:**
  1. Statische Methoden an `TextureDecoder`:
     ```cpp
     /// Kodiert eng gepackte RGBA8-Pixel (width * height * 4 Bytes) als PNG in einen Byte-Vektor.
     [[nodiscard]] static core::Result<std::vector<uint8_t>>
     EncodePNG(std::span<const uint8_t> rgba, uint32_t width, uint32_t height);

     /// Schreibt ein RGBA8-Bild als PNG auf Disk (erzeugt fehlende Elternordner).
     [[nodiscard]] static core::Result<void>
     SavePNG(std::string_view filePath, std::span<const uint8_t> rgba, uint32_t width, uint32_t height);
     ```
  2. Implementierung in `TextureDecoder.cpp` unter `#if defined(BGL_PLATFORM_NATIVE) && defined(BGL_ENABLE_PNG)`:
     - Validierung: `width > 0`, `height > 0`, `width <= kMaxTextureDimension`, `height <= kMaxTextureDimension`, `rgba.size() >= size_t(width) * height * 4u`.
     - `png_create_write_struct`, `png_create_info_struct`, `setjmp` in isolierter Hilfsfunktion (kein C++-Objekt mit nicht-trivialem Destruktor über `setjmp`!), Memory-Write-Callback (`png_set_write_fn`) hängt Bytes an `std::vector<uint8_t>&`.
     - `SavePNG` löst `filePath` optional über `Vfs::Instance().Resolve` oder nutzt direkten Pfad, legt Elternordner mit `std::filesystem::create_directories(..., ec)` an und schreibt über `std::ofstream` im Binärmodus.
     - Im `#else`-Zweig `std::unexpected("PNG encoding not supported on this platform/configuration")` zurückgeben.

### Aufgabe 1.5 — `SceneNode` & `Scene` Baum- und Transform-Helfer
- **Dateien:** `engine/src/scene/Scene.hpp`, `engine/src/scene/Scene.cpp`
- **Details:**
  1. Statische und Member-Helfer an `bgl::scene::SceneNode`:
     ```cpp
     /// Sucht rekursiv nach dem ersten Node mit exaktem Namen (nullptr falls nicht gefunden).
     [[nodiscard]] static std::shared_ptr<SceneNode>
     FindByName(const std::shared_ptr<SceneNode>& root, std::string_view targetName) noexcept;

     /// Hängt `child` unter `parent` ein, setzt `child->parent` und entfernt `child` ggf. aus `ownerScene->rootNodes`.
     static void AttachChild(const std::shared_ptr<SceneNode>& parent,
                             const std::shared_ptr<SceneNode>& child,
                             Scene* ownerScene = nullptr);

     /// Liefert die Weltposition aus worldTransform[3] und lokale Basisvektoren.
     [[nodiscard]] glm::vec3 WorldPosition() const noexcept { return glm::vec3{worldTransform[3]}; }
     ```
     *(Hinweis: `static FindByName` & `static AttachChild` vermeiden `std::enable_shared_from_this` und verändern Größe/Layout von `SceneNode` nicht.)*
  2. An `bgl::scene::Scene` ergänzen:
     ```cpp
     /// Entfernt `node` sauber aus `rootNodes` oder dem `children`-Vektor seines Parents.
     bool DetachNode(const std::shared_ptr<SceneNode>& node);
     ```

### Aufgabe 1.6 — Unit-Tests & Phase-1-Gate
- **Dateien:** `engine/tests/test_core_arch.cpp`, `engine/tests/test_texture_decoders.cpp`, `engine/tests/test_scene_mesh.cpp`
- **Tests:**
  - `VfsTest.ProjectRootAndDefaultMounts` + `NetworkFetcher::ResolveRelativeUri` mit `custom://a/b.gltf` + `tex.png`.
  - `FileWatcherTest.DetectsModification`: Temp-Datei im `temp_directory_path()`, `last_write_time` per `std::filesystem::last_write_time` explizit um +2 s erhöhen (kein `sleep`!), `PollNow()` prüft Treffer.
  - `FrameStatsTest.EmaAndHistoryRing`: 100 Aufrufe `RecordFrame(0.016f)`, prüft EMA ≈ 62.5 FPS und Kapazitätsobergrenze.
  - `TextureDecoderTest.EncodeAndDecodePngRoundtrip`: 4×4 RGBA-Schachbrett mit `EncodePNG` → `DecodePNG` → Pixel byte-genau prüfen; ungültige Puffergröße ablehnen.
  - `SceneTest.FindByNameAttachAndDetach`: Baum aufbauen, `FindByName`, `AttachChild` und `DetachNode` prüfen.
- **Phase-1-Gate:**
  ```bash
  python3 engine/scripts/check_layering.py
  cmake --build build/Release --target bgl_unit_tests -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ```

---

## Phase 2: Input, Gamepad-Fassade, fehlende `Key`-Codes & `InputActionMap`

**Ziel:** `bgl::Input` auf denselben Stand bringen wie direkte SDL/Gamepad-Nutzung, Sub-Frame-Klick-Bugs (`flaws.md` C-17) beheben und ein wiederverwendbares `InputActionMap` in `bgl_core` schaffen.

### Aufgabe 2.1 — `InputTypes.hpp`, fehlende `Key`-Codes & `InputState` Sub-Frame-Latches (`flaws.md` C-17)
- **Dateien:** Neu `engine/src/core/InputTypes.hpp`; editieren `engine/include/bgl/Input.hpp`, `engine/src/engine/InputState.hpp`, `engine/src/engine/InputBackendSdl.cpp`, `engine/src/engine/EngineImpl.cpp`
- **Details:**
  1. `enum class Key : uint16_t` und `enum class MouseButton : uint8_t` in `engine/src/core/InputTypes.hpp` definieren, damit `bgl_core` (`InputActionMap`) sie ohne Layering-Verstoß nutzen kann (`check_layering.py`: `src/core` darf nur `{core}`, `include/bgl` darf `{core, bgl}`).
     - Neue Keys direkt vor `Count` ergänzen (erhält bestehende Enum-Werte!):
       `LeftBracket`, `RightBracket`, `Semicolon`, `Apostrophe`, `KpPlus`, `KpMinus`.
     - In `InputBackendSdl.cpp` `ToScancode(Key)` um `SDL_SCANCODE_LEFTBRACKET`, `SDL_SCANCODE_RIGHTBRACKET`, `SDL_SCANCODE_SEMICOLON`, `SDL_SCANCODE_APOSTROPHE`, `SDL_SCANCODE_KP_PLUS`, `SDL_SCANCODE_KP_MINUS` ergänzen.
     - In `engine/include/bgl/Input.hpp` `using Key = core::Key; using MouseButton = core::MouseButton;` (100% quellcode-kompatibel!).
  2. In `InputState.hpp`:
     - Latches `pressedKeysThisFrame_`, `releasedKeysThisFrame_`, `pressedMouseThisFrame_`, `releasedMouseThisFrame_` + `bool windowFocused_{true}` hinzufügen.
     - `BeginFrame()` setzt die Latches auf `false` zurück.
     - `SetKey(key, down)` / `SetMouseButton(btn, down)` setzen die jeweiligen Latches bei Flanken (`!old && down` bzw. `old && !down`).
     - `IsKeyPressed`/`IsKeyReleased`/`IsMousePressed`/`IsMouseReleased` liefern `latch || edgeFromPrevious`.
     - `SetWindowFocused(bool)` + `IsWindowFocused()` hinzufügen; in `InputBackendSdl.cpp` bei `SDL_WINDOWEVENT_FOCUS_LOST` `ClearButtons()` + `SetWindowFocused(false)`, bei `SDL_WINDOWEVENT_FOCUS_GAINED` `SetWindowFocused(true)` aufrufen. `SyncKeyboardState()` kehrt sofort zurück, wenn `!state.IsWindowFocused()`.

### Aufgabe 2.2 — Zentrales `Gamepad` in `bgl::Input` & `EngineCore`
- **Dateien:** `engine/src/core/Gamepad.hpp`, `engine/src/core/Gamepad.cpp`, `engine/include/bgl/Input.hpp`, `engine/src/engine/InputState.hpp`, `engine/src/engine/Input.cpp`, `engine/src/engine/EngineCore.cpp`
- **Details:**
  1. `core::GamepadButton` in `Gamepad.hpp` / `Gamepad.cpp` um `LeftStick`, `RightStick` ergänzen (und `ReadButton` an `state.leftStickBtn` / `state.rightStickBtn` anbinden).
  2. In `engine/include/bgl/Input.hpp`: `using GamepadButton = core::GamepadButton;` und folgende statische API an `bgl::Input`:
     ```cpp
     [[nodiscard]] static bool IsGamepadConnected() noexcept;
     [[nodiscard]] static bool IsDualSenseConnected() noexcept;
     [[nodiscard]] static glm::vec2 GamepadLeftStick() noexcept;
     [[nodiscard]] static glm::vec2 GamepadRightStick() noexcept;
     [[nodiscard]] static glm::vec2 GamepadCurvedLook() noexcept;
     [[nodiscard]] static float GamepadLeftTrigger() noexcept;
     [[nodiscard]] static float GamepadRightTrigger() noexcept;
     [[nodiscard]] static bool IsGamepadButtonDown(GamepadButton button) noexcept;
     [[nodiscard]] static bool IsGamepadButtonPressed(GamepadButton button) noexcept;
     [[nodiscard]] static bool IsGamepadButtonReleased(GamepadButton button) noexcept;
     static void RumbleGamepad(float lowFreq, float highFreq, uint32_t durationMs = 80) noexcept;
     ```
  3. `InputState` erhält `void SetActiveGamepad(core::Gamepad* gp) noexcept;` und `core::Gamepad* ActiveGamepad() const noexcept;`. `EngineCore::Initialize` setzt `GetInputState().SetActiveGamepad(&gamepad_)`, `EngineCore::Shutdown` setzt `nullptr`.

### Aufgabe 2.3 — `bgl::core::InputActionMap` (in `bgl_core`, ohne JSON-Abhängigkeit)
- **Dateien:** Neu `engine/src/core/InputActionMap.hpp`, `engine/src/core/InputActionMap.cpp`; editieren `engine/CMakeLists.txt` (`bgl_core`).
- **Details:**
  1. String-Konvertierung für Serialisierung/JSON in den Spielen:
     `[[nodiscard]] std::optional<Key> KeyFromName(std::string_view name) noexcept;`
     `[[nodiscard]] std::string_view NameFromKey(Key key) noexcept;`
  2. `InputActionMap` unterstützt:
     - `BindAction(std::string name, std::vector<Key> keys, std::vector<GamepadButton> padButtons = {})`
     - `BindAxis(std::string name, std::vector<Key> negKeys, std::vector<Key> posKeys, AxisSource padSource, float deadzone = 0.12f, float expo = 1.0f, float rampUpPerSec = 0.0f, float rampDownPerSec = 0.0f)`
     - `Update(float dt, const std::function<bool(Key)>& isKeyDown, const std::function<bool(Key)>& isKeyPressed, const Gamepad* gamepad, bool uiCapturesKeyboard)`
     - `TriggerBuffer(std::string_view action, float durationSec)` & `ConsumeBuffered(std::string_view action)` (z. B. 100 ms Boost-/Drift-Buffer!)
     - `IsDown(name)`, `IsPressed(name)`, `GetAxis(name)`, `ResetTransient()`.

### Aufgabe 2.4 — Unit-Tests & Phase-2-Gate
- **Dateien:** `engine/tests/test_input_state.cpp`, `engine/tests/test_engine_api.cpp`
- **Tests:**
  - `InputStateTest.SubFramePressReleaseNotLost`: Press + Release im selben Frame liefern `true` für beide Edge-Abfragen.
  - `InputStateTest.FocusLostClearsAndBlocksSync`: Prüft `SetWindowFocused(false)` Verhalten.
  - `InputActionMapTest.KeyFromNameDigitalRampAndBuffering`: Prüft `KeyFromName("LeftBracket")`, Ramping-Geschwindigkeit und Input-Buffer-Ablauf.
  - `GamepadButtonTest.LeftRightStickButtons`: Prüft neue `GamepadButton::LeftStick` / `RightStick`.
- **Phase-2-Gate:**
  ```bash
  python3 engine/scripts/check_layering.py
  cmake --build build/Release --target bgl_unit_tests sample_01_hello_engine sample_02_entities_and_lights -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ```

---

## Phase 3: `PrefabLibrary` & `SubtreeAnimator` in `bgl_scene`

**Ziel:** Multi-GLB-Laden, Image/Material/Mesh-Remapping, Skinned-Cloning, räumlich geclustertes GPU-Instancing und Per-Instance-Skeletal-Animation mit Crossfade + LOD aus den Spielen in `bgl_scene` konsolidieren.

### Aufgabe 3.1 — `bgl::scene::PrefabLibrary`
- **Dateien:** Neu `engine/src/scene/PrefabLibrary.hpp`, `engine/src/scene/PrefabLibrary.cpp`; editieren `engine/CMakeLists.txt` (`bgl_scene`).
- **Details:**
  1. Öffentliche Typen in `namespace bgl::scene`:
     ```cpp
     struct PrefabEntry {
         std::string id{};
         std::string resolvedPath{};
         std::shared_ptr<Scene> sourceScene{};
     };

     struct MaterialOverrideRule {
         std::function<bool(const Material&)> predicate{};
         std::function<void(Material&)> mutate{};
     };

     struct InstantiateOptions {
         glm::vec3 position{0.0f};
         glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
         glm::vec3 scale{1.0f};
         std::string_view instanceName{};
         bool isDynamic{false};
         bool castsShadow{true};
         bool canOcclude{true};
         float maxRenderDistance{0.0f};
         int overrideMaterialIndex{-1};
         std::span<const MaterialOverrideRule> materialRules{};
     };

     struct InstantiatedPrefab {
         std::shared_ptr<SceneNode> rootNode{};
         std::vector<int> clonedNodeIndices{};
         std::vector<int> clonedSkinIndices{};
         std::unordered_map<int, int> sourceToTargetNodeIndex{};
     };

     struct ClusterInstance {
         glm::vec3 position{0.0f};
         float yawRad{0.0f};
         glm::vec3 eulerTiltRad{0.0f};
         float scale{1.0f};
         glm::vec4 customData{1.0f, 1.0f, 1.0f, 0.0f};
     };

     struct ClusterOptions {
         float cellSizeM{24.0f};
         float innerRadiusM{0.0f};
         float innerCellSizeM{16.0f};
         float maxRenderDistance{0.0f};
         bool castsShadow{true};
         bool generateTintAndWindPhase{false};
         std::string_view namePrefix{"Cluster"};
     };
     ```
  2. Verhalten von `PrefabLibrary`:
     - Konstruktor: `explicit PrefabLibrary(AssetManager& assetManager);`
     - `core::Result<void> Load(std::string_view id, std::string_view uriOrPath);`
       - Unterstützt lokale Pfade, `vfs://`-URIs (`medieval://...`, `racer://...`) und Remote-URIs über `NetworkFetcher::FetchSync` + `FastGltfLoader::LoadFromMemory` (oder `LoadFromFile` wenn kein URI-Schema).
       - Ruft `sourceScene->Update()` einmalig nach dem Laden auf.
     - `core::Result<void> RegisterInScene(std::string_view id, Scene& targetScene);`
       - Merkt sich pro `(prefabId, &targetScene)` (bzw. löschbar via `ResetRegistrations()`), ob Bilder/Materialien/Meshes schon im `targetScene` registriert wurden! *(Hinweis: Merken per `const Scene*` + optional `ResetRegistrations()` verhindert Doppelregistrierung und erlaubt gleichzeitig die Nutzung mehrerer Scenes.)*
       - Kopiert `cpuImages`, skaliert `targetScene.gpuTextures.resize(targetScene.cpuImages.size())`, remappt alle **10** Texturindizes (`baseColorTextureIndex`, `metallicRoughnessTextureIndex`, `normalTextureIndex`, `occlusionTextureIndex`, `emissiveTextureIndex`, `clearcoatTextureIndex`, `transmissionTextureIndex`, `sheenColorTextureIndex`, `specularTextureIndex`, `thicknessTextureIndex`), dupliziert `Mesh`-Container mit angepasstem `materialIndex` und speichert `meshMap`.
     - `core::Result<InstantiatedPrefab> Instantiate(std::string_view id, Scene& targetScene, const InstantiateOptions& opts = {});`
       - Baut `matRemap` (nur wenn `opts.materialRules` zutreffen → neue `Material`-Einträge einmalig pro `Instantiate`-Aufruf an `targetScene.materials` anhängen).
       - Klont Node-Baum rekursiv inkl. `nodeIndex` in `targetScene.allNodes`, `parent`-Weak-Ptr, `isDynamic`, `castsShadow`, `canOcclude`, `maxRenderDistance`.
       - Klont `Skin`-Einträge unabhängig mit umgemappten `joints` und `skeletonRootNodeIndex`.
     - `core::Result<std::vector<std::shared_ptr<SceneNode>>> InstantiateClustered(std::string_view id, Scene& targetScene, std::span<const ClusterInstance> instances, const ClusterOptions& opts = {});`
       - Gruppiert nach `(isInner, sectorX, sectorZ)` (deterministisch über `std::map`), erzeugt pro Sektor einen nicht-dynamischen Container-Node (`canOcclude = false`), hängt `instanceTransforms` und `instanceCustomData` an alle Mesh-Nodes und ruft `UpdateTransforms` auf.

### Aufgabe 3.2 — `bgl::scene::SubtreeAnimator`
- **Dateien:** Neu `engine/src/scene/SubtreeAnimator.hpp`, `engine/src/scene/SubtreeAnimator.cpp`; editieren `engine/CMakeLists.txt` (`bgl_scene`).
- **Details:**
  1. Unabhängige Per-Instance-Skeletal-Animation auf geklonten `InstantiatedPrefab`-Hierarchien:
     ```cpp
     struct AnimationLodPolicy {
         float cullRadiusM{2.0f};
         float fullRateDistM{18.0f};
         float midRateDistM{38.0f};
         float farIntervalSec{0.08f};
         float maxAnimDistM{75.0f};
     };

     class SubtreeAnimator {
     public:
         uint32_t RegisterActor(const PrefabEntry* sourcePrefab,
                                const InstantiatedPrefab& instance,
                                const Scene& scene,
                                float initialPhaseOffsetSec = 0.0f);
         void UnregisterActor(uint32_t actorId);
         void Clear() noexcept;

         void PlayClip(uint32_t actorId, std::string_view clipName,
                       float crossfadeSec = 0.18f, float speed = 1.0f);

         /// Evaluiert Rest-Pose + Clip/Crossfade unter Berücksichtigung der AnimationLodPolicy.
         bool UpdateActor(uint32_t actorId, float dt, Scene& scene,
                          const glm::vec3& worldPos,
                          const AnimationLodPolicy& lod = {},
                          const glm::vec3* camPos = nullptr,
                          const core::Frustum* frustum = nullptr);

         static void AttachPropToSocket(Scene& scene,
                                        const std::shared_ptr<SceneNode>& socketNode,
                                        const std::shared_ptr<SceneNode>& propRoot,
                                        const glm::vec3& localOffset = glm::vec3{0.0f});
     };
     ```
  2. **Performance-Auflagen:**
     - `RestNodePose` speichert `{targetNodeIndex, translation, rotation, scale}` für alle gemappten Nodes.
     - Bei jedem Evaluationsschritt wird über `sourceToTargetNodeIndex` direkt in `scene.allNodes[targetIdx]` geschrieben; Crossfade nutzt wiederverwendeten Member-Scratch `std::vector<RestNodePose> scratchPrevPose_` (null Heap-Allokationen pro Frame!).
     - Danach werden nur die betroffenen geklonten Nodes mit `UpdateLocalTransform()` und einmalig `actorRoot->UpdateTransforms(glm::mat4{1.0f})` aktualisiert.

### Aufgabe 3.3 — Unit-Tests & Phase-3-Gate
- **Dateien:** Neu `engine/tests/test_prefab_library.cpp`; editieren `engine/CMakeLists.txt` (`bgl_unit_tests`).
- **Tests:**
  - Synthetisches `Scene`-Prefab via `PrefabLibrary` (bzw. testbare `LoadFromScene` / temporäre GLB-Bytes oder friend/helper-Konstruktion) mit 2 Materialien, 1 Mesh, 1 `Skin` (2 Joints), 2 Clips (`Idle` + `Walk`).
  - Prüft Image-/Material-/Mesh-Offset-Remapping bei nicht-leerem `targetScene`.
  - Prüft 2 unabhängige Instanzen: Clip-Wechsel auf Instanz A ändert Instanz B nicht; Crossfade interpoliert erwartungsgemäß.
  - Prüft `InstantiateClustered`: Anzahl erzeugter Sektor-Nodes und `instanceTransforms` / `instanceCustomData`.
  - Prüft `SubtreeAnimator` LOD-Throttling bei großer Distanz (`camPos` > `maxAnimDistM`).
- **Phase-3-Gate:**
  ```bash
  python3 engine/scripts/check_layering.py
  cmake --build build/Release --target bgl_unit_tests -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ```

---

## Phase 4: Engine-Runtime, App-Shell, CLI & Screenshot-Export

**Ziel:** `EngineCore` um den gemeinsamen Event-Pump, HiDPI-Resize-Handling, Screenshot-Export, Fixed-Timestep-Hook, `LoadSpriteTexture` und CLI-Optionen erweitern; `EngineImpl`, `App.cpp` und `asset_inspector` darauf konsolidieren.

### Aufgabe 4.1 — `bgl::engine::CommonCliOptions`
- **Dateien:** Neu `engine/src/engine/CliArgs.hpp`, `engine/src/engine/CliArgs.cpp`; editieren `engine/CMakeLists.txt` (`bgl_engine`).
- **Details:**
  ```cpp
  struct CommonCliOptions {
      uint32_t width{1280};
      uint32_t height{720};
      core::BackendType backend{core::BackendType::Auto};
      bool headless{false};
      bool enableValidation{false};
      uint64_t maxFrames{0};
      std::string screenshotPath{};
      std::string logLevel{"info"};
      bool showHelp{false};
      bool showVersion{false};
      std::vector<std::string_view> remainingArgs{};
  };

  [[nodiscard]] CommonCliOptions ParseCommonCliArgs(int argc, char** argv, uint64_t defaultScreenshotFrames = 10);
  ```
  - Unterstützte Flags: `-w/--width`, `-H/--height`, `-b/--backend <auto|vulkan|webgpu>`, `--headless`, `--validation`, `--frames <N>`, `--screenshot <path>` (setzt `headless = true` und `maxFrames = defaultScreenshotFrames`, falls `--frames` nicht explizit gesetzt wurde), `-l/--log-level <lvl>`, `-h/--help`, `-v/--version`. Unterstützt sowohl `--flag val` als auch `--flag=val`.
  - Alles andere (z. B. `--track`, `--car`, `--instant-build`, `--rt`, positionale Pfade) bleibt in exakt derselben Reihenfolge in `remainingArgs`.

### Aufgabe 4.2 — `EngineCore`: `PumpPlatformEvents`, HiDPI-Resize, `SaveScreenshot`, `LoadSpriteTexture`, `Run` & `Shutdown`-Fixes
- **Dateien:** `engine/src/engine/EngineCore.hpp`, `engine/src/engine/EngineCore.cpp`, `engine/src/engine/EngineCoreScene.cpp`
- **Details:**
  1. **HiDPI-Resize (`flaws.md` C-09):**
     - `void HandleWindowResize(uint32_t fallbackW, uint32_t fallbackH)`:
       Abfrage `SDL_GetWindowDrawableSize(nativeWindow_, &dw, &dh)` (falls > 0, sonst Fallback), Aufruf `gpuContext_.Resize(w, h)`, `pipelineManager_.GetPostProcessPass().InvalidateBindGroup()`, und `OnResize(w, h)`.
     - Triggern bei `SDL_WINDOWEVENT_SIZE_CHANGED` (und `SDL_WINDOWEVENT_RESIZED`, falls noch nicht identische Größe).
  2. **Zentraler Event-Pump:**
     ```cpp
     bool PumpPlatformEvents(float dt, ui::UiInputState* optionalUiInput = nullptr);
     ```
     - Führt **genau einmal** pro Frame aus: `BeginInputFrame()`, optional `optionalUiInput->BeginFrame()`, `SDL_PollEvent`-Schleife mit `FeedSdlEvent(ev)`, optional `FeedUiSdlEvent(ev, *optionalUiInput)`, `SDL_QUIT`, `SDL_WINDOWEVENT` (Resize + `FOCUS_LOST`/`FOCUS_GAINED`), `SDL_DROPFILE`/`SDL_DROPTEXT` (merkt URI und ruft nach der Schleife `OnFileDropUri(sanitized)` auf), und Weiterleitung aller Events an virtuelles `OnPlatformEvent(const SDL_Event&)` (unter `#if defined(BGL_PLATFORM_NATIVE)`, mit Forward-Deklaration `union SDL_Event;` in `EngineCore.hpp`).
     - Danach `SyncKeyboardState()` und `gamepad_.Update(dt)`.
  3. **Screenshot & Sprite-Texture:**
     - `core::Result<void> SaveScreenshot(std::string_view outputPath);` → nutzt `gpuContext_.ReadbackHeadlessRGBA8()` + `scene::TextureDecoder::SavePNG(...)`.
     - `core::Result<std::shared_ptr<core::SpriteTexture>> LoadSpriteTexture(std::string_view pathOrUrl, bool nearestFilter = false);`
     - `core::Result<std::shared_ptr<core::SpriteTexture>> LoadSpriteTexture(std::span<const uint8_t> data, std::string_view formatHint = {}, bool nearestFilter = false);`
       *(Aus `Engine.cpp` hierher verschieben, damit auch `MedievalApp`/`FloraSystem`/`RacerApp` diese Methode direkt nutzen können!)*
  4. **Standard-Frame-Loop `EngineCore::Run` + Virtual-Hooks:**
     - Neue virtuelle Hooks an `EngineCore`:
       ```cpp
       virtual void OnResize(uint32_t width, uint32_t height) { (void)width; (void)height; }
       virtual void OnFixedUpdate(float fixedDt) { (void)fixedDt; }
       virtual void OnUpdate(float rawDt, float clampedDt) { (void)rawDt; (void)clampedDt; }
       virtual void OnFileDropUri(std::string_view sanitizedUri);
       #if defined(BGL_PLATFORM_NATIVE)
       virtual void OnPlatformEvent(const SDL_Event& event) { (void)event; }
       #endif
       ```
     - `int Run(const EngineRunConfig& runCfg = {});` kapselt die `steady_clock`-Schleife inkl. `PumpPlatformEvents`, optionalem `fixedTimestepHz`-Accumulator (ruft `OnFixedUpdate` + `IEngineModule::OnFixedUpdate`), `OnUpdate`, `UpdateSimulation`, `Render()`, `maxFrames`-Abbruch und automatischem `SaveScreenshot(runCfg.screenshotPath)` am Ende!
  5. **Fixes aus `flaws.md` C-21:**
     - `ClearSelection()` am Anfang von `EngineCore::Shutdown()` aufrufen.
     - In `PickNodeAt()` (`EngineCoreScene.cpp`): `assets/audio/click.wav` Existenzprüfung beim ersten Aufruf (oder in `Initialize()`) cachen statt `std::filesystem::exists` bei jedem Klick aufzurufen.

### Aufgabe 4.3 — `EngineImpl`, `Engine.cpp` & `App.cpp` entduplizieren
- **Dateien:** `engine/include/bgl/Engine.hpp`, `engine/src/engine/EngineImpl.hpp`, `engine/src/engine/EngineImpl.cpp`, `engine/src/engine/Engine.cpp`, `engine/src/engine/App.cpp`
- **Details:**
  1. `Engine::Impl::PollEvents()` entfernt den eigenen `SDL_PollEvent`-Block und ruft `EngineCore::PumpPlatformEvents(lastDeltaTime_ > 0.0f ? lastDeltaTime_ : 0.016f, &guiInput_)` auf; Resize & Drop laufen über `OnResize` und `OnFileDropUri` Overrides in `Engine::Impl`!
  2. `Engine::LoadSpriteTexture` delegiert direkt an `impl_->LoadSpriteTexture(...)`.
  3. `bgl::Engine` erhält schlanke neue Methoden (`SaveScreenshot`, `SetTimeOfDay`, `GetTimeOfDay`, `SetFixedTimestepHz`, `IsHeadless`), sodass auch `bgl::App`-Nutzer davon profitieren.
  4. `App.cpp` verwendet `engine::ParseCommonCliArgs(argc, argv)` für `--log-level` (Standard `"info"`), `--backend`, `--width`, `--height`, `--headless` und leitet `EngineConfig` weiter.

### Aufgabe 4.4 — `asset_inspector` an das aufgeräumte `EngineCore` anbinden
- **Dateien:** `engine/tools/asset_inspector/Application.hpp`, `engine/tools/asset_inspector/Application.cpp`, `engine/tools/asset_inspector/ApplicationInput.cpp`
- **Details:**
  1. `Application::PumpNativeEvents` delegiert `SDL_PollEvent` an `EngineCore::PumpPlatformEvents(clampedDelta, &uiInput_)` und verarbeitet Tasten-/Maus-Aktionen in `OnPlatformEvent` (bzw. direkt über `bgl::Input`), File-Drop in `OnFileDropUri` (`LoadSceneFromUriAsync`), Resize automatisch in `EngineCore`.
  2. `Application::ApplyGamepadInput` ruft **kein** eigenes `gamepad_.Update(...)` mehr auf, weil `PumpPlatformEvents` das bereits einmalig erledigt hat (nur `const auto& gp{gamepad_.GetState()};` auslesen!).
  3. `Application::Initialize` mountet `Vfs::Instance().MountProjectDefaults("assets://", "engine/assets")` für die Standard-Asset-Suche (`assets://Sponza.glb` / `assets://ToyCar.glb`).

### Aufgabe 4.5 — Tests & Phase-4-Gate
- **Dateien:** `engine/tests/test_engine_api.cpp`, `engine/tests/test_core_arch.cpp`
- **Tests:**
  - `CommonCliArgsTest.ParsesEngineFlagsAndPreservesGameArgs`
  - `EngineCoreTest.HeadlessRunAndScreenshotPng`: `EngineCore` headless 2 Frames via `Run({.maxFrames=2, .screenshotPath=...})` ausführen und prüfen, dass die PNG-Datei existiert und valide PNG-Signatur besitzt.
- **Phase-4-Gate:**
  ```bash
  python3 engine/scripts/check_layering.py
  cmake --build build/Release --target bgl_unit_tests asset_inspector sample_01_hello_engine sample_02_entities_and_lights sample_03_sprites_and_billboards -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ./build/Release/asset_inspector --headless engine/assets/ToyCar.glb
  ```

---

## Phase 5: Shader-Toolchain, `GraphicsPipelineBuilder`, `GpuTextureUtils`, `SelectionRingPass` & `RibbonTrailPass`

**Ziel:** Den RHI-Boilerplate in allen Custom-Passes halbieren, externe Game-Shader + SPIR-V erstklassig in `ShaderManager` unterstützen, `SelectionRingPass` & `RibbonTrailPass` in `bgl_gpu` bereitstellen und `terrain.wgsl`/`water.wgsl` aus `engine/` entfernen.

### Aufgabe 5.1 — `ShaderManager`: Multi-Search-Dirs, VFS-Support, externes `.spv` & `std::to_array`
- **Dateien:** `engine/src/gpu/ShaderManager.hpp`, `engine/src/gpu/ShaderManager.cpp`
- **Details:**
  1. In `ShaderManager.cpp`: `kEmbeddedShaders` und `kEmbeddedSpirvShaders` auf `std::to_array<EmbeddedEntry>({...})` und `std::to_array<EmbeddedSpirvEntry>({...})` umstellen (keine fehleranfällige manuelle Elementzahl mehr!).
  2. Neue API in `ShaderManager`:
     ```cpp
     void AddShaderDirectory(std::filesystem::path dir);
     void ClearExtraShaderDirectories() noexcept;
     ```
     `DetectDefaultShaderDirectory()` prüft `engine/src/gpu/shaders`, `../engine/src/gpu/shaders`, `../../engine/src/gpu/shaders`, `src/gpu/shaders`.
  3. `ReadSourceFile(virtualPath)`:
     - Falls `virtualPath.find("://") != npos`: über `core::Vfs::Instance().ReadText(virtualPath)` lesen.
     - Sonst: in `shaderDir_` und allen `extraShaderDirs_` auf Disk suchen (`std::filesystem::is_regular_file`).
     - Fallback: `GetEmbeddedRaw(virtualPath)`.
  4. **Externes `.spv`-Laden in `LoadAndCompile`:**
     - Wenn `matchesEmbedded == true` → `GetEmbeddedSpirv(virtualPath)`.
     - Sonst: Falls die Entry-`.wgsl` in einem Disk-Verzeichnis `D` als `rel` gefunden wurde, prüfe `<D>/<parent>/spirv/<stem>.spv`. Wenn die `.spv`-Datei existiert **und** `last_write_time(spv) >= max(last_write_time(deps))`, lade die `uint32_t`-Words aus der `.spv`-Datei. (Bei neuerer `.wgsl` durch Live-Edit/Hot-Reload wird automatisch der neue WGSL-Code über Naga kompiliert!)
  5. `LoadShader` / `PollModifiedShaders` tracken jede gefundene Disk-Datei in `shaderDir_` oder `extraShaderDirs_` (oder VFS-aufgelöste Dateien).

### Aufgabe 5.2 — `engine/scripts/compile_shaders_spirv.mjs` generalisieren
- **Dateien:** `engine/scripts/compile_shaders_spirv.mjs`
- **Details:**
  1. Statt fest `../games/3d-racer/src/render/shaders` zu prüfen, scannt das Skript automatisch **alle** `../games/*/src/render/shaders` Verzeichnisse (sowie optional `--dir <path>` für gezieltes Kompilieren).
  2. `preprocessWgsl(entryRelPath, shaderRootDir, extraIncludeRoots)` bekommt `[shaderRootDir, gpuShaderRoot]` als Include-Fallback-Kette, sodass Game-Shader problemlos `#include "common/uniforms.wgsl"` verwenden können!

### Aufgabe 5.3 — `bgl::gpu::GraphicsPipelineBuilder` & `bgl::gpu::GpuTextureUtils`
- **Dateien:** Neu `engine/src/gpu/PipelineBuilder.hpp`, `engine/src/gpu/PipelineBuilder.cpp`, `engine/src/gpu/GpuTextureUtils.hpp`, `engine/src/gpu/GpuTextureUtils.cpp`; editieren `engine/CMakeLists.txt` (`bgl_gpu`).
- **Details:**
  1. `PipelineBuilder.hpp`:
     - `[[nodiscard]] std::span<const rhi::VertexAttribute> CoreVertexAttributes() noexcept;`
     - `[[nodiscard]] rhi::VertexBufferLayout CoreVertexBufferLayout() noexcept;`
     - `class GraphicsPipelineBuilder`:
       - Fluent-Setter: `SetLabel`, `SetShader(ShaderModuleHandle, vsEntry, fsEntry)`, `AddBindGroupLayout`, `SetVertexLayouts`, `UseCoreVertexLayout()`, `SetColorFormat` (Default `Context::GetHdrFormat()`), `SetBlendState` (Default `BlendState::Opaque()`), `SetSampleCount`, `SetDepthFormat` (Default `Format::Depth24Plus`), `SetDepthWrite`, `SetDepthCompare`, `SetDepthBias`, `SetCullMode`, `SetTopology`.
       - `[[nodiscard]] core::Result<BuiltGraphicsPipeline> Build(rhi::Device* device) const;` erzeugt `UniquePipelineLayout` + `UniqueRenderPipeline`.
     - `template <typename UniformT> struct UniformBindGroup`: Kapselt `UniqueBuffer`, `UniqueBindGroupLayout`, `UniqueBindGroup` + `Initialize(Device*, label, stageFlags, extraEntries...)` + `Update(Device*, const UniformT&)`.
  2. `GpuTextureUtils.hpp/.cpp`:
     ```cpp
     struct Texture2DLoadOptions {
         std::string_view label{"Texture2D"};
         bool srgb{true};
         bool generateMips{true};
         rhi::AddressMode addressMode{rhi::AddressMode::Repeat};
         uint16_t maxAnisotropy{16};
     };
     struct LoadedTexture2D {
         rhi::UniqueTexture texture{};
         rhi::UniqueTextureView view{};
         rhi::UniqueSampler sampler{};
         uint32_t width{0};
         uint32_t height{0};
         uint32_t mipLevels{1};
     };
     [[nodiscard]] core::Result<LoadedTexture2D>
     LoadTexture2DFromMemory(rhi::Device* device, std::span<const uint8_t> encodedBytes,
                             std::string_view formatHint = {}, const Texture2DLoadOptions& opts = {});
     [[nodiscard]] core::Result<LoadedTexture2D>
     LoadTexture2DFromUri(rhi::Device* device, std::string_view uriOrPath,
                          const Texture2DLoadOptions& opts = {});
     ```
     - **Wichtiger Fix (`flaws.md` S-03):** Bei `opts.srgb == true && opts.generateMips` darf Box-Downsampling der Mips **nicht** roh auf sRGB-Bytes gerechnet werden! Konvertiere jeden 2×2-Texel vor dem Mitteln in Linearraum (`pow(c/255, 2.2)` bzw. exakte sRGB-LUT) und nach dem Mitteln zurück nach sRGB — oder nutze die GPU-Mipmap-Pipeline (`EncodeGpuMipChain`). Damit behebt `GpuTextureUtils` direkt das systematische Abdunkeln in `TerrainPass.cpp`!

### Aufgabe 5.4 — `SelectionRingPass` & `RibbonTrailPass` in `bgl_gpu`
- **Dateien:** Neu `engine/src/gpu/SelectionRingPass.hpp`, `engine/src/gpu/SelectionRingPass.cpp`, `engine/src/gpu/RibbonTrailPass.hpp`, `engine/src/gpu/RibbonTrailPass.cpp`, `engine/src/gpu/shaders/ribbon_trail.wgsl`; editieren `engine/src/gpu/shaders/selection_ring.wgsl`, `engine/src/gpu/ShaderManager.cpp`, `engine/CMakeLists.txt`.
- **Details:**
  1. **`bgl::gpu::SelectionRingPass`** (verallgemeinert `medieval::render::Overlay3D`, nutzt `selection_ring.wgsl`):
     - `Initialize(rhi::Device* device, uint32_t sampleCount)` (intern mit `GraphicsPipelineBuilder`!)
     - `RenderRing(rhi::RenderPassEncoder& pass, const FrameView& frameView, const glm::vec3& centerWorld, float radius, const glm::vec3& rgbColor, float timeSec)`
     - `Shutdown() noexcept`
     - In `selection_ring.wgsl`: `fwidth(r)` Anti-Aliasing (`flaws.md` S-18) ergänzen.
     - `selection_ring.spv` über `compile_shaders_spirv.mjs` erzeugen und in `ShaderManager.cpp` `kEmbeddedSpirvShaders` registrieren (`flaws.md` P-15 fix!).
  2. **`bgl::gpu::RibbonTrailPass`** (verallgemeinert `racer::render::SkidmarkPass`):
     - `struct RibbonTrailConfig { uint32_t maxQuads{8192}; uint32_t maxTrails{16}; float widthM{0.28f}; glm::vec4 baseColor{0.06f, 0.06f, 0.07f, 0.90f}; int32_t depthBias{-2}; float depthBiasSlopeScale{-1.0f}; bool additiveBlend{false}; };`
     - `Initialize(rhi::Device*, uint32_t sampleCount, const RibbonTrailConfig& cfg = {})`
     - `EmitSegment(uint32_t trailIdx, const glm::vec3& contactPos, const glm::vec3& rightDir, float alpha, bool active)` (Ringpuffer, 0 Heap-Allokation pro Frame)
     - `Clear() noexcept`, `Render(rhi::RenderPassEncoder&, const FrameView&)`, `Shutdown() noexcept`
     - `engine/src/gpu/shaders/ribbon_trail.wgsl` + `ribbon_trail.spv` in `ShaderManager.cpp` `#embed`den.

### Aufgabe 5.5 — `terrain.wgsl` & `water.wgsl` aus `engine/` nach `games/medieval/` umziehen
- **Dateien:**
  - Verschieben: `engine/src/gpu/shaders/terrain.wgsl` → `games/medieval/src/render/shaders/terrain.wgsl`
  - Verschieben: `engine/src/gpu/shaders/water.wgsl` → `games/medieval/src/render/shaders/water.wgsl`
  - Löschen: `engine/src/gpu/shaders/spirv/terrain.spv`, `engine/src/gpu/shaders/spirv/water.spv`
  - Editieren: `engine/src/gpu/ShaderManager.cpp` (`kEmbTerrain`, `kEmbWater` entfernen)
  - Editieren (Übergangs-Hook in Phase 5, damit `medieval_game` sofort baut): In `MedievalApp::Initialize` `ShaderManager::Instance().AddShaderDirectory(...)` auf `games/medieval/src/render/shaders` zeigen lassen und `node engine/scripts/compile_shaders_spirv.mjs` ausführen.

### Aufgabe 5.6 — Tests & Phase-5-Gate
- **Dateien:** `engine/tests/test_shaders_pipeline_safety.cpp`, `engine/tests/test_rendering_features.cpp`, `engine/tests/test_wgsl_compilation.cpp`
- **Tests:**
  - `ShaderManagerTest.ExtraDirectoryAndExternalSpirv`: Temp-Verzeichnis hinzufügen, WGSL kompilieren.
  - `GpuTextureUtilsTest.SrgbMipDoesNotDarkenLinearHalf`: Prüft, dass 2×2 Pixel `(255, 255, 255)` + `(0, 0, 0)` im sRGB-Mip ≈ `188` statt `127` liefert!
  - `SelectionRingAndRibbonTrailTest`: Headless Initialisierung + `EmitSegment` + `Render` (skip if no GPU).
- **Phase-5-Gate:**
  ```bash
  node engine/scripts/compile_shaders_spirv.mjs
  node engine/scripts/compile_shaders_spirv.mjs --check
  python3 engine/scripts/check_layering.py
  python3 engine/scripts/check_shader_sync.py
  cmake --build build/Release --target bgl_unit_tests medieval_game 3d_racer -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ./build/Release/medieval_game --headless --frames 6 --screenshot /tmp/p5_medieval.png
  ```

---

## Phase 6: UI-Helfer, Theme-Presets & Loading-Overlay (`bgl_ui`)

**Ziel:** Wiederkehrende UI-Bausteine (`ProjectWorldToScreen`, `ComputeGridIconUv`, `UiThemePreset`, `UiLoadingOverlay`) in `bgl_ui` zentralisieren.

### Aufgabe 6.1 — 3D-zu-2D-Projektion & Grid-Atlas-UVs in `UiContext`
- **Dateien:** `engine/src/ui/UiContext.hpp`, `engine/src/ui/UiTree.cpp` (oder `UiOverlays.cpp`)
- **Details:**
  ```cpp
  [[nodiscard]] static std::optional<glm::vec2>
  ProjectWorldToScreen(const glm::vec3& worldPos, const glm::mat4& viewProj,
                       uint32_t viewportW, uint32_t viewportH,
                       bool rejectOutsideViewport = true) noexcept;

  [[nodiscard]] static glm::vec4
  ComputeGridIconUv(uint32_t iconIndex, uint32_t cols, uint32_t rows, float pad = 0.002f) noexcept;
  ```
  - Clip-Prüfung: `clip.w <= 1e-4f` → `std::nullopt`. NDC `[-1, 1]` nach Top-Left-Pixel `sx = (ndc.x * 0.5f + 0.5f) * vpW`, `sy = (0.5f - ndc.y * 0.5f) * vpH`.

### Aufgabe 6.2 — `UiThemePreset` & `ApplyThemePreset`
- **Dateien:** `engine/src/ui/UiThemeSheet.hpp`, `engine/src/ui/UiThemeSheet.cpp`, `engine/src/ui/UiContext.hpp`
- **Details:**
  - `enum class UiThemePreset : uint8_t { DarkStudio = 0, ParchmentOak = 1, NeonArcade = 2 };`
  - `void ApplyThemePreset(UiThemePreset preset);` an `UiContext` — enthält exakt die abgestimmten Paletten aus `GameHud` (`ParchmentOak`) und `RacerHud` (`NeonArcade`) sowie `DarkStudio` als Default.

### Aufgabe 6.3 — `bgl::ui::UiLoadingOverlay`
- **Dateien:** Neu `engine/src/ui/UiLoadingOverlay.hpp`, `engine/src/ui/UiLoadingOverlay.cpp`; editieren `engine/CMakeLists.txt` (`bgl_ui`).
- **Details:**
  - Kapselt Panel + Titel + Status-Label + Progressbar + Sanftes-Ausblenden (`Initialize(UiContext&)`, `Show(title, status, progress01)`, `Update(progress01, status)`, `Hide(immediate)`, `Tick(dt)`, `IsVisible()`).

### Aufgabe 6.4 — Unit-Tests & Phase-6-Gate
- **Dateien:** `engine/tests/test_retained_ui.cpp`
- **Tests:**
  - `UiHelpersTest.ProjectWorldToScreenClipping`: Vor Kamera vs. hinter Kamera (`std::nullopt`) vs. außerhalb Viewport.
  - `UiHelpersTest.ComputeGridIconUv`: Grid-Indizes mit Padding prüfen.
  - `UiHelpersTest.ThemePresetsAndLoadingOverlay`: Presets & `UiLoadingOverlay`-Zustandswechsel prüfen.
- **Phase-6-Gate:**
  ```bash
  python3 engine/scripts/check_layering.py
  cmake --build build/Release --target bgl_unit_tests -j8
  ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
  ```

---

## Phase 7: Migration `games/3d-racer` auf die aufgeräumte Engine

**Ziel:** `games/3d-racer` von allen duplizierten Hilfssystemen befreien, ohne laufende `3d-racer`-Mechaniken (`LoadStage`, `120 Hz` Substeps, `alpha`-Interpolation, Gameplay/Physik) zu verändern.

> **WICHTIG:** Vor jedem Edit in `games/3d-racer/` den aktuellen Stand der jeweiligen Datei lesen (es können uncommittete Änderungen vorliegen).

### Aufgabe 7.1 — `games/3d-racer/CMakeLists.txt` & Bereinigung toter Helfer
- **Dateien:** `games/3d-racer/CMakeLists.txt`; nach Umstellung in 7.2–7.4 löschen: `games/3d-racer/src/render/ShaderLoader.hpp`, `games/3d-racer/tools/compile_racer_shaders.mjs`, `games/3d-racer/src/app/ConfigHotReload.hpp`, `games/3d-racer/src/app/ConfigHotReload.cpp`.
- **Details:**
  - `find_package(PNG REQUIRED)` und `PNG::PNG` aus `target_link_libraries(3d_racer ...)` entfernen.
  - `src/app/ConfigHotReload.cpp` aus `add_executable(3d_racer ...)` entfernen (ersetzt durch `bgl::core::FileWatcher`).

### Aufgabe 7.2 — `main.cpp` & `RacerApp` auf `CommonCliOptions`, `Vfs`, `FileWatcher`, `PumpPlatformEvents`, `Input` & `SaveScreenshot`
- **Dateien:** `games/3d-racer/src/app/main.cpp`, `RacerApp.hpp`, `RacerApp.cpp`, `InputRouter.hpp`, `InputRouter.cpp`, `HapticMixer.hpp`, `HapticMixer.cpp`
- **Details:**
  1. `main.cpp`: Nutzt `bgl::engine::ParseCommonCliArgs(argc, argv, 12)` und parst aus `remainingArgs` nur `--no-focus-pause`, `--rt`, `--weather`, `--time`, `--track`, `--car`.
  2. `RacerApp::Initialize`:
     - `Vfs::Instance().MountProjectDefaults("racer://", "games/3d-racer");` (mit lokalem Fallback über `RacerPaths.hpp`, falls aus Unterordner gestartet wird).
     - `ShaderManager::Instance().AddShaderDirectory(...)` auf `games/3d-racer/src/render/shaders` registrieren; lokale `ResolveEngineShaderDirectory()` entfernen!
     - `bgl::core::FileWatcher hotReload_{0.5f};` (`Watch("car", resolvedCarPath_)`, `Watch("track", resolvedTrackPath_)`) statt `ConfigHotReload`.
  3. `RacerApp::Run` / `PumpEventsAndInput`:
     - `RacerApp::SaveScreenshotPng` und `#include <png.h>` entfernen → `EngineCore::SaveScreenshot(...)` nutzen.
     - Eigene `SDL_PollEvent`-Schleife in `PumpEventsAndInput` durch `EngineCore::PumpPlatformEvents(rawDt, &uiInput_)` ersetzen; Tasten F3..F8, V, H, Bracket/G/F12 über `bgl::Input::IsKeyPressed(...)` (nutzt die in Phase 2 ergänzten Keys `LeftBracket`/`RightBracket`!) oder `OnPlatformEvent` abfragen — `#include <SDL2/SDL.h>` komplett aus `RacerApp.cpp` entfernen!
     - `InputRouter` und `HapticMixer` beziehen Gamepad-State über `EngineCore::GetGamepad()` / `bgl::Input::RumbleGamepad(...)` (ohne doppeltes `Update()`).
     - **Staged-Loading (`LoadStage`) + `120 Hz` Substep-Schleife mit `alpha`-Interpolation in `RacerApp::Run()` unverändert beibehalten**, damit Ladebildschirm und Smoothness exakt erhalten bleiben.

### Aufgabe 7.3 — `RacerPrefabManager` auf `bgl::scene::PrefabLibrary` umstellen
- **Dateien:** `games/3d-racer/src/render/RacerPrefabManager.hpp`, `games/3d-racer/src/render/RacerPrefabManager.cpp`
- **Details:**
  - `PrefabData`, `LoadPrefab`, `RegisterInScene`, `RemapMaterial`, `CloneSubtree`, `FindNode` und `SpawnInstancedProps` durch `bgl::scene::PrefabLibrary` ersetzen.
  - Rival-Tinting (`ShouldTintCarMaterial`) als `MaterialOverrideRule` übergeben; Ghost-Hologramm über `overrideMaterialIndex`; `SpawnInstancedProps` delegiert an `library_.InstantiateClustered(...)` (`cellSizeM = 150.0f`).
  - `RacerPrefabManager` behält ausschließlich Fahrzeug-Rig-Bindings (`CarVisualRig`, `SyncCarPose`, `SyncGhostPose`) und `PopulateTrackScenery`.

### Aufgabe 7.4 — `SkidmarkPass` & Racer-Render-Passes mit `RibbonTrailPass`, `GraphicsPipelineBuilder` & `ShaderManager`
- **Dateien:** `games/3d-racer/src/render/SkidmarkPass.hpp/.cpp`, `TrackPass.hpp/.cpp`, `BeachTerrainPass.hpp/.cpp`, `OceanPass.hpp/.cpp`, `MinimapPass.hpp/.cpp`
- **Details:**
  1. `SkidmarkPass` auf `bgl::gpu::RibbonTrailPass` umstellen (oder als `bgl::gpu::RibbonTrailPass` direkt in `RacerApp` einbinden).
  2. In `TrackPass`, `BeachTerrainPass`, `OceanPass`, `MinimapPass`:
     - `LoadRacerShader` durch `bgl::gpu::ShaderManager::Instance().LoadAndCompile(device_, "<name>.wgsl", "<Label>", true)` ersetzen.
     - Alle manuellen `CreateBindGroupLayout`/`CreatePipelineLayout`/`CreateRenderPipeline`-Blöcke durch `bgl::gpu::GraphicsPipelineBuilder` verkürzen.
     - Alle `bgl::gpu::BufferHandle` / `ShaderModuleHandle` usw. durch `bgl::rhi::Unique*` (bzw. `bgl::gpu::Owned*`) ersetzen (`flaws.md` R-20).

### Aufgabe 7.5 — `RacerHud` auf `UiThemePreset`, `ProjectWorldToScreen` & `UiLoadingOverlay`
- **Dateien:** `games/3d-racer/src/render/RacerHud.hpp`, `games/3d-racer/src/render/RacerHud.cpp`
- **Details:**
  - `ui_.ApplyThemePreset(bgl::ui::UiThemePreset::NeonArcade);`
  - `bgl::ui::UiContext::ProjectWorldToScreen(...)` für `driftWorldPanel_` nutzen.
  - `bgl::ui::UiLoadingOverlay` für Ladebildschirm-Overlay nutzen.

### Aufgabe 7.6 — Phase-7-Gate
```bash
node engine/scripts/compile_shaders_spirv.mjs --check
python3 engine/scripts/check_layering.py
cmake --build build/Release --target 3d_racer racer_sim_tests -j8
ctest --test-dir build/Release --output-on-failure -R "racer_sim"
./build/Release/3d_racer --headless --frames 12 --screenshot /tmp/p7_racer.png
./build/Release/3d_racer --headless --frames 12 --weather rain --time night --screenshot /tmp/p7_racer_rain_night.png
```

---

## Phase 8: Migration `games/medieval` & End-Aufräumen

**Ziel:** `games/medieval` auf die neuen Engine-Komponenten umstellen, Duplikate entfernen und Engine/Docs/Layering abschließend aufräumen.

### Aufgabe 8.1 — `games/medieval/CMakeLists.txt` & `main.cpp`
- **Dateien:** `games/medieval/CMakeLists.txt`, `games/medieval/src/main.cpp`
- **Details:**
  - `find_package(PNG REQUIRED)` und `PNG::PNG` aus `CMakeLists.txt` entfernen.
  - `main.cpp` nutzt `bgl::engine::ParseCommonCliArgs(argc, argv, 6)` + `--instant-build` aus `remainingArgs`.

### Aufgabe 8.2 — `MedievalApp` auf `Vfs`, `EngineCore::PumpPlatformEvents`/`SaveScreenshot`, `bgl::Input` & `DetachNode`
- **Dateien:** `games/medieval/src/MedievalApp.hpp`, `games/medieval/src/MedievalApp.cpp`
- **Details:**
  1. Lokale `ResolveShaderDirectory()` entfernen; `Vfs::Instance().MountProjectDefaults("medieval://", "games/medieval")` nutzen.
  2. `MedievalApp::SaveScreenshotPng` und `#include <png.h>` entfernen → `EngineCore::SaveScreenshot(...)`.
  3. `MedievalApp::gamepad_` und `SDL_PollEvent`-Schleife entfernen → `EngineCore::PumpPlatformEvents(dt, hudReady_ ? &uiInput_ : nullptr)`, Hotkeys & Klick/Drag-Erkennung über `bgl::Input` (`IsKeyPressed`, `IsMousePressed`, `IsMouseReleased`, `MousePosition`) und `bgl::Input::IsGamepadButtonPressed` / `RumbleGamepad` — `#include <SDL2/SDL.h>` komplett aus `MedievalApp.cpp` entfernen!
  4. `activeScene_->rootNodes` manuelles Erase durch `activeScene_->DetachNode(...)` ersetzen.

### Aufgabe 8.3 — `PrefabRegistry`, `FloraSystem` & `VillagerAnim` auf `PrefabLibrary` & `SubtreeAnimator`
- **Dateien:** `games/medieval/src/render/PrefabRegistry.hpp/.cpp`, `FloraSystem.hpp/.cpp`, `VillagerAnim.hpp/.cpp`, `games/medieval/CMakeLists.txt`
- **Details:**
  1. `PrefabRegistry` auf dünnen Adapter um `bgl::scene::PrefabLibrary` verschlanken (oder komplett in `MedievalApp` + `FloraSystem` + `VillagerAnim` durch `bgl::scene::PrefabLibrary` ersetzen).
  2. `FloraSystem`:
     - `AddGroupInstance` / `SyncGroupTransforms` nutzt `PrefabLibrary::InstantiateClustered` (`innerRadiusM = 36.0f`, `innerCellSizeM = 16.0f`, `cellSizeM = 24.0f`, `generateTintAndWindPhase = true`).
     - `LoadSpritePng` nutzt `EngineCore::LoadSpriteTexture` (über `medieval://...` VFS-Pfad) statt eigenem PNG-Decode!
  3. `VillagerAnim`: Nutzt `bgl::scene::SubtreeAnimator` (`RegisterActor`, `PlayClip(..., 0.18f)`, `UpdateActor(..., lod, &camPos, &viewFrustum)`, `AttachPropToSocket`); `VillagerAnim` behält nur `ClipForVillagerState`, `ClipForAnimal`, Socket-Prop-Auswahl und `UpdateBuildingVisual`.

### Aufgabe 8.4 — `Overlay3D`, `TerrainPass` & `WaterPass` auf Engine-Passes & Builder umstellen
- **Dateien:** `games/medieval/src/render/Overlay3D.hpp/.cpp` (entfernen oder `using Overlay3D = bgl::gpu::SelectionRingPass;`), `TerrainPass.hpp/.cpp`, `WaterPass.hpp/.cpp`, `games/medieval/CMakeLists.txt`
- **Details:**
  1. `MedievalApp` nutzt direkt `bgl::gpu::SelectionRingPass` (und `Overlay3D.cpp` wird gelöscht).
  2. `TerrainPass::LoadPngTexture` durch `bgl::gpu::GpuTextureUtils::LoadTexture2DFromUri(..., {.srgb = true, .generateMips = true})` ersetzen (fixt `flaws.md` S-03!).
  3. `TerrainPass` und `WaterPass` nutzen `bgl::gpu::GraphicsPipelineBuilder` und `ShaderManager::LoadAndCompile(device_, "terrain.wgsl" / "water.wgsl", ...)`.

### Aufgabe 8.5 — `GameHud` auf `UiThemePreset::ParchmentOak`, `ProjectWorldToScreen`, `ComputeGridIconUv` & `FrameStats`
- **Dateien:** `games/medieval/src/render/GameHud.hpp`, `games/medieval/src/render/GameHud.cpp`
- **Details:**
  - `ui_.ApplyThemePreset(bgl::ui::UiThemePreset::ParchmentOak);`
  - `IconUv` durch `bgl::ui::UiContext::ComputeGridIconUv(..., 8, 8, 0.002f)` ersetzen.
  - Warn-Badges durch `bgl::ui::UiContext::ProjectWorldToScreen(...)` ersetzen.
  - `fpsEma_` / `frameMsHistory_` durch `bgl::core::FrameStats` ersetzen.

### Aufgabe 8.6 — End-Aufräumen in `engine/`, `Taskfile.yml`, `check_layering.py` & Doku
- **Dateien:**
  - `engine/src/gpu/Handle.hpp`: Per `grep -rnE "bgl::gpu::(BufferHandle|TextureHandle|ShaderModuleHandle|RenderPipelineHandle|BindGroupHandle)" engine/ games/` prüfen, dass keine Legacy-Aliase mehr genutzt werden; anschließend als `[[deprecated("Use bgl::rhi::Unique* or bgl::gpu::Owned*")]]` markieren (`flaws.md` R-20).
  - `engine/scripts/check_layering.py`: Prüfen/ergänzen, dass `games/*/src/app` und `games/*/src/render` kein `<png.h>` direkt inkludieren.
  - `Taskfile.yml`: Einheitlichen `compile-shaders`-Task ergänzen (`node engine/scripts/compile_shaders_spirv.mjs`).
  - `docs/engine/ENGINE.md`, `docs/game/GAME.md`, `docs/engine/AGENT_INSTRUCTIONS.md`: Kurz auf neue wiederverwendbare Engine-Komponenten und die geänderten Game-Shader-Pfade hinweisen; `task docs` ohne Doxygen-Warnungen prüfen.

### Aufgabe 8.7 — Finales Gesamt-Gate
```bash
node engine/scripts/compile_shaders_spirv.mjs --check
python3 engine/scripts/check_layering.py
python3 engine/scripts/check_shader_sync.py
cmake --build build/Release -j8
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
./build/Release/asset_inspector --headless engine/assets/ToyCar.glb
./build/Release/medieval_game --headless --frames 6 --screenshot /tmp/final_medieval.png
./build/Release/3d_racer --headless --frames 12 --screenshot /tmp/final_racer.png
task format
```

---

## Anhang: Erwartete Code-Einsparung & Risiko-Übersicht

| Baustein | Einsparung in Games/Tools | Behobene Bugs / Nebeneffekte | Hauptrisiko & Absicherung |
| :--- | :--- | :--- | :--- |
| `PrefabLibrary` + `SubtreeAnimator` + `SceneNode`-Helfer | ~700 Zeilen in `medieval` + `3d-racer` | Sauberes Material-/Skin-Remapping über alle 10 Textur-Slots | Tint-Regeln & Joint-Indizes → `test_prefab_library.cpp` in Phase 3 |
| `EngineCore` Event-Pump / CLI / `SaveScreenshot` / `LoadSpriteTexture` | ~500 Zeilen in `MedievalApp`, `RacerApp`, `Application` | HiDPI Resize (`C-09`), Shutdown `selectedNode_` (`C-21`), `click.wav` Syscall, kein `PNG::PNG` in Games | `LoadStage` + `120 Hz` `alpha`-Interpolation in `RacerApp` bleiben erhalten |
| `GraphicsPipelineBuilder` + `GpuTextureUtils` + `SelectionRingPass` + `RibbonTrailPass` | ~500 Zeilen RHI-Boilerplate über 8 Game-Passes | sRGB-Mip-Abdunkeln in `TerrainPass` (`S-03`), `selection_ring` AA (`S-18`) + SPIR-V, `Handle.hpp` (`R-20`) | `sampleCount` & `HdrFormat` explizit im Builder parametrisiert |
| `ShaderManager` Multi-Dir + `compile_shaders_spirv.mjs` + Shader-Umzug | Entfernt `ShaderLoader.hpp` & `compile_racer_shaders.mjs`, saubere Engine/Game-Grenze | `terrain.wgsl`/`water.wgsl` raus aus `engine/`, `std::to_array` statt manueller Größen | `--check` Gate in Phase 5, 7, 8 |
| `bgl::Input` Gamepad + `Key`s + `InputState` Latches + `FileWatcher` + UI-Helfer | ~300 Zeilen + kein `<SDL2/SDL.h>` in Game-Apps | Sub-Frame-Klicks & Focus-Lost (`C-17`), zentrales Single-Poll Gamepad | `bgl_unit_tests` + `test_input_state.cpp` + `test_retained_ui.cpp` |
