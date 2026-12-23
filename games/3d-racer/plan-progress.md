# 3D Racer v0.5 — Fortschrittsprotokoll (`plan-realism-smoothness.md`)

**Branch:** `3D-racer`  
**Direktive:** WebGPU First (`BackendType::WebGpu`), reines Standard-WGSL, Build immer `-j8`, kein Push.

## Phase 1 — Realistische Simcade-Fahrphysik
- [x] 1.1 Erweiterte Fahrzeugparameter (`RacerTypes.hpp`, `ConfigLoader.cpp`, `RacerApp::SaveCarConfigToDisk`, `data/cars/*.json`)
- [x] 1.2 4-Rad-Lasttransfer, Pacejka-Reifenmodell, Kamm-Kreis, Banking & Impuls-Kollision (`ArcadeCar.{hpp,cpp}`, `RaceWorld.cpp`)
- [x] 1.3 KI-Basis-Kurvenbremsen (`AiRivalController.cpp`)
- [x] Gate Phase 1 (`racer_sim_tests`: 20/20 PASSED, inkl. 4 neuer Tests) + Commit

## Phase 2 — Smoothness, Fullscreen/ESC, Kamera & WebGPU Frame-Pacing
- [x] 2.1 WebGPU-Default, Borderless Fullscreen, `ESC` Quit, `--windowed`/`--no-vsync`
- [x] 2.2 WebGPU-RHI Fixes (`R-06` bereits zero-copy, `R-10`/`R-13`), Single-Submit (`OnBeforeGpuSimulate`), Shadow Safe-Abort & `C-08` Multi-Pass-Clustering
- [x] 2.3 `VisualCarState`-Interpolation (`InterpolateCarState`), wrap-sicheres `wheelSpinRad`, Catmull-Rom Ghost
- [x] 2.4 Geschwindigkeitsadaptive Eingabe-Pipeline (`InputRouter`)
- [x] 2.5 Lenkrad-Achse (`gen_car.py` + 3 Cars neu generiert), achsphasenversetzte Brückenfugen, GT-Federung, weiche Kosinus-Wischer & geschlossene Tumbleweeds
- [x] 2.6 Kamera mit $C^1$-stetigen `SmoothDamp`-Federn (`ChaseCamController`)
- [x] Gate Phase 2 (`racer_sim_tests` 20/20 + `3d_racer --backend webgpu --validation` 240 Frames, 0 Validation-Fehler) + Commit

## Phase 3 — Grafik, dezenter Bloom, Assets, Audio & Partikel 2.0
- [x] 3.1 Licht, Bloom-Reduktion (`0.08`/`0.16`, Threshold `1.90`), `Depth32Float`, `near=0.35m`, IBL, `4×4` Auto-Exposure, Contact Shadows, `AgX Punchy`, FXAA-Dither-Reihenfolge (`PP-16`), Beer-Lambert-Wolken
- [x] 3.2 Photorealistischer Asphalt, verwitterter Beton (kein Spielzeug-Cyan!), 6-Punkt-W-Profil Armco, `448×448` Terrain & tiefer Ozean mit analytischen Gradienten
- [x] 3.3 Assets (Teilschritte): Karmesinrote Rücklichter, realistische Rivalen-Lackierungen, `validate_racer_glb.mjs` Budget `160k`, `cliff_b.glb`/`cliff_a.glb`/`rock_islet.glb` 4-Eck-Hangverankerung in `RacerPrefabManager.cpp`, `gen_leaf_card()` + `alpha_mask_cutoff` + **echtes `city_tree.glb` mit Ästen & 44 `alphaMode=MASK`-Blattkarten** (Validator: `0` Errors/Warnings, `City_Tree_Leaf alphaMode=MASK cutoff=0.45`)
- [x] 3.4 Audio-Engine-Umbau (6 `AudioBus`, RAM-Preload/Copy-Instancing, FDN/Delay-Reverb + LPF, 3-Band-Motor, Getriebe-Whine, Road-Roll, Doppler-Rivalen, Final-Lap-Stinger, Musik-Toggle `[M]`) — Commit `71cce53`, `SoundEngineTest.*` `12/12 PASSED`
- [x] 3.5 Partikel 2.0 (`80-B` `GpuParticle`, Wake-Turbulenz, FBM-Rauch mit Sonnen-Shading, Schwarzkörper-Funken, Gischt-Wake, Backfire-Kegel, Schotter/Debris, radlastgewichteter Rauch, geschärfte/schmalere Funken in `particles_render.wgsl` + `RacerVfx.cpp`)
- [x] Gate Phase 3 (Shader `44/44` + `6/6` Racer OK, `bgl_unit_tests` `387/387 PASSED`, GLB-Validator `0` Errors/Warnings, WebGPU `--validation` `0` Errors, Screenshot `/tmp/racer_v5_phase3_check.png`) + Commit

