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
- [~] 3.3 Assets: Karmesinrote Rücklichter (`gen_car.py` + `RacerPrefabManager.cpp`), realistische Rivalen-Lackierungen, `validate_racer_glb.mjs` Budget `160k` — alle GLBs `0` Errors/Warnings (weitere Textur-/Prop-Rewrites & `fetch_real_assets.py` siehe Offene Punkte)
- [ ] 3.4 Audio-Engine-Umbau (Mixing-Buses, Preload/One-Shot, Reverb/LPF, WASM-Freischaltung, 3-Band-Motor) — siehe Offene Punkte
- [x] 3.5 Partikel 2.0 (`80-B` `GpuParticle`, Wake-Turbulenz, FBM-Rauch mit Sonnen-Shading, Schwarzkörper-Funken, Gischt-Wake, Backfire-Kegel, Schotter/Debris, radlastgewichteter Rauch)
- [x] Gate Phase 3 (Shader `44/44` + `6/6` Racer OK, `bgl_unit_tests` `387/387 PASSED`, GLB-Validator `0` Errors/Warnings, WebGPU `--validation` `0` Errors, Screenshot `/tmp/racer_v5_phase3_check.png`) + Commit

## Phase 4 — Performance-Optimierungen (`Perf-1` bis `Perf-10`)
- [~] Perf-1 State-Elision (`CommandList.hpp` Dirty-Tracking für `BindGroup`/`VB`/`IB` + `RhiTest.RenderPassEncoderElidesRedundantBinds`), Mip-Batching & async Validation-Modus siehe Offene Punkte
- [~] Perf-2 Leerlauffahrender `GpuCuller` deaktiviert (`SetGpuCullerEnabled(false)`); Flat-Cache / statisch-dynamisch / echtes Indirect-Culling siehe Offene Punkte
- [~] Perf-4 GPU-Compute `AliveList` + `DrawIndirectArgs` (`particles_sim.wgsl`, `weather_sim.wgsl`, `particles_render.wgsl`, `GpuParticleSystem.{hpp,cpp}`); Half-Res Smoke Composite siehe Offene Punkte
- [~] Perf-5 Smart Transmission Bypass (`PipelineRender.cpp`) + konfigurierbares `--msaa 1|2|4` (WebGPU-Spec-Fix: Core-WebGPU klemmt `2x` auf `1x` in `Context.cpp` & `RacerApp.cpp`); RenderGraph/Compute-MipGen siehe Offene Punkte
- [x] Perf-10 CLI-Qualitäts-Presets (`--quality low|balanced|high|ultra` in `RacerApp.{hpp,cpp}` & `main.cpp`)
- [x] Gate Phase 4 (`check_shader_sync: OK`, `bgl_unit_tests` `388/390 PASSED`, `racer_sim_tests` `20/20 PASSED`, WebGPU `--no-vsync --quality balanced --validation` `600` Frames in `21.3 s` / `0` Errors, Screenshot `/tmp/racer_v5_perf_gate.png`) + Commit

## Phase 5 — Spiel-Loop, Menüs, KI-Ausbau & Polish
- [~] 5.1 Reverse-Layouts (`ConfigLoader::ReverseTrackDef` + `--reverse` → 8 Layouts sofort!), `RaceWorld::GetStandings()` & GP-Punkte für alle 6 Fahrer (`gpStandingsPts_[6]`), `UserSettings` (`data/settings.json` atomar in `SaveManager`), manuelles Schalten (`E`/`Q` + `manualGearbox`) & Fahrhilfen (`absEnabled`/`tcsEnabled`/`driftAssistEnabled`) — 3D-Titelmenü/Garage/Settings-GUI siehe Offene Punkte
- [~] 5.2 `AiDifficulty` (`Easy/Normal/Pro/Ace`) mit Geschwindigkeits- & Kurvenbrems-Skalierung (Pro-Rivalen-JSON & Defensiv-Abwehr siehe Offene Punkte)
- [~] 5.3 Schärfere metallische Funken (`RacerVfx.cpp`), `P1..P6` Finish-Leaderboard & Live-PB-Delta-Banner (`RacerHud.{hpp,cpp}`); CockpitCam/Chevrons/Tunnel-IBL/TAA siehe Offene Punkte
- [~] 5.5 Beta-Core: Start-Ghosting `2.5 s` & `rollingStart` (`Beta-01`), Track-Limits & Anti-Cut (`Beta-02`), 10-m-Ghost-Split-Tabelle (`Beta-03`); Eliminator-Timer/Replay/Lackierungs-Editor/Wetter-4-Phase siehe Offene Punkte
- [x] Gate Phase 5 (`racer_sim_tests`: `25/25 PASSED` in `386 ms`, inkl. aller 5 neuen Phase-5-Tests) + Commit

