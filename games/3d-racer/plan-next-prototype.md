# 3D Arcade Racer — Gesamtplan für Gemini Helium (v0.3 Abschluss + v0.4 Hyper-Detail Prototyp)

> **Ziel-Modell:** **Gemini Helium** (optimiert für präzise, kleinteilige Abarbeitung ohne Mehrdeutigkeit).
> **Empfohlenes Thinking Effort:**
> - **Teil A (Phasen 2–3, Abschluss aktueller Prototyp):** **`High`** (oder **`XHigh`** in einem Rutsch).
> - **Teil B (Blöcke H1–H7, „Next-Gen Hyper-Detail“ Prototyp v0.4):** **`XHigh`** bei Komplett-Ausführung bzw. **`High`** Block für Block (`H1` → `H7` einzeln abarbeiten!).
> **WICHTIG — Projektstand vor Start:** Der Großteil von v0.3 (Engine-CSM/AA/SSR/IBL/LensFlare/GPU-Partikel, Multi-Biom-Track/Terrain/Ozean-Shader, 3 Fahrzeug-GLBs + Configs, 3 Strecken-JSONs, 60 Biom-Props, 31 Audio-WAVs, `racer_sim`, `3d_racer` App/VFX/HUD/Audio) wurde bereits implementiert und kompiliert (`3d_racer` und `racer_sim_tests` linken sauber `[106/106]`).
> **Arbeitsregel für Gemini Helium:** Zuerst **Teil A (Phasen 1 → 2 → 3)** komplett grün machen und verifizieren! Danach nahtlos **Teil B (Blöcke H1 → H7)** Block für Block auf diesem stabilen Fundament umsetzen. **Nichts aus Abschnitt 0 neu schreiben!**

---

## 0. Verifizierter Ist-Stand (Bereits fertig — NICHT erneut umbauen)