## Phase 4 — Performance-Optimierungen (`Perf-1` bis `Perf-10`)
- [x] Perf-1 State-Elision (`CommandList.hpp`), Mip-Batching (`PrepareSceneMipBatch`, 1 Encoder/Submit) & nicht-blockierende BindGroup-Validation (`WebGpuPipelines.cpp`)
- [~] Perf-2 Leerlauffahrender `GpuCuller` deaktiviert, `staticTransformVersion_`/`dynamicTransformVersion_` getrennt (`Scene.{hpp,cpp}`), `FlatNodeInstanceCache` (`DrawHelpers.hpp`) — Indirect-Culling weiterhin offen
- [~] Perf-3 Cascade-Shadow-Culling (`ShadowPass.{hpp,cpp}`: Frustum, Radius, `K2->LOD2`) — `1024²×3` 2DArray-CSM & Staggering weiterhin offen
- [~] Perf-4 GPU-Compute `AliveList` + `DrawIndirectArgs` (`particles_sim.wgsl`, `weather_sim.wgsl`, `particles_render.wgsl`, `GpuParticleSystem.{hpp,cpp}`); Half-Res Smoke Composite siehe Offene Punkte
- [~] Perf-5 Smart Transmission Bypass (`PipelineRender.cpp`) + konfigurierbares `--msaa 1|2|4` (Core-WebGPU klemmt `2x` auf `1x`); Compute-MipGen siehe Offene Punkte
- [~] Perf-6 Distanz-Gating in `pbr.wgsl` (Fallback-Bump `< 26 m`, Regenstreifen `< 34 m`); Opaque `Z-Pre-Pass` siehe Offene Punkte
- [~] Perf-7 3-Frame-`autoExposureIntervalFrames_` (`PostProcessPassRender.cpp`) + SSR-Distanz-Gating (`< 110 m`) & adaptive Ray-Steps (`20/12` in `tonemap.wgsl`); separate `ssr_half.wgsl`/`godrays_quarter.wgsl` siehe Offene Punkte
- [x] Perf-8 `BeachTerrainPass` `8×8`-Chunks + `LOD0`/`LOD1` + Skirts + Hysterese, `OceanPass` `8×8`-Chunk-Frustum-Culling, `SkidmarkPass` Dirty-Span-Batching, `TrackPass` Single-Buffer-Merge (`mergedVb_`/`mergedIb_`/`mergedShadowIb_`)
- [~] Perf-9 CPU-RAM-Freigabe nach GPU-Upload (`.swap({})` in `PipelineScene.cpp`) — `toktx` KTX2/BC7 + Async-Decode siehe Offene Punkte
- [x] Perf-10 CLI-Qualitäts-Presets (`--quality low|balanced|high|ultra`) + `bgl::gpu::GpuFrameProfiler` (`TimestampQuery`, triple-buffered, in `Context` + `EngineCore` verdrahtet + `[F11]`-HUD-Anzeige in `RacerApp`/`RacerHud`)
- [x] Gate Phase 4 (`check_shader_sync: OK`, `44/44` WGSL→SPIR-V OK, `bgl_unit_tests` inkl. `SceneMeshTest.*`/`RhiTest.*`/`SoundEngineTest.*` `36/36 PASSED`, `racer_sim_tests` `26/26 PASSED`) + Commits `5be1bb7`, `46832ce`