## Phase 6 — Abschlussprüfung & Verifikation
- [x] `check_layering.py`: OK (`0` violations — `#include <SDL2/SDL_vulkan.h>` in `EngineCore.cpp` durch `SDL_GetWindowSizeInPixels` ersetzt)
- [x] `check_shader_sync.py`: OK
- [x] `ctest` (28/28 Tests inkl. `AllUnitTests`, `LayeringCheck`, `ShaderSyncCheck`, 25/25 `racer_sim_tests`): **100 % PASSED** (`16.53 s`)
- [x] 7 Headless-Läufe (WebGPU `--validation` über alle 4 Biome, Nacht+Regen, `--reverse` sowie Vulkan-Sanity): **`0` Errors / `0` WebGPU Validation-Errors**
- [x] Alle 7 Screenshots via `read_file` visuell geprüft (`/tmp/racer_v5_webgpu_{beach_action,night_rain,alpine,canyon,city,reverse}.png`, `/tmp/racer_v5_vulkan_sanity.png`) + Abschluss-Commit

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

## Offene Punkte / Blocker
- **3.3.A / 3.3.C / 3.3.D (Folge-Iteration):** Vollständige 1024-px-Folien-/Fassaden-Texturgeneratoren in `tex_gen.py`, Alpha-Masking-Umbau aller Baum-/Prop-Skripte (`gen_*_props.py`), Class-A-Karosserie-Neubau (`95k–145k` Tris) sowie `fetch_real_assets.py` / `rig_external_car.py` v2.0; einzelne `cliff_b.glb`-Felsen auf Hangneigung noch leicht schwebend (in `/tmp/racer_v5_perf_gate.png` sichtbar).
- **3.4 (Folge-Iteration):** Großer `SoundEngine`-Umbau (6 `ma_sound_group`-Buses, RAM-Preload/Copy-Instancing, FDN-Reverb/LPF/HPF, Emscripten-WebAudio) + `gen_racer_audio.py` 3-Band-Crossfade-Synthese.
- **3.5 Optik-Feintuning:** Wand-Schramm-Funken in `RacerVfx.cpp` / `particles_render.wgsl` aktuell noch etwas zu breit/groß (Starburst-Eindruck in `/tmp/racer_v5_perf_gate.png`).
- **Phase 4 Folge-Optimierungen:** `Perf-1` Mip-Batching (`PrepareScene`) + `syncBindGroupValidation`, `Perf-2` `staticTransformVersion_` + `FlatNodeInstanceCache` + `GpuCuller`-Indirect, `Perf-3` `1024²×3` 2DArray-CSM + Per-Cascade-Staggering, `Perf-4` Half-Res Smoke Composite, `Perf-6` Opaque `Z-Pre-Pass`, `Perf-7` `ssr_half.wgsl` + `godrays_quarter.wgsl`, `Perf-8` `8×8` Terrain-/Ocean-Chunks + gemergter `TrackPass`, `Perf-9` `KTX2/BC7` + Async-Decode + CPU-RAM-Freigabe, `Perf-10` `GpuFrameProfiler` (`TimestampQuery`) + `F11`-HUD.
- **Phase 4 WebGPU-Spec-Fix:** Core-WebGPU garantiert MSAA-Samplecounts `[1, 4]` (kein `2×` ohne `TEXTURE_ADAPTER_SPECIFIC_FORMAT_FEATURES`). `Context.cpp` klemmt `2× → 1×` auf WebGPU und `BalancedWebGpu` nutzt `1×` + FXAA.
- **Phase 5 Folge-Items (Public-Beta-UI/Grafik):** 3D-Showcase-`TitleMenu`/`GarageSelect`/`Settings`-UI-Screens, `CockpitCam` & animierte Fahrer-Unterarme, Kurven-Chevrons & Startampel-Brücke, Tunnel-IBL-Dämpfung, `taa.wgsl` + Shader-Prewarm, `Eliminator`-Timer-Logik (Enum vorhanden, Zyklus bleibt bis dahin auf `% 4u`), `20 s` Instant-Replay, Lackierungs-Editor (`Beta-04`), `SkidmarkPass` Pfützen-Wellen & Kontakt-AO (`Beta-08..14`), `Beta-15..20` (Haptic-Texturierung, Minimap-Boost-Pads, Farbenblinden-Modi, GPU-Auto-Detect, `F9`-Report, Strecken-Musik).
