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
- [ ] 3.1 Licht, Bloom-Reduktion, Depth32, IBL & Shader-Realismus
- [ ] 3.2 Track-, Terrain- & Ozean-Shader-Realismus
- [ ] 3.3 High-Poly Assets & Texturen (Blender)
- [ ] 3.4 Audio-Engine
- [ ] 3.5 Partikel 2.0 (80-B-Layout, Shading, Emitter)
- [ ] Gate Phase 3 + Commit

## Phase 4 — Performance-Optimierungen (`Perf-1` bis `Perf-10`)
- [ ] Perf-1..Perf-10 + Gate Phase 4 + Commit

## Phase 5 — Spiel-Loop, Menüs, KI-Ausbau & Polish
- [ ] 5.1..5.4 + Gate Phase 5 + Commit

## Phase 6 — Abschlussprüfung & Verifikation
- [ ] End-to-End Check + Commit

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

## Offene Punkte / Blocker
- *(keine)*