## Phase 5 — Spiel-Loop, Menüs, KI-Ausbau & Polish
- [~] 5.1 Reverse-Layouts (`--reverse` → 8 Layouts), `RaceWorld::GetStandings()` & GP-Punkte für alle 6 Fahrer, `UserSettings`, manuelles Schalten (`E`/`Q`), Fahrhilfen, Stuck-Reset-Hinweis (`[R]`) — 3D-Titelmenü/Garage/Settings-GUI siehe Offene Punkte
- [~] 5.2 `AiDifficulty` (`Easy/Normal/Pro/Ace`) — Pro-Rivalen-JSON & Defensiv-Abwehr siehe Offene Punkte
- [~] 5.3 Schärfere/schmalere Funken (`RacerVfx.cpp`/`particles_render.wgsl`), `CockpitCam` inkl. Innenraum-LPF (`ChaseCamController`), `P1..P6` Finish-Leaderboard & Live-PB-Delta-Banner — Kurven-Chevrons/Tunnel-IBL/TAA siehe Offene Punkte
- [~] 5.5 Beta-Features: Start-Ghosting (`Beta-01`), Anti-Cut (`Beta-02`), 10-m-Ghost-Delta (`Beta-03`), 6 Metallic-Lackierungen `[L]` (`Beta-04`), `Eliminator`-20s-Timer & HUD (`Beta-05`), `20 s` Instant-Replay `[I]` (`Beta-06`), dynamische Wetter-Kopplung (`Beta-07`), weicher Bremsscheiben-Glow (`Beta-09`), Contact-AO-Decals unter allen 6 Autos (`Beta-11`), Tunnel-Decken-Clamp (`Beta-13`), Nacht-Straßenlaternen-Halos (`Beta-14`), Untergrund-/Landungs-Haptik (`Beta-15`), Minimap-Sektorlinien & Speed-Zoom (`Beta-16`), `[U]` `MPH`/`KM/H` + `[C]` 4 Farbenblinden-Paletten (`Beta-17`), Frame-Time-Protection (`Beta-18`), `[F9]` Bug-Report-Bundle (`Beta-19`), `[M]` Musik-Toggle (`Beta-20`), KI-Defensivlinie, Tunnel-IBL-Dämpfung & interaktives Pause-/Garage-/Settings-Menü (`RacerHud.cpp`)
- [x] Gate Phase 5 (`racer_sim_tests`: `26/26 PASSED`, inkl. `EliminatorModeEliminatesLowestRacerAfterTwentySeconds`) + Commit `8e68ea8`

## Phase 6 — Abschlussprüfung & Verifikation
- [x] `check_layering.py`: OK (`0` violations)
- [x] `check_shader_sync.py`: OK
- [x] `compile_shaders_spirv.mjs --check`: OK (`44/44` WGSL→SPIR-V, `spirv-val vulkan1.3 OK`)
- [x] `ctest`: `39/40 PASSED` (`NativeHeadlessSmokeTest` `Not Run`, da `asset_inspector` im gezielten Build nicht mitgebaut wurde)
- [x] 4 finale Headless-WebGPU-`--validation`-Läufe (`coral_coast`, `night_rain`, `bay_bridge_metro`, `--reverse`): **`0` Errors / `0` WebGPU Validation-Errors**
- [x] Alle 4 finalen Screenshots via `read_file` visuell geprüft (`/tmp/racer_final_beach.png`, `/tmp/racer_final_night_rain.png`, `/tmp/racer_final_city.png`, `/tmp/racer_final_reverse.png`)

## Entscheidungen & Abweichungen
- **Phase 1.2 (`ArcadeCar.cpp`):**
  - `powertrainGain = clamp(baseAccelMs2 / 7.2f, 1.0f, 3.2f)` + `shiftCutTimer_ = 0.055s` (DCT-Schaltzeit) hält die bestehende `ArcadeCarTest`-Vertragsbedingung (`>120 km/h` in `420` Ticks und Drift-Exit `>90 km/h`) und bewahrt dabei reale Massen-, Drehmoment- und Übersetzungsverhältnisse.
  - **ABS/EBD + TCS + ESC in `NormalGrip`:** Bremse auf `0.86 * mu * fzF` / `0.68 * mu * fzR` begrenzt (verhindert Heckblockier-Dreher); TCS priorisiert Seitenführung vor Antriebsschlupf; ESC dämpft `|beta| > 8.5°` in `NormalGrip` (in `DriftInitiation`/`ActiveDrift` offen für kontrollierte 20–40°-Drifts).
  - **Airborne-Erkennung:** Längsneigung aus Centerline `proj.sample.pos.y` statt `trackGroundY`, damit seitliches Rutschen auf überhöhten Kurven keine Fehl-Sprünge auslöst.
  - **Wand-Kollision:** `yawRate_` wird weich Richtung Wandtangente geglättet statt pro Tick aufzusummieren (verhindert Dreh-Explosionen).
  - **`PowertrainReachesTopSpeedEquilibriumWithoutNaN`:** nutzt `R = 650 m`-Kreis (Kurvengrip > 265 km/h), damit reales Aerodynamik-/Limiter-Gleichgewicht um `235 km/h` ohne Wandkontakt geprüft wird.