- **Engine (`engine/src/gpu/` & `shaders/`):**
  - [`ShadowPass.hpp`](../../engine/src/gpu/ShadowPass.hpp) / [`ShadowPass.cpp`](../../engine/src/gpu/ShadowPass.cpp): `cascadePerDrawScratch_` (`3 × N`), `cascadeByteOffset` & `extraCasters(pass, cascadeViewProj_[c])` fertig.
  - [`PostProcessPassRender.cpp`](../../engine/src/gpu/PostProcessPassRender.cpp), [`fxaa.wgsl`](../../engine/src/gpu/shaders/fxaa.wgsl), [`pbr.wgsl`](../../engine/src/gpu/shaders/pbr.wgsl), [`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl): `needsLinearDepth`-Fix für SSR/GodRays/LensFlare, 8-Step FXAA, Specular AA, 24-Step/38 m SSR, 5-Tap-Okklusions-Lens-Flare + Anamorphic Streak fertig.
  - [`Pipeline.hpp`](../../engine/src/gpu/Pipeline.hpp), [`PipelineIBL.cpp`](../../engine/src/gpu/PipelineIBL.cpp), [`GpuParticleSystem.hpp`](../../engine/src/gpu/GpuParticleSystem.hpp) / [`.cpp`](../../engine/src/gpu/GpuParticleSystem.cpp), [`particles_sim.wgsl`](../../engine/src/gpu/shaders/particles_sim.wgsl), [`particles_render.wgsl`](../../engine/src/gpu/shaders/particles_render.wgsl): `256 px` Cubemap mit `customSunDir`, `additiveBlend`, Curl-Turbulenz & Velocity-Streaks fertig.
  - Alle 43 Engine-Shader SPIR-V-validiert; `check_layering.py` und `check_shader_sync.py` ohne Fehler.
- **Racer-Shader & Track/Biom-Rendering (`games/3d-racer/src/render/`):**
  - [`TrackPass`](src/render/TrackPass.cpp) (4-Slot-Shadow-UBO + `envSampler_`), [`TrackMeshBuilder`](src/render/TrackMeshBuilder.cpp) (`1 m` Schrittweite, `10` Road-Cols, 5-Punkt-Curbs, 7-Punkt-Barrieren), [`BiomeTerrainHeight.hpp`](src/render/BiomeTerrainHeight.hpp), [`BeachTerrainPass`](src/render/BeachTerrainPass.cpp) (`kGridN = 320`, 3 Biome), [`OceanPass`](src/render/OceanPass.cpp) (`kGridN = 256`, `rainIntensity`), [`MinimapPass`](src/render/MinimapPass.cpp), [`SkidmarkPass`](src/render/SkidmarkPass.cpp) sowie alle 6 Racer-WGSL-Shader kompiliert & fertig.
- **Simulation (`games/3d-racer/src/sim/`):**
  - `TrackSpline`, `AiRivalController`, `GhostRecorder`, `RaceSession`, `RaceWorld`, `ConfigLoader` kompiliert.
  - **`racer_sim_tests` Stand:** `11 / 12` Tests bestehen; **1 Test schlägt fehl:** `AirborneTest.SharpCrestTriggersAirborneAndLandingEvent`.
- **Assets & Audio:**
  - `assets/models/car/{coupe,apex_s,phantom_r}.glb` + `data/cars/{coupe,apex_s,phantom_r}.json` existieren (0 Validator-Errors).
  - 31 Beach-, 15 Alpine- und 14 Canyon-GLBs + `data/tracks/{coral_coast,alpine_ridge,red_rock_arch}.json` + 30 WAVs existieren (alle von den JSONs referenzierten Dateien vorhanden, 0 Validator-Errors, allerdings teilweise deutlich unter dem High-Poly-Tri-Budget — siehe Phase 2).
- **Noch ausstehend (in diesem Plan zu erledigen):**
  - **Teil A (`1.0`–`1.5`, Phase 2–3):** 4 verifizierte Engine-/Grafik-Blocker aus `flaws.md` (`S-01` AgX Doppel-Gamma, `P-02` ClampToEdge-Sampler, `C-02` Occluder-Gate, `PP-01`/`PP-02`), 5 Sim-/App-/Render-Aufgaben (`1.1`–`1.5`), High-Poly Tri-Budget-Nachschärfung + Validator (`Phase 2`), sowie `bgl_unit_tests` + `ctest` + 5 Headless-Screenshots (`Phase 3`),
  - **Teil B (`H1`–`H7`, v0.4 Hyper-Detail & offene Roadmap-Punkte aus `uebersicht-gameplay.md` & `flaws.md`):** Texturierte 65k–95k Cars mit voller Mechanik, belebte Hintergründe/Vögel/Tribüne/Drohne, **Biom #4 *Bay Bridge Metro* (`city`, Viadukt-Unterbau, Arch-Clamp)**, **Soft-Particles**, Radial Motion Blur, `flaws.md` Glas-/IBL-/GTAO-/Bloom-/Sterne-Fixes, sowie *Drift Attack*, *4-Biom-Grand-Prix*, *Apex/Near-Miss/Overdrive*, *Photo-Mode 2.0*, RPM-/Split-HUD & Audio.

---

## 1. Zwingende Umgebungs- & Engine-Regeln (Vor dem ersten Edit lesen!)

1. **SPIR-V Compiler-Umgebungsvariable:** In dieser Umgebung muss **vor jedem** Shader-Skript `NAGA_WASM_PATH` gesetzt sein:
   ```bash
   NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check
   NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs
   ```
   (`compile_racer_shaders.mjs` unterstützt **kein** `#include` — falls du WGSL änderst, Funktionen direkt einbetten.)
2. **Parallelität beim Bauen:** Immer `cmake --build build/Release --target ... -j8` nutzen (nie `-j` ohne Zahl, um OOM durch unbegrenzte Compiler-Prozesse zu vermeiden).
3. **`ctest -R` ist Case-Sensitiv:** Die CTest-Namen aus `gtest_discover_tests(racer_sim_tests)` beginnen mit Großbuchstaben (`RacerSmokeTest...`, `TrackSplineTest...`, `ArcadeCarTest...`, `RaceSessionTest...`, `AiRivalsTest...`, `GhostRecorderTest...`, `AirborneTest...`). `ctest -R "racer"` findet **0 Tests**! Immer Großbuchstaben-Regex oder direkt `./build/Release/racer_sim_tests` nutzen.
4. **`bgl::scene::SceneNode::visible` im Renderer:** [`PipelineRender.cpp`](../../engine/src/gpu/PipelineRender.cpp#L618) prüft `item.node->visible` und `item.node->IsZeroScale()` auf dem **Blatt-Mesh-Node** (`node->mesh`), NICHT rekursiv auf Eltern-Wrappern! Ein `wrapperRoot->visible = false` allein versteckt Kind-Meshes **nicht**.
5. **`PunctualLight` besitzt keine `.position`/`.direction`-Felder:** Position/Richtung erben Lichter ausschließlich über einen `SceneNode` mit `ln->lightIndex = idx`.
6. **`bgl::audio::SoundEngine::PlaySound3D`:** Hat genau 4 Argumente `(id, filePath, posVec3, loopBool)`.

---

## 2. Phase 1 — Verifizierte Bugs & fehlende Feature-Verdrahtungen beheben

Bearbeite die Teilaufgaben **1.0 bis 1.5** exakt in dieser Reihenfolge. Starte am Ende von Phase 1 den schnellen Kompilier- & Unit-Test-Check.

### Aufgabe 1.0 — Verifizierte Engine-/Grafik-Blocker aus `flaws.md` beheben (sofortiger Optik-Sprung!)

Die folgenden Fehler aus [`flaws.md`](../../flaws.md) wurden im aktuellen Engine-Stand verifiziert (`tonemap.wgsl`, `Pipeline.cpp`, `Quadtree.cpp`, `ShadowPass.cpp`, `PostProcessPassRender.cpp`) und treffen `3d_racer` direkt (weil u. a. `AgX`, `transmission`, `GTAO`, `FXAA` & `CSM` aktiv sind):

1. **`S-01` (`tonemap.wgsl:75-90`) — `tonemapAgX` Doppel-Gamma beheben:**
   - **Befund:** `tonemapAgX` gibt sRGB-kodierte Werte zurück ohne `pow(..., vec3<f32>(2.2))`, danach wendet Zeile 362 `linearToSrgb` ein zweites Mal an (`x^(1/5.28)` → ausgewaschener, milchiger Look!).
   - **Fix in [`engine/src/gpu/shaders/tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl#L86-L90):**
     ```wgsl
     let outLin = max(invMat * poly, vec3<f32>(0.0));
     return clamp(pow(outLin, vec3<f32>(2.2)), vec3<f32>(0.0), vec3<f32>(1.0));
     ```
2. **`P-02` (`Pipeline.cpp` + `pbr.wgsl`) — `ClampToEdge`-Sampler für BRDF-LUT & `opaqueColorTexture`:**
   - **Befund:** `defaultSampler_` (`Repeat`, `16× Aniso`) wird für `brdfLutTexture` und `opaqueColorTexture` (`pbr.wgsl:946, 956, 962, 985`) genutzt → Wrap-Artefakte an Randwinkeln sowie an Scheinwerferglas / Ghost-Hologramm.
   - **Fix (Rückwärtskompatibel zu `check_shader_sync.py` & `TrackPass`/`BeachTerrainPass`):**
     - `sceneGlobalsBgl_` (`Pipeline.cpp:151-166`) nutzt aktuell Slots `0..6`. Erweitere `sceneGlobalsBgl_` auf **8 Entries** mit `@binding(7)` (`rhi::BindGroupLayoutEntry::Sampler(7, rhi::ShaderStage::Fragment, rhi::SamplerBindingType::Filtering)`), erstelle `clampLinearSampler_` (`AddressMode::ClampToEdge`, `FilterMode::Linear`, `maxAnisotropy = 1`), binde ihn in `RebuildSceneGlobalsBindGroup()` auf Slot `7` und deklariere in `pbr.wgsl` `@group(0) @binding(7) var clampLinearSampler : sampler;`. `@group(2)` bleibt unberührt (`check_shader_sync.py` bleibt grün!), und `TrackPass`/`BeachTerrainPass` dürfen ein Layout-Superset nutzen. *(Danach `compile_shaders_spirv.mjs` ausführen!)*
3. **`C-02` ([`Quadtree.cpp:357-360`](../../engine/src/scene/Quadtree.cpp#L357-L360) + [`EngineCoreScene.cpp:55`](../../engine/src/engine/EngineCoreScene.cpp#L55) + [`EngineCore.cpp:531`](../../engine/src/engine/EngineCore.cpp#L531)) — `OcclusionBuffer::RasterizeOccluder` auf solide Opaque-Meshes beschränken:**
   - **Befund:** `Quadtree::Insert` (`Quadtree.cpp:458`) prüft bereits `n->instanceTransforms.empty() && !nodeDynamic`, aber Laub-/Foliage-Karten und Glas (`alphaMode != Opaque`, `transmissionFactor > 0`) oder unsichtbare/ZeroScale-Nodes sind nicht ausgeschlossen (`QuadtreeItem` selbst besitzt kein `.alphaMode`-Feld!).
   - **Fix:** (a) In `Quadtree.cpp:357-360` vor `RasterizeOccluder` auf `item.node && item.node->visible && !item.node->IsZeroScale()` prüfen; (b) kleine Hilfsfunktion `MarkNonOpaqueNonOccluders(Scene&)` schreiben und direkt vor `quadtree_->InsertNodes(activeScene_->rootNodes)` sowohl in [`EngineCoreScene.cpp:55`](../../engine/src/engine/EngineCoreScene.cpp#L55) (`ActivateScene`) als auch in [`EngineCore.cpp:531`](../../engine/src/engine/EngineCore.cpp#L531) (`RebuildSpatialIndex`) aufrufen: für Nodes mit `alphaMode != AlphaMode::Opaque || transmissionFactor > 0.0f || doubleSided` wird `node->canOcclude = false` gesetzt.
4. **`PP-01` & `PP-02`-Rest (`ShadowPass.hpp/.cpp`, `PostProcessPassRender.cpp:305`):**
   - In [`engine/src/gpu/ShadowPass.hpp`](../../engine/src/gpu/ShadowPass.hpp) `float lastWindStrength_{0.0f};` ergänzen und in [`ShadowPass.cpp`](../../engine/src/gpu/ShadowPass.cpp#L305) `windAnimating` an `std::abs(windStrength) > 1e-4f || std::abs(windStrength - lastWindStrength_) > 1e-4f` koppeln (`lastWindStrength_` aktualisieren).
   - In [`engine/src/gpu/PostProcessPassRender.cpp`](../../engine/src/gpu/PostProcessPassRender.cpp#L304-L306): `activeDepthView` auch auf `preparedDepthThisFrame_` prüfen (`(depthReadView && preparedDepthThisFrame_ && linearDepthView_)`).

### Aufgabe 1.1 — Airborne-Physik & Sprungkuppen reparieren (`AirborneTest` grün!)

- **Befund:**
  - In [`src/sim/ArcadeCar.cpp`](src/sim/ArcadeCar.cpp#L583-L597) wird `groundSlopeVel` (`m/s`) über `prevGroundSlopeVel_ - groundSlopeVel` verglichen, **ohne durch `safeDt` zu teilen**:
    ```cpp
    const float groundSlopeVel{(state_.trackGroundY - prevTrackY_) / safeDt};
    prevTrackY_ = state_.trackGroundY;
    ...
    const float dropDelta{prevGroundSlopeVel_ - groundSlopeVel};
    if (state_.speedKmh > 135.0f && dropDelta > 3.2f && groundSlopeVel < -1.5f) {
    ```
    Bei `safeDt = 1/120 s` entspricht `dropDelta > 3.2f` einer unrealistischen Vertikalbeschleunigung von **`> 384 m/s²`** — dadurch löst `Airborne` weder im Test [`tests/test_airborne.cpp`](tests/test_airborne.cpp) noch auf Strecken je aus.
  - Zusätzlich haben die Kontrollpunkte in [`data/tracks/alpine_ridge.json`](data/tracks/alpine_ridge.json) Abstände von ~135–150 m ohne echte enge Sprungkuppen (Abwärtskrümmung bei 234 km/h nur ~2,1 m/s²), und [`tests/test_airborne.cpp`](tests/test_airborne.cpp#L11-L18) nutzt `100 m` Abstand (`z = -140, -240, -340` mit `y = 9.5`), was je nach Tempo am Scheitelpunkt eine vertikale Krümmungsbeschleunigung von ~10–14 m/s² ergibt.
- **Konkrete Änderungen:**
  1. **In [`src/sim/ArcadeCar.cpp`](src/sim/ArcadeCar.cpp#L587-L599):**
     - `dropDelta` auf echte Vertikalbeschleunigung (`m/s²`) umstellen:
       ```cpp
       const float dropAccel{(prevGroundSlopeVel_ - groundSlopeVel) / safeDt};
       ```
     - Trigger-Schwelle auf arcade-tauglichen Wert setzen, z. B.:
       ```cpp
       if (state_.speedKmh > 135.0f && dropAccel > 8.5f && groundSlopeVel < -0.5f) {
           state_.isAirborne = true;
           state_.verticalVel = std::max(prevGroundSlopeVel_, 2.0f);
           state_.airTimeSec = 0.0f;
           ...
       ```
     - **Achtung gegen `Reset`/Start-Spikes:** Stelle sicher, dass `prevTrackY_` und `prevGroundSlopeVel_` in `ArcadeCar::Reset(...)` sauber auf die Start-Steigung initialisiert sind und beim ersten Tick nach Reset/Teleport kein falscher Sprung entsteht (z. B. `groundSlopeVel` sinnvoll klemmen oder `prevTrackY_` initialisieren).
  2. **In [`data/tracks/alpine_ridge.json`](data/tracks/alpine_ridge.json):**
     - Füge 2 echte Alpine-Sprungkuppen durch engere Kontrollpunktabstände (`~35–42 m` Abstand am Anstieg/Kamm/Abfall, `+3.5 m → Kamm → -6.0 m` relativ zur Basislinie) ein, damit bei `> 170 km/h` realistisch `Airborne` (~0,35–0,65 s `AIR TIME`) ausgelöst wird — z. B. auf einer geraden Teilstrecke vor/nach einer Kurve, ohne dass benachbarte Kontrollpunkte die Straße seitlich einknicken.
- **Pflicht-Check 1.1:**
  ```bash
  cmake --build build/Release --target racer_sim_tests -j8 && ./build/Release/racer_sim_tests
  ```
  Ergebnis muss **`12 PASSED, 0 FAILED`** sein!

### Aufgabe 1.2 — `F6` Tageszeit-Reset & `F8` Ray-Tracing-Hotkey in `RacerApp`

- **Befund:**
  - In [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L93-L99) ruft `ApplyTrackLightingPreset` nur bei `isNight` `SetTimeOfDay(23.0f)` auf. Beim Weiter-Schalten per **`F6`** auf `Day` oder `GoldenSunset` bleibt `solarElevation_` im `PipelineManager` negativ!
  - In [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L573-L582) ist `F8` (Hybrid Ray Tracing Live-Toggle, in der Architektur vorgesehen) nicht belegt.
- **Konkrete Änderungen in [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp):**
  1. In `ApplyTrackLightingPreset` (Zeile ~94–99): Im `else`-Zweig ebenfalls `SetTimeOfDay(...)` aufrufen:
     ```cpp
     if (isNight) {
         SetTimeOfDay(23.0f);
     } else {
         SetTimeOfDay(isSunset ? 17.6f : 12.0f);
     }
     SetSunAzimuthElevation(glm::radians(sunAzDeg), glm::radians(sunElDeg));
     ```
  2. In `PumpEventsAndInput` (bei `SDLK_F6` / `SDLK_F7`, Zeile ~578): `SDLK_F8` hinzufügen:
     ```cpp
     } else if (ev.key.keysym.sym == SDLK_F8 && loadStage_ == LoadStage::Done) {
         pipelineManager_.SetRayTracingEnabled(!pipelineManager_.IsRayTracingEnabled());
     ```

### Aufgabe 1.3 — KI-Rivalen-Lackierung (`tint`) & Ghost-Sichtbarkeit (`SyncGhostPose`)

- **Befund:**
  - In [`src/render/RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L320-L325) ignoriert `SpawnRivalCar` den Parameter `tint` mit `(void)tint;`. Alle 5 KI-Rivalen fahren mit identischem Standard-Lack ihrer Klasse.
  - In [`src/render/RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L415-L422) setzt `SyncGhostPose` beim Verstecken (`!visible`) nur `rig.wrapperRoot->visible = visible; return;`. Weil [`PipelineRender.cpp`](../../engine/src/gpu/PipelineRender.cpp#L618) auf Blatt-Mesh-Knoten prüft, bleibt der Ghost bei `(0,0,0)` oder der letzten Position sichtbar (auch beim initialen Verstecken in `RacerApp::SpawnAllVehicles` Zeile 281!).
- **Konkrete Änderungen in [`src/render/RacerPrefabManager.hpp`](src/render/RacerPrefabManager.hpp) & [`src/render/RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp):**
  1. **Ghost-Sichtbarkeit:** Hilfsfunktion `SetSubtreeVisible(SceneNode& node, bool vis)` schreiben, die rekursiv `node.visible = vis` auf alle Kinder setzt. In `SyncGhostPose` (und beim initialen Spawn des Ghosts mit `visible = false`):
     - `SetSubtreeVisible(*rig.wrapperRoot, visible);`
     - Auch `rig.wrapperRoot->scale = visible ? glm::vec3{1.0f} : glm::vec3{0.0f};` setzen und `UpdateLocalTransform()` + `UpdateTransforms(glm::mat4{1.0f})` aufrufen (nur `++targetScene.transformVersion_` nötig), **damit** unsichtbare Ghosts zuverlässig aus dem Render-Queue verschwinden.
  2. **Rivalen-Lackierung (`tint`):**
     - `SpawnCarInternal` um `const std::optional<glm::vec3>& paintTint` erweitern.
     - Falls `paintTint.has_value()`: die beim `RegisterInScene` registrierten Lack-/Akzent-Materialien (Name enthält `"Paint"`, `"Body"` oder `"Caliper"` — nicht Glass/Tire/Carbon/LED) für diesen Rivalen in `targetScene.materials` klonen, `baseColorFactor` mit `glm::vec4{*paintTint, 1.0f}` multiplizieren bzw. einfärben und den geklonten `Mesh`es des Rivalen zuweisen (analog zum `ghostMatIdx`-Klonmuster in `CloneSubtree`, aber gezielt nach Material-Index-Map statt Single-Override).

### Aufgabe 1.4 — Startampel-Countdown (`StartLamp_0..3`), Wasserfall-Gischt & Scheinwerfer-Halos

- **Befund:**
  - [`src/render/RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L611) speichert `sceneryAnims_.startLamps[0..3]`, aber weder `AnimateScenery` noch `Step` animiert die Ampellampen im `RacePhase::Countdown`.
  - In `alpine_ridge.json` existiert `waterfall_ribbon.glb`, aber `SceneryAnimHandles` speichert die Position nicht und [`src/render/RacerVfx.cpp`](src/render/RacerVfx.cpp) emittiert keine Wasserfall-Gischt.
  - In [`src/render/RacerVfx.cpp`](src/render/RacerVfx.cpp#L259-L270) wird nur `tailHalo` an `SpriteRenderer` übergeben; die geplanten weichen **Scheinwerfer-Halos** für `rig.headlightL` / `rig.headlightR` fehlen.
- **Konkrete Änderungen:**
  1. **`StartLamp_0..3` Countdown (`RacerApp.cpp` + `RacerPrefabManager.cpp`):**
     - In `RacerPrefabManager.cpp:610-613`: Klone beim `start_arch.glb`-Spawn für die 4 `startLamps[0..3]` jeweils ein eigenes Material (`Lamp_Off`, `Lamp_Red`, `Lamp_Green`) bzw. schalte Kindknoten / `visible` (oder separate Green/Red-Meshes / Skalierung / PointLight-Farbe an `StartArchGlow`) passend zu `session.phase` & `session.countdownTimer`:
       - Countdown `> 1.8 s`: 1 Lampe an; `> 0.9 s`: 2 Lampen; `<= 0.9 s`: 3 Lampen; bei `RacePhase::Racing` (`totalRaceTimeSec < 2.0 s`): alle 4 auf Grün bzw. alle sichtbaren Countdown-Lamps aus und `StartArchGlow`-PointLights kurz grün aufleuchten lassen!
  2. **Wasserfall-Gischt (`RacerPrefabManager.hpp/.cpp` + `RacerVfx.hpp/.cpp` + `RacerApp.cpp`):**
     - In [`src/render/RacerPrefabManager.hpp`](src/render/RacerPrefabManager.hpp#L74): `std::vector<glm::vec3> waterfallPositions{};` in `SceneryAnimHandles` ergänzen und beim Spawn von `"waterfall_ribbon.glb"` in `PopulateTrackScenery` mit `pos` befüllen.
     - In [`src/render/RacerVfx.hpp`](src/render/RacerVfx.hpp) / [`.cpp`](src/render/RacerVfx.cpp#L220-L258): Übergib `std::span<const glm::vec3> waterfallPositions` (optional leer). Wenn `glm::distance(car.worldPos, wfPos) < 260.0f`, emittiere weiche weiße Gischt-Wolken (`smokeGpu`) + helle Spritz-Streaks (`additiveGpu`) am Fuß (`wfPos + {0, 0.5, 0}`).
  3. **Scheinwerfer-Halos (`RacerVfx.cpp`):**
     - In [`src/render/RacerVfx.cpp`](src/render/RacerVfx.cpp#L259-L271) direkt nach `tailHalo` auch für `rig.headlightL` und `rig.headlightR` einen weichen `SpriteRenderer`-Billboard (`size = {1.15f, 0.55f}`, kühles Weißblau `{1.4f, 1.6f, 2.0f, isNight ? 0.45f : 0.22f}`, `Alpha` blend, `depthTest = true`) submitten.

### Aufgabe 1.5 — Ozean-Audio auf Canyon-Track deaktivieren & HUD-Finish/Modus-Anzeige korrigieren

- **Befund:**
  - [`src/render/RacerAudio.cpp`](src/render/RacerAudio.cpp#L36,233-235) spielt `"ocean"` (`ocean_surf_loop.wav`) immer ab — auch auf `"red_rock_arch"` (`hasOcean: false`), wo kein Meer existiert.
  - [`src/render/RacerHud.cpp`](src/render/RacerHud.cpp#L518) schreibt hart `"CORAL COAST LOOP"` in den Finish-Text statt den aktiven Streckennamen (`Alpine Ridge Pass`, `Red Rock Canyon`). Außerdem fehlt dem Spieler bei `F6`/`F7`/`F8`/`V`/`H` eine kurze Modus-Bestätigung oder Statuszeile.
- **Konkrete Änderungen:**
  1. **`RacerAudio.hpp/.cpp` & `RacerApp.cpp`:** `RacerAudio::Update(...)` um `bool hasOcean` ergänzen und in Zeile ~235 setzen:
     ```cpp
     const float oceanVol{hasOcean ? (0.14f * coastalFactor * masterVol_ * sfxVol_) : 0.0f};
     engine_->SetVolume("ocean", oceanVol);
     ```
     Aufruf in `RacerApp.cpp:842` um `world_.GetTrackDef().theme.hasOcean` ergänzen.
  2. **`RacerHud.hpp/.cpp` & `RacerApp.cpp`:**
     - `void SetTrackName(std::string_view name)` und `void ShowModeToast(std::string_view text)` an `RacerHud` ergänzen (kann das bestehende `actionPopupLbl_` / `actionPopupPanel_` mit `1.2 s` Timer mitbenutzen!).
     - Beim `Initialize` sowie `ReloadTrackAssets` `hud_.SetTrackName(world_.GetTrackDef().name)` aufrufen und in [`src/render/RacerHud.cpp`](src/render/RacerHud.cpp#L518) `trackName_` statt `"CORAL COAST LOOP"` ausgeben.
     - Bei `F6`, `F7`, `F8`, `V`, `H` und `onToggleGhost` ein kurzes Toast über `hud_.ShowModeToast(...)` anzeigen (z. B. `"TIME: GOLDEN SUNSET"`, `"WEATHER: RAIN STORM"`, `"RAY TRACING: ON"`, `"CAM: HOOD"`, `"GHOST: OFF"`).

- **Pflicht-Check Phase 1 (wegen Shader-Edits in `1.0` unbedingt zuerst SPIR-V bauen!):**
  ```bash
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check && \
  cmake --build build/Release --target 3d_racer racer_sim_tests -j8 && ./build/Release/racer_sim_tests
  ```
  Alle 12 `racer_sim_tests` müssen **bestehen** und `3d_racer` fehlerfrei linken.

---

## 3. Phase 2 — High-Poly Asset- & Validator-Nachschärfung (Tri-Budget-Parität)

Die Blender-Skripte laufen bereits fehlerfrei, erzeugen bei einigen Natur-/Hero-Meshes aber deutlich geringere Polygonzahlen als das High-Poly-Comic-PBR-Ziel vorsieht (gemessen per `validate_racer_glb.mjs`). Hebe folgende Geometrien gezielt an, **ohne bestehende Node-Namen, Material-Präfixe (`leaf`/`foliage`/`pine`/`bush`/`flower`) oder Socket-Offsets zu verändern**:

1. **[`tools/assets/gen_beach_props.py`](tools/assets/gen_beach_props.py):**
   - `cliff_a/b/c.glb`, `rock_islet.glb` (aktuell `320` Tris mit `icosphere(subdivisions=3)`): `subdivisions=4` (`1.280` Basis-Tris -> mit Straten-/Terrassen-Verfeinerung & `bevel` ca. `2.5k–6k` Tris) setzen -> Ziel **2.5k–6.5k Tris**.
   - `palm_a/b/c.glb` (aktuell `1.9k–2.05k` Tris): Stamm-Segmente auf `24` + 2 extra Rindenwulst-Ringe + `frond_count` (`16/18/20`) mit `n_seg=12` & schmalen Doppelfiedern -> Ziel **3.5k–5.0k Tris**.
   - `lighthouse.glb` (aktuell `1.34k` Tris): Turm-Segmente auf `36` + feinere Galerie-Streben/Fensterrahmen/Laternen-Kuppel -> Ziel **3.2k–4.5k Tris**.
2. **[`tools/assets/gen_alpine_props.py`](tools/assets/gen_alpine_props.py):**
   - `pine_a/b/c.glb` (aktuell `474–634` Tris): Jede Ast-Etage um 8–12 sternförmige, geschichtete Zweigfächer (`Pine_Leaf_Foliage`, je mindestens `5 cm` breite Nadelbüschel gegen 1px-Moiré!) ergänzen -> Ziel **3.0k–4.8k Tris** pro Tanne (damit Wälder voluminös statt wie Kegel-Pyramiden wirken).
   - `alpine_cliff_a/b.glb`, `snow_peak_distant.glb`, `alpine_boulder.glb` (aktuell `320` Tris): `subdivisions=4` (`~1.28k–5k` Tris) + Grat-Bevel -> Ziel **2.5k–6.0k Tris**.
3. **[`tools/assets/gen_canyon_props.py`](tools/assets/gen_canyon_props.py):**
   - `rock_arch.glb` (aktuell `1.008` Tris): Bogen-Längssegmente auf `28`, Umfangs-Segmente auf `20` + organisches Sandstein-Schicht-Displacement + Bevel/Subsurf(1) -> Ziel **5.5k–8.0k Tris** (lichte Öffnung `>= 22 m × 14 m` unbedingt erhalten!).
   - `mesa_butte_a/b.glb`, `canyon_cliff_a/b.glb`, `canyon_boulder.glb` (aktuell `320` Tris): `subdivisions=4` + geschichtete Terrassen-Kanten -> Ziel **2.5k–6.0k Tris**.
4. **[`tools/assets/gen_car.py`](tools/assets/gen_car.py) (optional, falls Ziel-Budget `~35k–44k` erreicht werden soll):**
   - Aktuell: `coupe.glb` = `23.028`, `apex_s.glb` = `23.320`, `phantom_r.glb` = `24.192` Tris (bereits mit sauberer `Chassis_Sprung` / `Wheel_Hub_*` / `Caliper_*`-Hierarchie). Falls für Close-up noch glatter gewünscht: Reifen-Lathe von `48×14` auf `56×18` erhöhen + Felgen-Speichen mit kleinem Edge-Bevel versehen (~`34k–40k` Tris). **Keine** Pflicht-Node-Namen oder Rad-Y-Pivots (`~0.34 m`) verändern!
5. **[`tools/validate_racer_glb.mjs`](tools/validate_racer_glb.mjs#L129-L140):**
   - Erweitere die Laub-Prüfung, damit auch `grass`, `fern`, `hibiscus`, `wildflower`, `agave`, `desert_shrub` geprüft werden (`(m.name ?? "").toLowerCase()` enthält `leaf`/`foliage`/`pine`/`bush`/`grass`/`fern`/`flower` und **nicht** `bark`/`trunk`).

- **Pflicht-Check Phase 2:**
  ```bash
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_car.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_beach_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_alpine_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_canyon_props.py && \
  node games/3d-racer/tools/validate_racer_glb.mjs \
    games/3d-racer/assets/models/car/*.glb \
    games/3d-racer/assets/models/beach/*.glb \
    games/3d-racer/assets/models/alpine/*.glb \
    games/3d-racer/assets/models/canyon/*.glb
  ```
  Erwarte: **0 `"errors"` und 0 `"warnings"`** bei allen `.glb`-Dateien!

---

## 4. Phase 3 — Gesamte Build-, CTest- & Visuelle Headless-Abnahme

Führe nach Abschluss von Phase 1 & 2 **alle** Checks am Stück aus und **inspiziere die 5 Screenshots visuell**:

```bash
# 1. Shader & Architektur-Checks
NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check && \
NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs && \
python3 engine/scripts/check_layering.py && \
python3 engine/scripts/check_shader_sync.py && \
# 2. Komplett-Build inkl. Engine-Unit-Tests & Racer-Tests
cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j8 && \
./build/Release/racer_sim_tests && \
ctest --test-dir build/Release --output-on-failure -R "RacerSmoke|TrackSpline|ArcadeCar|RaceSession|AiRivals|GhostRecorder|Airborne|LayeringCheck|ShaderSyncCheck|AllUnitTests" && \
# 3. Visuelle Headless-Screenshots (Start-Grid + Biomes + Regen/Night + WebGPU)
./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 25 --screenshot /tmp/racer_beach.png && \
./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/coupe.json --weather rain --time night --headless --frames 25 --screenshot /tmp/racer_night_rain.png && \
./build/Release/3d_racer --track data/tracks/alpine_ridge.json --car data/cars/apex_s.json --headless --frames 25 --screenshot /tmp/racer_alpine.png && \
./build/Release/3d_racer --track data/tracks/red_rock_arch.json --car data/cars/phantom_r.json --headless --frames 25 --screenshot /tmp/racer_canyon.png && \
./build/Release/3d_racer --backend webgpu --track data/tracks/coral_coast.json --headless --frames 15 --screenshot /tmp/racer_webgpu.png
```

**Pflicht-Sichtprüfung durch Gemini Helium (`read_file` auf alle 5 PNGs in `/tmp/`):**
Prüfe jedes Bild konkret auf:
1. `/tmp/racer_beach.png`: Startbogen ohne Banden-Clipping, sichtbare Schatten-Kaskaden, klares Türkis-Meer mit Schaum ohne Moiré, unterschiedliche Lackfarben der 5 Rivalen vor dem Spieler-Auto, sauber sitzende Räder (kein Einsinken).
2. `/tmp/racer_night_rain.png`: Nacht-Himmel (`solarElevation_ < 0`), helle Scheinwerfer-Spots + weiche Halos, reflektierende Regenpfützen auf Asphalt (`SSR`), reflektierende Banden-Katzenaugen, Regentropfen/Gischt.
3. `/tmp/racer_alpine.png`: Voluminöse `pine_a/b/c`-Nadelbäume (keine kahlen Kegel), Almwiesen/Blumen, Felsen mit Schneeanteil, Apex S in Sonnengelb.
4. `/tmp/racer_canyon.png`: Rote Terrassen-Mesas, Kakteen/Agaven, Phantom R in Karminrot, klare Canyon-Sicht ohne tiefen Meeresspiegel-Artefakt.
5. `/tmp/racer_webgpu.png`: Saubere Ausgabe über `--backend webgpu` ohne Pipeline-/BindGroup-Fehler im Log.

*(Optionaler Action-Verify nach Bedarf: `--frames 210` auf `alpine_ridge.json`, um nach Ablauf des 2,7s-Countdowns aktive Fahrt, Reifenqualm/Skidmarks und UI im Bewegtzustand zu prüfen.)*

---

# Teil B — Ausbaustufe v0.4: „Next-Gen Hyper-Detail“ Prototyp

> **Ziel von Teil B:** Aufbauend auf dem grün getesteten Stand aus Teil A entsteht der neue Showcase-Prototyp mit **unfassbar detaillierter Grafik** (texturierte PBR-Fahrzeuge mit voller Mechanik-/Cockpit-Artikulation, reiche Hintergründe & Tier-/Welt-Animationen, volumetrisch anmutende Beleuchtung, Radial Motion Blur & seidige Kamera-Smoothness) sowie spürbaren **Gameplay- & UI-Upgrades**.
> **Architektur-Vorteil (bereits in Engine vorhanden — unbedingt nutzen!):** [`pbr.wgsl`](../../engine/src/gpu/shaders/pbr.wgsl#L484-L696) & [`Scene.hpp`](../../engine/src/scene/Scene.hpp#L94-L154) unterstützen bereits nativ `normalTexture`, `metallicRoughnessTexture`, `occlusionTexture` (**inkl. Parallax-/Height-Relief in `pbr.wgsl:484,693`!**), `emissiveTexture`, `clearcoat`, `sheen` und `transmission` (`ior`), plus `GTAO`, `Bloom`, `SSR`, `GodRays`, `LensFlare`, `AgX` und Hybrid-Ray-Tracing (`--rt`).

---

## Block H1 — Prozedurale High-Res PBR-Textur-Pipeline (`tex_gen.py` + `normalize_glb.py`)

Bisher nutzen alle `.glb`-Modelle glatte Einheitsmaterialien ohne Textur-Maps. Durch generierte, in `.glb` gepackte Texturen steigt der Oberflächen-Detailgrad sofort dramatisch.

1. **Neues Modul [`tools/assets/tex_gen.py`](tools/assets/tex_gen.py) erstellen (Reines Python `numpy` + `zlib`/`struct` — KEIN `import bpy`!):**
   - Cache-Verzeichnis `tools/assets/.tex_cache/` anlegen und alle Texturen als echte `.png`-Dateien dorthin schreiben (da `tex_gen.py` rein mit Python/`numpy`/`zlib` arbeitet, läuft `Gate H1` direkt in normalem `python3` ohne `bpy`!). Erst `normalize_glb.py` / die `gen_*.py`-Skripte (in Blender) laden die PNGs mit `bpy.data.images.load(..., check_existing=True)` + `img.pack()` direkt ins `.glb`.
   - Folgende Kachel-/Detail-Texturen (`512×512` bzw. `1024×1024`, Non-Color für Normal/MR/Occ, sRGB für Base/Emissive) prozedural synthetisieren:
     1. **`carbon_*` (`base`, `normal`, `mr`):** 2×2-Köper-Carbon-Bindung (alternierende Webfaser-Normalen in X/Y -> sichtbares Glanzlicht-Schillern auf Splittern, Diffusor, Spiegeln & Flügeln; `roughness` `0.18..0.34` unter Clearcoat `1.0`).
     2. **`rotor_*` (`base`, `normal`, `mr`, `occ`):** Kreisförmig geschliffener Stahl + 36 radiale Loch-/Schlitzmuster + Hitzefarbverlauf (Stahlblau/Gold am Außenrand); `metallic = 0.94`, `roughness = 0.22..0.38`.
     3. **`tire_*` (`base`, `normal`, `mr`, `occ`):** Feine Gummi-Mikroporen + Sportreifen-Profilmuster + dezente Seitenwand-Rippung („APEX MOTORSPORT“ / Ringrillen) für `Wheel_*`-Reifen.
     4. **`alcantara_*` (`base`, `normal`, `mr`):** Mikrofaser-Körnung für Schalensitze, Lenkradkranz & Armaturenbrett (kombiniert mit `Sheen Weight = 0.85`).
     5. **`led_matrix_*` (`base`, `emissive`, `normal`):** Sechseck-Reflektorwaben + präzise LED-Segmente hinter transmittierendem Scheinwerfer-Glas (`Transmission = 0.88`, `IOR = 1.52`).
     6. **`cliff_strata_*` (`base`, `normal`, `mr`, `occ`):** Geschichtete Gesteinsbänke + Risse (über `occlusionTexture` nutzt `pbr.wgsl` automatisch Relief-Bump/Parallax!).
     7. **`bark_palm_*` / `bark_pine_*` / `wood_plank_*` (`base`, `normal`, `mr`, `occ`):** Echte Faser- & Maserungstexturen für Stämme, Stege, Holzhütten und Zäune.
2. **[`tools/assets/normalize_glb.py`](tools/assets/normalize_glb.py) erweitern:**
   - In `reset_scene()` zusätzlich `bpy.data.images` leeren (damit keine alten Textur-Blobs zwischen Exporten mitgeschleppt werden).
   - In `prepare_and_export_glb()` `export_image_format="AUTO"` ergänzen (neben bereits vorhandenem `export_tangents=True`).
   - Funktion `make_textured_pbr_mat(...)` ergänzen, die Blender-Nodes verdrahtet:
     - `ImageTexture(BaseColor)` → `Principled BSDF.Base Color`
     - `ImageTexture(Normal, colorspace='Non-Color')` → `ShaderNodeNormalMap(Strength)` → `Principled BSDF.Normal`
     - `ImageTexture(Roughness/Metallic)` → `Separate Color` (Green=`Roughness`, Blue=`Metallic`) → `Principled BSDF`
     - `ImageTexture(Emissive)` → `Emission Color`
     - Für `occlusionTexture` im glTF-2.0-Export eine Node-Group namens `glTF Settings` mit Socket `Occlusion` anlegen (und per [`validate_racer_glb.mjs`](tools/validate_racer_glb.mjs) verifizieren, dass `images`/`normalTexture`/`occlusionTexture` tatsächlich im exported JSON stehen!).
   - **Check H1:** Unit-/Smoke-Import von `tex_gen.py` + Prüfung eines Test-`.glb` mit [`validate_racer_glb.mjs`](tools/validate_racer_glb.mjs), dass `NORMAL`-/`TEXCOORD_0`-Attribute und eingebettete Bilder sauber exportiert sind (`0 errors`).

---

## Block H2 — Hyper-Detail Fahrzeuge (`65k–95k` Tris) & Voll-Mechanik-Animation

Alle 3 Fahrzeugklassen ([`tools/assets/gen_car.py`](tools/assets/gen_car.py)) bekommen Showcar-Detailtiefe (**Hinweis:** Engine generiert automatisch `LOD0..LOD3`, daher sind `65k–95k` Tris für das Hero-Fahrzeug im Close-Up performance-stabil!).

1. **Karosserie-, Aero- & Spaltmaß-Upgrade in [`tools/assets/gen_car.py`](tools/assets/gen_car.py):**
   - Hauptschale auf **`40` Längssektionen × `28` Profilpunkte + `SUBSURF` Level 2** erhöhen (mit scharfem `crease_edge = 0.85..0.95` auf Schulterfalten, Hauben-Kanten, Radlauf-Lippen & Diffusor).
   - **Echte versenkte Karosserie-Spaltmaße (`Panel_Gaps_Dark`, 4 mm Versatz):** Haube, Türen, Seitenschweller, Front-/Heckschürze optisch sauber getrennt; dazu **Metall-Türgriffe**, **Hauben-Verschlüsse**, **Dachantenne/Finne**, **Titan-Frontsplitter-Zugstangen**, **6-Finnen-Carbon-Diffusor**, **Kühlergrill-Wabengitter mit sichtbarem Ladeluftkühler**, **Auspuff-Endrohre mit innerem perforiertem Sieb**.
   - **Transparente Mehrteil-Leuchten:** Tiefe Reflektorgehäuse mit `led_matrix_*` + abgedeckter `Glass_Lens` (`Transmission = 0.90`, `IOR = 1.52`, `Roughness = 0.04`).
   - **Erweitertes Cockpit + Fahrerfigur:** Detailliertes Lenkrad-Submesh (`Driver_Wheel_Rig`, zentriert auf Lenksäule!), Fahrer-Rennanzug + **beweglicher Fahrerhelm mit getöntem Visier (`Driver_Helmet`)**, beleuchtetes digitales Kombi-Instrument (`Dashboard_Emissive`), Schaltwippen, Mittelkonsole & Überrollkäfig (bei `apex_s` & `phantom_r`).
2. **Voll-artikulierte Sub-Nodes unter `Car_Root` (alle bisherigen Pflicht-Nodes bleiben 100 % erhalten!):**
   - Unter `Chassis_Sprung`:
     - **`Aero_Wing_Flap`**: beweglicher Heckflügel-Flap (Pivot exakt an Flügelstützen-Hinterkante!).
     - **`Wiper_L`, `Wiper_R`**: Frontscheibenwischer (Pivot an Unterkante Windschutzscheibe).
     - **`Driver_Wheel_Rig`**, **`Driver_Helmet`**: Lenkrad + Helm für Lenk-/Kurven-Animation.
     - **`Cooling_Fan`**: 9-Blatt-Kühlerlüfter im Fronteinlass.
     - **`Socket_Flame_L`, `Socket_Flame_R`**: exakte Position an Endrohr-Mündungen für Backfire-Effekte.
     - **`Suspension_Arm_FL`, `FR`, `RL`, `RR`**: je ein doppelter Querlenker + rote/gelbe Schraubenfeder zwischen Rahmen-Inboard-Pivot (`x = ±0.42`) und Nabe.
   - Unter `Wheel_Hub_FL/FR/RL/RR`:
     - **`Caliper_FL/FR/RL/RR`**: detaillierter 6-Kolben-Bremssattel + Entlüftungsnippel (starr auf Nabe!).
     - **`Brake_Glow_FL/FR/RL/RR`**: dünne glühende Scheiben-Auflage (`visible = false` wenn kalt, orange-rot ab starker Bremsung!).
     - **`Wheel_FL/FR/RL/RR`**: `64 × 20` Lathe-Reifen (`tire_*` Texturen) + texturierte Bremsscheibe (`rotor_*`) + CNC-Alufelge + Zentralverschluss/5 Muttern + Reifenventil.
3. **Simulation & Animation dieser Mechanik (`ArcadeCar.hpp/.cpp`, `RacerPrefabManager.hpp/.cpp`, `RacerApp.cpp`):**
   - Neue `ArcadeCarState`-Felder: `float activeAeroPitchRad`, `float brakeHeat01` (`[0..1]`, steigt bei `isBraking && speedKmh > 120`, kühlt exponentiell per Luftstrom `speedKmh`), `float backfireTimer` (`0.09 s` Trigger bei `GearShift`, `BoostIgnite`, `ExitBoost`).
   - In `RacerPrefabManager::SyncCarPose(...)`:
     - `Aero_Wing_Flap`: `-4°` High-Speed Low-Drag (`> 210 km/h`) vs. `+26°` Airbrake beim Bremsen (`smooth` interpoliert).
     - `Wiper_L/R`: im Regen (`isRain`) sanft hin- und herschwingen (`0..72°` mit Sinus-Abbremsung an den Endpunkten); im Trockenen sauber in Parkstellung `0°`.
     - `Driver_Wheel_Rig`: dreht `wheelSteerRad[0] * 1.9f` um die Lenksäulen-Achse; `Driver_Helmet` neigt sich mit Kurven-Fliehkraft (`-steer * 0.14f`) und nickt beim Bremsen/Boost.
     - `Cooling_Fan`: rotiert kontinuierlich mit `speedKmh` + Leerlauf-RPM.
     - `Suspension_Arm_*`: neigt sich passend zu `wheelOffsetY[i]` (`atan2(wheelOffsetY[i], 0.42f)`).
     - `Brake_Glow_*`: sichtbar/intensiv bei `brakeHeat01 > 0.25f`.
     - **Auspuff-Backfire (`RacerVfx.cpp`):** beim `GearShift`/`BoostIgnite`/`ExitBoost` aus `Socket_Flame_L/R` kurze grelle Flammen-Streaks + Punkt-Blitz (`taillightLightIdx` kurz orange flackern).
- **Check H2:** `gen_car.py` + `validate_racer_glb.mjs` (0 Errors; Car-Tris im Bereich `50k–95k` erlaubt/Budget in Validator auf `110000` anheben), Build & Test von `racer_sim_tests` und `3d_racer`.

---

## Block H3 — Unfassbar detaillierte Umwelt, Hintergrund-Vistas & Welt-Animationen

1. **Multi-Layer-Umwelt & Tier-/Welt-Animationen ([`gen_beach_props.py`](tools/assets/gen_beach_props.py), [`gen_alpine_props.py`](tools/assets/gen_alpine_props.py), [`gen_canyon_props.py`](tools/assets/gen_canyon_props.py)):**
   - **Animierte Vögel mit echten Flügelschlägen (`seagull.glb`, `hawk.glb`):**
     - Rumpf + Kopf als Root, **separate Kind-Nodes `Wing_L` und `Wing_R`** (mit geschwungenen Federn!).
     - In [`RacerApp::AnimateScenery`](src/app/RacerApp.cpp): `wingL` / `wingR` mit `±34° * sin(t * 7.5f + b.phase)` gegensinnig schlagen lassen + leichte Bank-Neigung in der Flugkurve!
   - **Renn-Event-Lebendigkeit (`grandstand.glb`, `drone_cam.glb`, `hot_air_balloon.glb`, `distant_mountain_ring.glb`):**
     - `grandstand.glb`: überdachte Start-/Ziel-Tribüne rechts/links hinter Startbogen mit animierten Flaggen (`Grandstand_Flags_Foliage`), Sponsor-LED-Banden und **Zufalls-Kamera-Blitzlichtern** beim Überqueren der Ziellinie!
     - `drone_cam.glb`: kleine Übertragungs-Quadcopter-Drohne mit **4 rotierenden Rotoren (`Rotor_0..3`)** & Cyan-Status-LED, die im Rennen über dem Spieler-/Spitzenfeld entlang `track` vorausfliegt.
     - `hot_air_balloon.glb` (Canyon/Alpine Horizont) + **`distant_mountain_ring.glb` / `distant_freighter.glb` (Beach Horizont)**: monumentale Hintergrund-Silhouetten (`600–1400 m` weit draußen), damit kein Horizont leer abfällt!
     - **Animierte Windräder / Alpine-Gondel (`alpine_gondola_tower.glb` + `cable_car.glb`)**: im Alpine-Tal schwebende Seilbahnkabine zwischen zwei Gipfelmasten!
   - **Texturierte Natur- & Architektur-Assets:**
     - `palm_a/b/c`, `pine_a/b/c`, `cliff_*`, `rock_arch`, `mesa_butte_*`, `lighthouse`, `chalet_a`, `coastal_house_a/b`, `wooden_pier` nutzen ab sofort die Normal-/Occlusion-/BaseColor-Texturen aus `tex_gen.py` -> **sofortiges Parallax-/Mikrorelief** in `pbr.wgsl`!
   - **Track-, Terrain- & Ozean-Shader auf Next-Gen-Qualität ([`track.wgsl`](src/render/shaders/track.wgsl), [`beach_terrain.wgsl`](src/render/shaders/beach_terrain.wgsl), [`ocean.wgsl`](src/render/shaders/ocean.wgsl)):**
     - **Asphalt-Realismus (`track.wgsl`):**
       - **Ideallinien-Abrieb (*Rubbered Racing Line*):** entlang `uv.x ∈ [-0.38, +0.38]` (verstärkt in Kurven via `attrs.y` Curvature) abgedunkelter, leicht spiegelnder Gummiabrieb + weiße Randlinien mit leichtem Farb-Abrieb.
       - **Asphalt-Mikronormale + Regen-Trockenspur:** prozedurale Normalen-Störung (`±0.035`) auf Steinzuschlag; bei Regen entlang der zwei Reifenspuren (`uv.x ≈ ±0.16`) reduzierter Pfützenwasserfilm (`puddle *= 0.45`)!
       - **Randstein-Drainage-Fugen & reflektierende Straßen-Katzenaugen:** alle `12 m` metallisch spiegelnd am Tag, nachts Cyan/Amber-Emissive.
     - **Terrain-Relief & Uferzone (`beach_terrain.wgsl`):**
       - **Prozedurale Klippen-/Gesteins-Mikronormalen** via analytischem Noise-Gradient auf den Felsen -> extrem plastische, zerklüftete Steilküsten & Canyon-Wände.
       - **Animierte Gezeitenzone (`Swash Zone` bei `biome == 0`):** zwischen `shoreSignedY ∈ [-0.3, +1.4]` pulsiert eine feuchte, glänzende Nasssand-Zunge (`roughness = 0.04`) im Wellentakt `sin(t * 1.15 - worldPos.z * 0.06)`!
       - **Schotter-/Bankett-Übergang:** weicher Kiesstreifen direkt neben den Track-Banden bevor Gras/Sand beginnt.
     - **Ozean-Subsurface-Scattering (`ocean.wgsl`):**
       - **5 Gerstner-Wellen** (nieder- bis mittelfrequent, sauber distanz-gefiltert mit `applySpecularAA`).
       - **Wellenkamm-Translucency (SSS):** Wenn Wellenhöhe `waveH > 0.08` und Gegenlicht zur Sonne besteht, glüht der Wellenrücken **leuchtend Smaragdtürkis** (`vec3(0.10, 0.92, 0.84)`).
3. **Offener Punkt aus [`uebersicht-gameplay.md`](uebersicht-gameplay.md): Biom #4 *Bay Bridge Metro* (`city`, [`image copy 3.png`](image%20copy%203.png)) + Viadukt-Unterbau + Arch-Clamp:**
   - **Strecke [`data/tracks/bay_bridge_metro.json`](data/tracks/bay_bridge_metro.json) (~2,6 km, `biome: "city"`):**
     - Breite Hafen-Promenade mit 90°-City-Kurven + langem **High-Speed-Viadukt (`isElevatedBridge: true`)** über der Küstenbucht, gefüllten `minimapContextRoads` (Stadtstraßen-Netz auf der Minimap!) sowie wolkenkratzer-gesäumter Westseite und offener Bucht (`hasOcean: true, oceanLevelY: 0.0`) im Osten.
   - **City-Props [`tools/assets/gen_city_props.py`](tools/assets/gen_city_props.py) → `assets/models/city/*.glb`:**
     - `suspension_bridge.glb` (monumentale Hängebrücke rechts/quer über die Bucht wie in [`image copy 3.png`](image%20copy%203.png)), `skyscraper_a/b/c.glb` (Glas-/Beton-Fassaden mit beleuchteten Fenstern für `NightNeon`), `highway_gantry.glb` (grüne Überkopf-Schilderbrücke über die Fahrbahn), `city_tree.glb`, `container_crane.glb`, `ferry_boat.glb`, `start_arch.glb`.
   - **Viadukt-Unterbau & Pfeiler ([`TrackMeshBuilder.cpp`](src/render/TrackMeshBuilder.cpp)):**
     - Wenn `isElevatedBridge == true`: echte **Brücken-Unterseite (`BridgeDeckBottom`)** und regelmäßige **Stahlbeton-Pfeiler alle 32 m bis `terrainHeight - 2.0 m`** generieren (inkl. `shadowIndices`, damit Brücken realistische Schatten aufs Wasser/Ufer werfen!).
   - **Terrain-Shader (`biomeId = 3` `"city"`):** in [`BiomeTerrainHeight.hpp`](src/render/BiomeTerrainHeight.hpp), [`BeachTerrainPass.cpp`](src/render/BeachTerrainPass.cpp) und [`beach_terrain.wgsl`](src/render/shaders/beach_terrain.wgsl) befestigte Kai-Kaimauern, Stadt-Asphalt-/Parkflächen & Hafenbecken unterstützen.
   - **HUD & Arch-Clamp:** Button `Track: Bay Bridge Metro (City)` im Pause-Menü (`RacerHud.cpp`) ergänzen; Durchfahrts-Breiten-/Pylonen-Prüfung (`Arch-Clamp`: `clearWidth >= smp.width + 3.0 m` für `start_arch`, `rock_arch`, `highway_gantry`) beim Track-Load/Simulation erzwingen.

---

## Block H4 — Beleuchtung, Motion Blur, Soft-Particles, `flaws.md`-Feinschliff & Smoothness (`engine/src/gpu/` + `ChaseCamController`)

1. **Speed-Driven Radial Motion Blur (`PostProcessPass.hpp/.cpp` + `tonemap.wgsl`):**
   - [`PostProcessPass.hpp`](../../engine/src/gpu/PostProcessPass.hpp): Methode `SetMotionBlurIntensity(float strength)` (`[0.0f..1.0f]`) hinzufügen; in `flareParams.w` (aktuell unbenutzt, `TonemapUniforms` bleibt exact `80 Bytes`!) übergeben.
   - [`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl#L140): Vor DoF/Tonemap optional **8-Tap Radial Velocity Blur** zentriert auf `(0.5, 0.56)` (unteres Bilddrittel / Fluchtpunkt vor dem Auto!):
     - Innerer Radius `r < 0.22` bleibt **100 % unberührt (Auto gestochen scharf!)**;
     - Zu den Bildschirmrändern steigt der 8-Tap-Radialzug skaliert mit `ubo.flareParams.w` (`strength = speed > 150 ? ... : 0`, im Boost verstärkt).
2. **Soft-Particle-Depth-/Floor-Fade (`particles_render.wgsl` + `GpuParticleSystem.cpp` — aus [`uebersicht-gameplay.md`](uebersicht-gameplay.md) M5):**
   - **WICHTIG (Render-Pass-Reihenfolge [`EngineCore.cpp:432-447`](../../engine/src/engine/EngineCore.cpp#L432-L447)):** `gpuParticles_.Render` läuft im noch offenen HDR-Pass **BEVOR** `PreparePostProcessPass` (`depth_linearize`) ausgeführt wird! Darum NIEMALS direkt das aktive `DepthStencilAttachment` samplen (Vulkan-Hazard!).
   - **Saubere Umsetzung:** Kombiniere entweder (a) einen weichen **Floor-/Ground-Proximity-Fade** direkt über `p.posSize.y - p.params.w` (`floorY` + `smoothstep(0.0, 0.32, ...)`) in `particles_render.wgsl` ODER (b) ein echtes Depth-Copy/Resolve nach `SnapshotOpaqueToCopy`, sofern `needsSnapshot == true`, um eine read-only `linearDepthView` vor `OpenTransparentPass` bereitzustellen.
3. **Verbleibende `flaws.md`-Grafik-Fixes mit direktem Einfluss auf den 3D-Racer:**
   - **`S-04` (`pbr.wgsl:996-1000`):** Transmission/Glas-Spekular nicht zu 96 % wegmischen (`mix(diffuseDirect + ambientDiffuse, transmittedColor, transFactor) * (1.0 - fresnelGlass) + specularDirect + ambientSpecular + emissive`) → glänzende Scheinwerfer-Abdeckgläser & Cockpitscheiben!
   - **`S-05` (`pbr.wgsl:946-965`):** IBL Multiscatter-Kompensation (`Ems`) für Metalle/Felgen + `ao` auch auf Clearcoat-IBL (`ccEnv * ccFresnel * ccFactor * ao`) gegen leuchtende Fugen.
   - **`S-07` (`gtao_blur.wgsl:30-31`, `tonemap.wgsl:188-192`):** 1-px-Diagonalversatz im Blur (`2 * coord + 1`) korrigieren; AO nicht über Emissives/Headlights/Sonnendirektlicht multiplizieren.
   - **`S-09` & `PP-16` & `PP-17` (`bloom.wgsl`, `fxaa.wgsl`, `auto_exposure.wgsl`):** `isFinite`-Schutz in allen Bloom-Mips + normierte Upsample-Gewichtung; Film-Grain/Dither erst nach FXAA (`fxaa.wgsl`); Auto-Exposure über tiefes Bloom-Mip statt 64 Einzelpixel.
   - **`S-19` (`skybox.wgsl`):** weiche 3D-Zell-Sterne statt blockiger Pixel-Sterne (`SkyboxUniforms::horizonColor.w` überträgt bereits `cloudTimeSec` laut [`Skybox.hpp:26`](../../engine/src/gpu/Skybox.hpp#L26) — keine UBO-Größenänderung nötig!).
   - **`PP-12` (`ShadowPass.cpp:382-497`):** Dual-Pipeline (opakes Mesh mit `CullMode::Back` ohne FS vs. Alpha-Mask-Foliage) + Upload-Ring-Abbruch **vor** `LoadOp::Clear`.
   - *(Hinweis: Tiefe Engine-RHI-Umbauten aus [`flaws.md`](../../flaws.md) Phase 4 wie Vulkan `DeletionQueue`/`R-01`, `PresentSurface`/`R-02`, `Per-Frame CpuRing`/`P-06`, Reverse-Z/`C-05` sind separat geplant und kein Blocker für `3d_racer` v0.4.)*
4. **Schatten-Texel-Snapping & Beleuchtungs-Feinschliff (`ShadowPass.cpp`, `RacerApp.cpp`):**
   - In [`ShadowPass.cpp`](../../engine/src/gpu/ShadowPass.cpp): sicherstellen, dass Cascade-Ortho-Projektionen auf das Schatten-Texel-Raster einrasten (verhindert jegliches Kaskaden-Shadow-Kribbeln bei weicher Kamerafahrt!).
   - **`NightNeon`-Streckenbeleuchtung:** entlang enger Haarnadeln/Schikanen gezielt abwechselnde Cyan/Magenta-`PointLight`-Akzente auf Streetlamps (im strikten 32-Lichter-Budget mit Distanz-Priorisierung relativ zum Spieler-Auto!).
   - **Auto-Exposure & Helligkeits-Balance unter `rock_arch`:** aktiviertes sanftes `AutoExposure` optional oder gezielte Schatten-Aufhellung (`shadowFillBoost = 0.14f`), damit unter Felsbögen kein Schwarz-Absaufen entsteht.
5. **Kamera- & Bewegungs-Smoothness (`ChaseCamController.hpp/.cpp`):**
   - **Getrennte Feder-Dämpfer-Kanäle:**
     - `smoothCamPos` (horizontale Nachlauf-Feder + vertikaler Dämpfer über Kuppen),
     - `smoothLookAt` (Vorhalt in Kurvenrichtung + sanftes Counter-Panning im Drift),
     - `smoothBankRoll` (folgt Strecken-Überhöhung zu 45 %),
     - `boostPunchOffset` (weicher kurzer Kamera-Zug beim Zünden von Boost/Overdrive),
     - **Geschwindigkeits-Mikro-Shake & Landing-Thump:** minimaler hochfrequenter Cockpit-Vibrations-Offset auf Curbs (`onCurb`), Schotter (`|d| > halfWidth`) und hartem Aufsetzen (`landingReboundTimer_`).

---

## Block H5 — Gameplay-Erweiterungen (`racer_sim`)

1. **Apex-Mastery & Near-Miss-System (`ArcadeCar.cpp`, `RaceWorld.cpp`, `RacerTypes.hpp`):**
   - `SimEventType` erweitern um `ApexHit`, `NearMiss`, `OverdriveIgnite`, `TrackProgressMilestone`.
   - **Near-Miss (`RaceWorld.cpp`):** Wenn der Spieler mit `> 150 km/h` (und Relativgeschwindigkeit `> 25 km/h`) innerhalb `|ds| < 3.2 m` und `1.95 m < |dd| < 2.95 m` ohne Kontakt an einem KI-Rivalen vorbeizieht -> **`NEAR MISS! +12 % BOOST & +350 PTS`** (Cooldown `1.5 s` pro Rivale).
   - **Apex-Mastery:** Innerhalb von Kurven (`|curvature| > 0.015`) innen über den Curb räubern (`onCurb && speedKmh > 125`) -> **`APEX! +200 PTS`**, erhält aktive Drift-Combo-Zeit!
2. **Turbo-Overdrive (`ArcadeCar.cpp`):**
   - Bei `boostPercent >= 80 %` und Boost-Doppel-Tap (oder durch Halten nach `BoostIgnite` ab > 80 %) zündet **`OVERDRIVE`**: `+14 km/h` zusätzlicher Peak, violett-blauer Flammenstrahl, erhöhtes FOV & `Backfire`-Burst.
3. **Dynamisches Wetter-Morphing (`RaceWorld.hpp/.cpp` + `RacerApp.cpp`):**
   - Neuer Parameter `float weatherWetness_{0.0f}` (`[0..1]`): bei `--dynamic-weather` oder `F7` füllen und leeren sich Straßenpfützen, Regen-Intensität und Wet-Grip weich über **12 Sekunden** statt hartem Sprung!
4. **Rivalen-Persönlichkeiten & Zielmedaillen (`AiRivalController`, `SaveManager`):**
   - 5 benannte Rivalen (*„Kaito“*, *„Elena“*, *„Vex“*, *„Sora“*, *„Dante“*) mit individuellen Skill-/Aggressivitäts-Multiplikatoren.
   - Strecken-Medaillen-Schwellenwerte (*Bronze / Silber / Gold / Platin*) in `data/tracks/*.json` -> persistiert in `SaveManager`.
5. **Photo-Mode 2.0 (`RacerApp.cpp`):**
   - `H` schaltet echten **Photo-Pause-Modus** ein: Simulation friert exakt am aktuellen Frame ein; **Maus-Drag / Pfeiltasten + Mausrad** orbitieren/zoomen die Kamera frei ums Auto; `[ / ]` wechselt Fokus-Distanz (`DoF`) & `G` schaltet `ColorGradingPreset` (`WarmCinema`, `CoolSciFi`, `BleachBypass`, `Noir`); `F12` speichert direkt nach `screenshots/photo_<timestamp>.png`!
6. **Fehlende Spielmodi aus [`uebersicht-gameplay.md`](uebersicht-gameplay.md) (*Drift Attack* & *4-Biom-Grand-Prix*):**
   - **`enum class GameMode { ArcadeRace, TimeTrial, DriftAttack, GrandPrix }` in `RaceWorld` / `RacerHud`:**
     - **`DriftAttack`:** 1- oder 2-Runden-Punktejagd ohne KI-Blockaden (oder mit Geist) mit Bronze/Silber/Gold-Drift-Score-Zielen und separatem Best-Score in `SaveManager`.
     - **`GrandPrix`:** automatische 4-Rennen-Tour (*Coral Coast → Alpine Ridge → Red Rock → Bay Bridge Metro*) mit Punktevergabe pro Rennen (`10 / 6 / 4 / 3 / 2 / 1`) und Pokal-Auswertung nach Lauf 4!
7. **Doku-/WASM-Hygiene aus [`uebersicht-gameplay.md`](uebersicht-gameplay.md) (`F1`, `F8`, `M6`):**
   - In [`uebersicht-gameplay.md`](uebersicht-gameplay.md#L5) tote Links (`ai-instructions-grafik-sound.md`, `ai-instructions-game-engine.md`) auf [`plan-next-prototype.md`](plan-next-prototype.md) umbiegen (`F8`).
   - *(Optional später nach Desktop-Abnahme)* [`games/3d-racer/CMakeLists.txt`](CMakeLists.txt#L20): Emscripten-Entry für Browser-WebGPU vorbereiten (`if(NOT EMSCRIPTEN)` lockern, `racer_sim` ist bereits plattformneutral).

---

## Block H6 — Next-Gen HUD, Minimap & Audio-Ausbau (`RacerHud`, `MinimapPass`, `RacerAudio`)

1. **Tachometer + Drehzahl-Balken + Drift-Winkel-Anzeige (`RacerHud.cpp` über `bgl::ui` `AddProgress` + `AddLabel` + `WidgetStyle::skewX`):**
   - Unterhalb/neben der `KM/H`- und `GEAR`-Anzeige: **farbiger `AddProgress`-RPM-Balken (`SetProgress(rpm01)` + dynamisches `SetColor(...)` auf das `UiWidget`: Grün → Cyan → Gelb → blinkender Rot-Begrenzer `SHIFT!` per `AddLabel`)**, **Ladedruck/Overdrive-Badge** sowie beim Driften eine kompakte **Schlupfwinkel-Leiste (`AddProgress` + `SetProgress` + `±45°`-Label)** unter `DRIFT +PTS`. *(Nutzt exakt [`UiContext.hpp`](../../engine/src/ui/UiContext.hpp#L62-L125): `SetColor` setzt bei `ProgressData` `fillColor`, `SetProgress` setzt den Füllstand!)*
2. **Live-Abstands- & Sector-Tower (`RacerHud.cpp`):**
   - Kompakte 3-Zeilen-Rennleiter oben links: Rivalenname & Abstand (`▲ Kaito +0.4s` / `▼ Elena -1.1s`) sowie Sektor-Farbbalken (*Violett/Grün/Rot*).
3. **Cinematic Countdown-Flyby & Finish-Podium (`ChaseCamController` + `RacerApp` + `RacerHud`):**
   - **0.0–2.7 s Countdown:** Kamera fährt weich aus einer Tiefwinkel-Front-3/4-Perspektive entlang der 6 gestarteten Fahrzeuge zurück hinter das Spieler-Auto und rastet exakt auf `GO!` ein!
   - **Finish-Podium:** Kamera umkreist langsam das Spieler-Auto mit aktivem Bokeh-DoF; Finish-Panel zeigt erreichte Medaille (*PLATIN / GOLD / SILBER / BRONZE*), Drift-Score, Near-Misses, Next-Track- & Replay-Ghost-Buttons.
4. **Minimap (`MinimapPass.cpp`) & Audio (`gen_racer_audio.py`, `RacerAudio.cpp`):**
   - `MinimapPass`: gerichteter Spieler-Pfeil (rotiert nach `yawRad`), Boost-Pad-Punkte auf der Strecke, schimmernde Gold-Spur bei Bestzeit-Pace.
   - `RacerAudio` + `gen_racer_audio.py`: neue synthetisierte Samples **`turbo_flutter.wav`** (beim Gaswegnehmen nach Boost/hohem RPM), **`exhaust_pop.wav`** (Runterschalten & Backfire), **`near_miss_whoosh.wav`**, **`thunder_distant.wav`** (gelegentlich im Regensturm).

---

## Block H7 — Schrittweise Verifikations-Gates für Teil B (Gemini Helium)

Führe nach **jedem** Block den zugehörigen Gate-Check durch — niemals alles ungetestet bis zum Schluss aufstauen:

- **Gate H1 (Texturen & Material-Export):**
  ```bash
  python3 -c "import sys; sys.path.append('games/3d-racer/tools/assets'); import tex_gen; tex_gen.generate_all()" && ls -la games/3d-racer/tools/assets/.tex_cache/
  ```
- **Gate H2 (Hyper-Detail Cars + Sim):**
  ```bash
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_car.py && \
  node games/3d-racer/tools/validate_racer_glb.mjs games/3d-racer/assets/models/car/*.glb && \
  cmake --build build/Release --target 3d_racer racer_sim_tests -j8 && ./build/Release/racer_sim_tests
  ```
- **Gate H3–H4 (Umwelt, Shader, Motion Blur, Smoothness):**
  ```bash
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_beach_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_alpine_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_canyon_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_city_props.py && \
  node games/3d-racer/tools/validate_racer_glb.mjs games/3d-racer/assets/models/*/*.glb && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check
  ```
- **Gate H5–H6 (Gameplay, UI, Audio & Vollabnahme):**
  ```bash
  python3 games/3d-racer/tools/assets/gen_racer_audio.py && \
  python3 engine/scripts/check_layering.py && \
  python3 engine/scripts/check_shader_sync.py && \
  cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j8 && \
  ./build/Release/racer_sim_tests && \
  ctest --test-dir build/Release --output-on-failure -R "RacerSmoke|TrackSpline|ArcadeCar|RaceSession|AiRivals|GhostRecorder|Airborne|LayeringCheck|ShaderSyncCheck|AllUnitTests" && \
  ./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 25 --screenshot /tmp/racer_v4_intro_beach.png && \
  ./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 260 --screenshot /tmp/racer_v4_action_beach.png && \
  ./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/coupe.json --weather rain --time night --headless --frames 180 --screenshot /tmp/racer_v4_night_rain.png && \
  ./build/Release/3d_racer --track data/tracks/alpine_ridge.json --car data/cars/apex_s.json --headless --frames 220 --screenshot /tmp/racer_v4_alpine.png && \
  ./build/Release/3d_racer --track data/tracks/red_rock_arch.json --car data/cars/phantom_r.json --headless --frames 220 --screenshot /tmp/racer_v4_canyon.png && \
  ./build/Release/3d_racer --track data/tracks/bay_bridge_metro.json --car data/cars/coupe.json --headless --frames 220 --screenshot /tmp/racer_v4_city.png && \
  ./build/Release/3d_racer --backend webgpu --track data/tracks/coral_coast.json --headless --frames 25 --screenshot /tmp/racer_v4_webgpu.png
  ```
- **Pflicht-Sichtprüfung aller 7 Screenshots via `read_file`:** Carbon-/Bremsscheiben-Texturen, sichtbare Querlenker/Bremssättel, aktive Spoiler-/Scheibenwischer-/Vogelflügel-Animationen, Radial Motion Blur bei Action-Shots, glühendes Wellenkamm-SSS am Strand, schimmernde Ideallinie & Nässe auf Asphalt, *Bay Bridge Metro* Viadukt + Hängebrücke + Skyline (ohne `AgX`-Milchschleier!), sowie saubere HUD-Anzeigen (RPM, Drift-Winkel, Rivalen-Abstand, Minimap-Pfeil).