- **Phase 1.3 (`AiRivalController.cpp`):** Geschwindigkeitsabhängiger Look-Ahead (`9..34 m`), dichte Krümmungsvorausschau bis `100 m`, `muEff = tireGripMu * wetGripFactor * 0.58f`, Centerline-Bias in engen Haarnadeln (`curv > 0.014`) und `hardImpactCount` in `AiRivalEntity` für den Gate-Test (`0` harte Wandtreffer über 3 volle Runden auf `coral_coast` für alle 5 Rivalen).
- **Phase 2.2:** `R-06` (`WebGpuResources.cpp::WriteTexture`) und Shadow Texel-Snapping (`ShadowPass.cpp::ComputeFocusedLightMatrix`) waren bereits sauber implementiert. `R-10` über `errorHealthHolder_` (`unique_ptr<shared_ptr<BackendHealth>>`) abgesichert; `R-13` setzt `minUniformBufferOffsetAlignment = 256u`. `C-08` (`SceneMeshOps.cpp`) ergänzt Multi-Pass-`ClusterMeshWithGrid` vor dem Area-Fallback.
- **Phase 2.5:** `gen_car.py` erzeugt `Driver_Wheel_Rig` flach in XY und rotiert das Node-Objekt um `72°` um X; alle 3 GLBs (`coupe`, `apex_s`, `phantom_r`) neu exportiert. `validate_assets.py` existiert nicht unter `tools/assets/` (übersprungen).

- **Phase 3.1:** `ColorGradingPreset::None` heißt im Code `ColorGradingPreset::Neutral`. `Depth24Plus` wurde zentral über `Context::GetDepthFormat()` (`Depth32Float`) in Engine, Tests, Racer und Medieval (`Overlay3D`, `TerrainPass`, `WaterPass`) ersetzt. `particles_render.wgsl` vermeidet WGSL-Schlüsselwort `meta` (`pMeta`). `tonemap.wgsl` rein ASCII (kein Em-Dash in C++-Embedding).

## Offene Punkte / Blocker (ehrlicher Restbestand)
- **3.3.A / 3.3.C / 3.3.D:** 1024-px-Folien-/Fassaden-Texturgeneratoren in `tex_gen.py`, `alphaMode=MASK`-Umbau aller Baum-/Prop-Skripte (`gen_*_props.py`), Class-A-Karosserie-Neubau (`95k–145k` Tris), `fetch_real_assets.py` / `rig_external_car.py` v2.0; einzelne `cliff_b.glb`-Felsen auf Hangneigung noch leicht schwebend (in `/tmp/racer_final_beach.png` sichtbar).
- **3.4 Emscripten WASM:** `BGL_ENABLE_AUDIO` in `engine/CMakeLists.txt` ist aktuell noch `AND NOT EMSCRIPTEN` (Native-Desktop-Audio komplett fertig).
- **Phase 4 Rest:** `GpuCuller`-Indirect, `1024²×3` 2DArray-CSM & Staggering, Half-Res Smoke Composite (`particles_composite.wgsl`), `mipgen_compute.wgsl`, Opaque `Z-Pre-Pass`, separate `ssr_half.wgsl` / `godrays_quarter.wgsl`, `toktx` KTX2/BC7 + Async-Decode, Einbindung von `GpuFrameProfiler` in `EngineCore`/F11-HUD.
- **Phase 5 Rest (Public-Beta-UI/Grafik):** 3D-Showcase-`TitleMenu`/`GarageSelect`/`Settings`-UI-Screens, Pro-Rivalen-JSONs & Defensiv-Linie, animierte Fahrer-Unterarme, Kurven-Chevrons & Startampel-Brücke, Tunnel-IBL-Dämpfung, `taa.wgsl` + Pipeline-Prewarm, `20 s` Instant-Replay (`Beta-06`), Lackierungs-Editor (`Beta-04`), nasse Pfützen-Wellen (`Beta-08`), Blitzlichter/Fahnen (`Beta-10`), Kontakt-AO-Decal (`Beta-11`), Scheibenwischer-Wipe (`Beta-12`), Lampen-Halos (`Beta-14`), Farbenblinden-Paletten/HUD-Scale (`Beta-17`), GPU-Auto-Detect (`Beta-18`).
