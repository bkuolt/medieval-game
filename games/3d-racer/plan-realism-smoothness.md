# 3D Racer — Präzisions-Implementierungsplan v0.5 (für Gemini Helium)

> **Ziel-Modell:** **Gemini Helium** · **Thinking Effort:** **`High`** pro Phase (empfohlen, je Phase eine eigene Session) · **`XHigh`** nur bei Komplett-Durchlauf in einer Session · **nie `Low`/`Medium`** (Reifenphysik, `SmoothDamp`, `VisualCarState`, Blender-Pivots erfordern exakte Vorzeichen/Einheiten).
>
> **Basis:** Branch `3D-racer` auf Grundlage von [plan-next-prototype.md](plan-next-prototype.md) (v0.4 — **nicht verändern**). Reihenfolge strikt: **Phase 1 → 2 → 3 → 4 → 5 → 6**, nach jeder Phase das Gate grün.

## H. Ausführungsprotokoll für Gemini Helium (VOR jeder Session lesen)

### H.1 Arbeitsweise pro Session
1. **Lies nur:** Abschnitt `H`, Abschnitt `0` und **die eine beauftragte Phase**. Andere Phasen nicht vorab umsetzen (Ausnahme: explizit genannte Abhängigkeiten in `H.4`).
2. **Pro Aufgabe exakt diese Schleife:** (a) referenzierte Datei/Funktion per Symbolsuche öffnen — **Zeilennummern im Plan sind Orientierungswerte und können driften**; maßgeblich ist der Symbolname. (b) Ändern. (c) Betroffenes Target bauen (`cmake --build build/Release --target <t> -j8`). (d) Passende Tests laufen lassen. (e) Erst bei Grün zur nächsten Aufgabe.
3. **Nach jedem grünen Phasen-Gate:** `git add -A && git commit -m "feat(3d-racer): phase <N> - <kurz>"`. Kein Push (macht der Nutzer).
4. **Fortschritt protokollieren** in `games/3d-racer/plan-progress.md` (neu anlegen): je Aufgabe `[x]`/`[ ]`, abweichende Entscheidungen, offene Punkte. Bei Session-Neustart zuerst diese Datei lesen.

### H.2 Harte Regeln (nie verletzen)
- **Keine neuen externen Abhängigkeiten** (kein vcpkg/apt/npm-Paket), außer optional vorhandenes `toktx` (`Perf-9`, mit Fallback).
- **Shader:** nur Standard-WGSL, kein `#include` in Racer-WGSL, jede neue Engine-`.wgsl` in `ShaderManager.cpp` + `compile_shaders_spirv.mjs` registrieren (`check_shader_sync.py` muss grün sein).
- **Test-Verträge** aus Abschnitt `0.6` bleiben unverändert grün; bestehende Tests **nie** abschwächen/löschen, um ein Gate zu bestehen.
- **`games/medieval/`** nur für die Depth-Format-Umstellung (Aufgabe 3.1) anfassen.
- **Build** immer `-j8`, nie `-j` ohne Zahl. **Headless-Läufe** (`--headless`) müssen ohne Benutzerinteraktion durchlaufen (auch nach Phase 5 mit Titelmenü).
- **Keine Platzhalter/TODO-Stubs** als "fertig" markieren; was nicht geschafft wird, in `plan-progress.md` als offen dokumentieren.

### H.3 Stop-/Eskalationsregel
- Scheitert ein Gate **3×** an derselben Ursache: Aufgabe per `git restore`/`git stash` zurückrollen, Ursache + versuchte Fixes in `plan-progress.md` notieren, mit der nächsten **unabhängigen** Aufgabe (siehe `H.4`) fortfahren und am Session-Ende melden.
- Widerspricht der Plan dem tatsächlichen Code (Symbol existiert nicht, Signatur anders): **Code ist die Wahrheit** — minimal-invasive Anpassung wählen, Abweichung in `plan-progress.md` begründen.

### H.4 Abhängigkeiten & Prioritäten
| Aufgabe | Hängt ab von | Priorität |
|---|---|---|
| 1.1 → 1.2 → 1.3 (KI-Basis-Bremsen) | — | **MUSS** |
| 2.1 Fullscreen/ESC/WebGPU-Default | — | **MUSS** |
| 2.2 Single-Submit (`OnBeforeGpuSimulate`) | — | **MUSS** |
| 2.3 `VisualCarState` | 1.2 (neue State-Felder) | **MUSS** |
| 2.4 Input · 2.5 Animation · 2.6 Kamera | 2.3 | **MUSS** |
| 3.1 Licht/Bloom/Depth32 | — | **MUSS** |
| 3.2 Track/Terrain/Ozean-Shader | 3.1 | SOLL |
| 3.3 Assets (Blender) | — (Blender muss installiert sein, sonst überspringen + dokumentieren) | SOLL |
| 3.4 Audio-Engine | — | SOLL |
| 3.5 Partikel 2.0 (80-B-Layout, Shading, Emitter) | 1.2 (`wheelLoadN`) | SOLL |
| Perf-1, Perf-2, Perf-3 | Perf-2 vor Perf-3 | **MUSS** |
| Perf-4 (`AliveList`/`DrawIndirect`) | 3.5 | **MUSS** |
| Perf-5, Perf-6, Perf-7 | Perf-6 nach 3.1 (Depth32) | SOLL |
| Perf-8, Perf-9 | — | SOLL |
| Perf-10 (Profiler + `--quality`) | Perf-5..7 (Presets steuern deren Parameter) | **MUSS** |
| 5.1 Spiel-Loop/Menüs/Settings | Perf-10 (Presets im Menü) | **MUSS** |
| 5.2 KI-Ausbau (Schwierigkeit, Klassen) | 1.3 | **MUSS** |
| 5.3 Grafik-/HUD-Polish | 3.x | SOLL |
| 5.4 TAA & Prewarm | Perf-7 | KANN |
| 5.5 Beta Gameplay (`Beta-01..07`) | 1.2, 5.1 | SOLL |
| 5.6 Beta Grafik/Immersion (`Beta-08..14`) | 3.1, 3.5, 5.3 | SOLL |
| 5.7 Beta UX/Audio/Resilienz (`Beta-15..20`) | 3.4, Perf-10, 5.1 | SOLL |

### H.5 CLI-Flag-Register (wer führt welches Flag ein)
| Flag | Status | Eingeführt in |
|---|---|---|
| `--headless`, `--validation`, `--backend`, `--weather`, `--time`, `--frames`, `--width`, `--height`, `--screenshot`, `--track`, `--car`, `--rt`, `--no-focus-pause` | existiert (`main.cpp`) | — |
| `--windowed`, `--no-vsync` | neu | Aufgabe 2.1 |
| `--msaa 1\|2\|4` | neu | Perf-5 |
| `--quality low\|balanced\|high\|ultra` | neu | Perf-10 |
| `--quick-race` | neu | Aufgabe 5.1 |

Gate-Kommandos einer Phase dürfen nur Flags verwenden, die bis einschließlich dieser Phase existieren.

---

## 0. Kritische Fakten, WebGPU-Fokus & Fallen (Vor dem ersten Edit lesen!)

> **ARCHITEKTUR-DIREKTIVE — WEBGPU FIRST:**
> Der primäre Fokus bei **allen** Änderungen (RHI, Shader, Render-Passes, Performance, Assets, Tests & Screenshots) liegt klar auf **WebGPU** (`wgpu-native` Desktop + Browser-WebGPU/WGSL-Kompatibilität):
> - **`RacerAppConfig::backend` auf `bgl::core::BackendType::WebGpu` umstellen** (`src/app/RacerApp.hpp`), da `Auto` aktuell stillschweigend Vulkan bevorzugt (`Device.cpp:66-68`).
> - **Reines Standard-WGSL (`@group(0..3)`):** Keine Vulkan-exklusiven Bindless-Arrays (`binding_array`), Push-Constants oder Subgroups im Racer-Pfad voraussetzen! Im Browser-WebGPU (`BGL_PLATFORM_WASM`) wird SPIR-V nicht unterstützt (`WebGpuResources.cpp:136`) — maßgeblich ist immer der WGSL-Quelltext + `validateScope = true` (`wgpu` Validation Clean!).
> - **Alle Gates & Screenshot-Prüfungen laufen primär gegen WebGPU (`--validation`)!**

1. **WGSL- & SPIR-V-Compiler-Kommando (immer mit `NAGA_WASM_PATH`):**
   ```bash
   NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs && \
   NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check && \
   NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs
   ```
   - `compile_racer_shaders.mjs` unterstützt **kein** `#include` — Hilfsfunktionen in Racer-WGSL immer direkt einbetten!
2. **Build & Test:** Immer `cmake --build build/Release --target ... -j8` nutzen (nie `-j` ohne Zahl). `ctest -R` ist case-sensitiv (`RacerSmoke|TrackSpline|ArcadeCar|RaceSession|AiRivals|GhostRecorder|Airborne|H5Features`).
3. **Engine-Vertex-Fakt (`common/uniforms.wgsl` & `pbr.wgsl`):**
   - `VertexInput` besitzt **kein `COLOR_0`-Attribut**! Umgebungs-/Spaltmaß-AO darf daher **nicht** in Vertex-Colors gebacken werden, sondern **ausschließlich** in `*_occ.png` über `occlusionTexture` (`glTF Settings -> Occlusion`, von `pbr.wgsl:800` über `flags & 16u` nativ unterstützt).
4. **Alpha-Schatten bereits aktiv (`shadow.wgsl:62-74`):**
   - `shadow.wgsl` prüft bei `matUbo.alphaMode == 1u` (`MASK`) bereits `baseColorTexture.a < matUbo.alphaCutoff` und animiert Wind über `applyFoliageWind`. Alpha-Blattkarten (`alphaMode = MASK`) werfen also automatisch echte Blattschatten statt Rechteckblöcke!
5. **Sichtbarkeit & Pfade:** `SceneNode::visible` wird in `PipelineRender.cpp` auf dem Blatt-Mesh-Node geprüft (`SetSubtreeVisible`). `PunctualLight` bezieht Position/Richtung nur über `SceneNode::lightIndex`.
6. **Bestehende Test-Verträge wahren:** `tests/test_arcade_car.cpp`, `tests/test_airborne.cpp`, `tests/test_h5_features.cpp`, `tests/test_ai_rivals.cpp` prüfen `DriftInitiation`, `ActiveDrift`, `DriftExitBoost`, `DriftSwitch`, `WallSlide`, `isAirborne`, `isReversing`, `EvaluateTrackPuddleMask` und `SimEventType`-Events. Diese Schnittstellen bleiben 100 % erhalten!

---

## Phase 1 — Realistische Simcade-Fahrphysik (`racer_sim` + `data/cars/*.json`)

> **Ziel:** Ersetzt die geskriptete `targetTurnRate`/`ExpSmooth(betaRad)`-Steuerung in `ArcadeCar.cpp` durch echte Kräftephysik (4-Rad-Normallasten, Längs-/Quer-Lasttransfer, Pacejka-Schräglauf, Kamm'scher Reibungskreis, RPM-Drehmomentkurve, Luftwiderstand, Kurven-Banking-Kraft, asymmetrische Pfützen & Impuls-Kollisionen), ohne die Arcade-Drift-Steuerbarkeit und Test-Contracts zu brechen.

### Aufgabe 1.1 — Erweiterte Fahrzeugparameter (`RacerTypes.hpp`, `ConfigLoader.cpp`, `data/cars/*.json`)

1. **In [`src/sim/RacerTypes.hpp`](src/sim/RacerTypes.hpp#L115-L128) `CarPhysicsConfig` um folgende Felder mit exakt diesen Defaults ergänzen** *(damit Unit-Tests mit `CarConfig{}` ohne JSON sofort funktionieren)*:
   ```cpp
   float massKg{1420.0f};
   float yawInertiaKgM2{2550.0f};
   float wheelbaseM{2.64f};
   float trackWidthM{1.66f};
   float cgHeightM{0.46f};
   float frontWeightBias{0.52f};       // 0.53 coupe, 0.50 apex_s, 0.44 phantom_r
   float dragAreaCdA{0.68f};           // Cd * FrontalArea (m^2)
   float downforceAreaClA{0.45f};      // Cl * FrontalArea (m^2)
   float peakEngineTorqueNm{455.0f};
   std::array<float, 6> gearRatios{3.45f, 2.28f, 1.66f, 1.28f, 1.04f, 0.86f};
   float finalDriveRatio{3.73f};
   float tireGripMu{1.12f};
   float corneringStiffnessNPerRad{76000.0f};
   float brakeBiasFront{0.62f};
   ```
2. **In [`src/sim/RacerTypes.hpp`](src/sim/RacerTypes.hpp#L198-L252) `ArcadeCarState` ergänzen:**
   ```cpp
   float yawRateRadSec{0.0f};
   float vForwardMs{0.0f};
   float vLateralMs{0.0f};
   float lateralG{0.0f};
   float longitudinalG{0.0f};
   float gearShiftCutTimer{0.0f};
   std::array<float, 4> wheelLoadN{3500.0f, 3500.0f, 3500.0f, 3500.0f}; // FL, FR, RL, RR
   std::array<float, 4> wheelSlipRatio{0.0f, 0.0f, 0.0f, 0.0f};
   ```
3. **In [`src/sim/ConfigLoader.cpp`](src/sim/ConfigLoader.cpp) & [`RacerApp::SaveCarConfigToDisk`](src/app/RacerApp.cpp#L552-L611):**
   - Im `physics`-JSON-Block von `ConfigLoader.cpp` alle neuen Felder optional per `p.value("massKg", out.physics.massKg)` (und `ReadFloatArray(p, "gearRatios", out.physics.gearRatios)`) einlesen; in `ValidateCarConfig` Wertebereiche prüfen (`massKg > 100`, `yawInertiaKgM2 > 100`, `wheelbaseM > 0.5`, `trackWidthM > 0.5`, `frontWeightBias ∈ (0.2, 0.8)`, `tireGripMu > 0.2`, alle `gearRatios > 0.1`).
   - **Kritisch (`F4`-Live-Tuning-Save):** In `RacerApp::SaveCarConfigToDisk` alle 14 neuen `CarPhysicsConfig`-Felder ebenfalls in JSON mitschreiben, sonst löscht `"Save coupe.json"` beim Klicken die Phase-1-Physikparameter!
4. **In den 3 Fahrzeug-JSONs konkrete realistische Profile eintragen:**
   - [`data/cars/coupe.json`](data/cars/coupe.json): `massKg: 1460`, `yawInertiaKgM2: 2620`, `frontWeightBias: 0.53`, `dragAreaCdA: 0.68`, `downforceAreaClA: 0.42`, `peakEngineTorqueNm: 455`, `tireGripMu: 1.12`.
   - [`data/cars/apex_s.json`](data/cars/apex_s.json): `massKg: 1320`, `yawInertiaKgM2: 2350`, `frontWeightBias: 0.50`, `dragAreaCdA: 0.72`, `downforceAreaClA: 0.55`, `peakEngineTorqueNm: 495`, `tireGripMu: 1.07` (leichter Drift-Bias), kürzere `gearRatios: [3.62, 2.42, 1.76, 1.35, 1.09, 0.90]`.
   - [`data/cars/phantom_r.json`](data/cars/phantom_r.json): `massKg: 1240`, `yawInertiaKgM2: 2240`, `frontWeightBias: 0.44` (Mittelmotor!), `dragAreaCdA: 0.60`, `downforceAreaClA: 1.20` (starker Highspeed-Abtrieb!), `peakEngineTorqueNm: 625`, `tireGripMu: 1.22`, längere `gearRatios: [3.15, 2.12, 1.56, 1.21, 0.98, 0.81]`.

### Aufgabe 1.2 — 4-Rad-Lasttransfer, Pacejka-Reifenmodell & Impuls-Kollision (`ArcadeCar.hpp/.cpp`, `RaceWorld.cpp`)

Implementiere in [`src/sim/ArcadeCar.cpp`](src/sim/ArcadeCar.cpp) folgenden klaren 120-Hz-Physik-Schritt (exakte Reihenfolge):

1. **Private Member in [`src/sim/ArcadeCar.hpp`](src/sim/ArcadeCar.hpp) ergänzen:**
   - `float yawRate_{0.0f};`, `float vForward_{0.0f};`, `float vLateral_{0.0f};`
   - `float filteredAx_{0.0f};`, `float filteredAy_{0.0f};` *(20-ms-Tiefpass `rate = 45.0f` nur für Lasttransfer gegen numerisches Schwingen bei 120 Hz)*
   - `float shiftCutTimer_{0.0f};` *(0.075 s Zugkraftunterbrechung bei Hochschalten)*
   - `float shiftPitchKick_{0.0f};`
   - In `Reset(...)` und `ResetToCenterline(...)` alle sauber zurücksetzen (`vForward_ = resetSpeedKmh / 3.6f`, `vLateral_ = 0`, `yawRate_ = 0`, `filteredAx_ = 0`, `filteredAy_ = 0`).

2. **Schritt A — Dynamische Radlasten `Fz[0..3]` (in N):**
   ```cpp
   const float m{config_.physics.massKg};
   const float g{9.81f};
   const float vF{std::max(vForward_, 0.0f)};
   const float aeroDown{0.5f * 1.225f * config_.physics.downforceAreaClA * vF * vF};
   const float bankCos{state_.isAirborne ? 0.0f : std::clamp(curSample.up.y, 0.55f, 1.0f)};
   const float fzTotal{m * g * bankCos + aeroDown};

   const float dFzLong{m * filteredAx_ * (config_.physics.cgHeightM / config_.physics.wheelbaseM)};
   const float dFzLat{m * filteredAy_ * (config_.physics.cgHeightM / config_.physics.trackWidthM)};
   const float fzFrontAxle{std::max(400.0f, fzTotal * config_.physics.frontWeightBias + aeroDown * 0.38f - dFzLong)};
   const float fzRearAxle {std::max(400.0f, fzTotal * (1.0f - config_.physics.frontWeightBias) + aeroDown * 0.62f + dFzLong)};

   // 54% vordere / 46% hintere Wanksteifigkeits-Verteilung (+ = Kurve nach rechts -> mehr Last links!)
   const float dFzLatF{dFzLat * 0.54f};
   const float dFzLatR{dFzLat * 0.46f};
   state_.wheelLoadN[0] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzFrontAxle + dFzLatF); // FL
   state_.wheelLoadN[1] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzFrontAxle - dFzLatF); // FR
   state_.wheelLoadN[2] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzRearAxle  + dFzLatR); // RL
   state_.wheelLoadN[3] = state_.isAirborne ? 0.0f : std::max(200.0f, 0.5f * fzRearAxle  - dFzLatR); // RR
   ```
   *(Beachte: `filteredAx_ > 0` beim Beschleunigen → `fzFrontAxle` sinkt, `fzRearAxle` steigt. Beim Bremsen `filteredAx_ < 0` → `fzFrontAxle` steigt → Trail-Braking erzeugt mehr Vorderachs-Grip!)*

3. **Schritt B — Antriebskraft (Drehmomentkurve + Getriebe + Motorbremse + Luftwiderstand):**
   - Hilfsfunktion `EvaluateTorqueNm(float rpm01, float peakNm)`:
     - `rpm01 ∈ [0.15, 0.68]`: `mix(0.62f, 1.00f, smoothstep(0.15f, 0.68f, rpm01))`
     - `rpm01 ∈ (0.68, 1.00]`: `mix(1.00f, 0.86f, smoothstep(0.84f, 1.00f, rpm01))`
   - Rad-Antriebskraft:
     - `gearIdx = clamp(state_.gear - 1, 0, 5)`
     - `totalRatio = config_.physics.gearRatios[gearIdx] * config_.physics.finalDriveRatio`
     - `boostTorqueMult`: `1.0f` normal; `1.44f` bei `boostActive`/`boostPadTimer > 0`; `1.58f` bei `isOverdrive`; `+0.18f * slipstreamStrength_`.
     - Während `shiftCutTimer_ > 0.0f`: `clutchFactor = 0.18f`, sonst `1.0f`.
     - `fxEngine = (EvaluateTorqueNm(state_.rpm01, config_.physics.peakEngineTorqueNm) * totalRatio * 0.90f / wheelRadius) * effThrottle * boostTorqueMult * clutchFactor`
     - **Soft-Top-Speed-Limiter:** Sobald `speedKmh > targetTopKmh`, regelt ein glatter Begrenzer (`clamp(1.0f - (speedKmh - targetTopKmh) / 6.0f, 0.0f, 1.0f)`) `fxEngine` sauber ab, während Luftwiderstand (`0.5f * 1.225f * dragAreaCdA * vF * vF`) + Rollwiderstand (`0.015f * m * g`) die reale Endgeschwindigkeit exakt halten.
     - **Motorbremse:** Bei `effThrottle < 0.05f && !state_.isReversing`: `fxEngineBrake = -(150.0f + 460.0f * state_.rpm01) * (config_.physics.gearRatios[gearIdx] / 3.45f)`.
     - **Bremse mit ABS:** `fxBrake = -config_.physics.brakeDecelMs2 * m * brake` verteilt `0.62` vorn / `0.38` hinten, jede Achse gekappt auf `0.98f * mu * FzAxle`.

4. **Schritt C — Differenzierter Straßen-, Pfützen-, Curb- & Runoff-Grip (Links vs. Rechts):**
   - Berechne Weltpositionen von linker und rechter Spur (`posL = worldPos - right * 0.83f`, `posR = worldPos + right * 0.83f`).
   - `puddleL = EvaluateTrackPuddleMask(posL.x, posL.z, rainLevel)`, `puddleR = EvaluateTrackPuddleMask(posR.x, posR.z, rainLevel)`.
   - `idealU = 0.5f - clamp(curSample.curvature * 8.5f, -0.34f, 0.34f)`, `carU = clamp(state_.d / max(curSample.width, 1.0f) + 0.5f, 0.0f, 1.0f)`.
   - `rubberGrip = (rainLevel < 0.25f) ? (1.0f + 0.045f * exp(-pow((carU - idealU)/0.14f, 2.0f))) : (1.0f - 0.06f * exp(-pow((carU - idealU)/0.14f, 2.0f)))`.
   - `muSide[L/R] = config_.physics.tireGripMu * wetGripFactor_ * rubberGrip * (puddle > 0.38f ? 0.58f : 1.0f) * (onCurbSide ? 0.90f : 1.0f) * (inRunoff ? 0.56f : 1.0f)`.
   - **Asymmetrisches Pfützen-Giermoment:** `puddleDragL = (puddleL > 0.38f ? 1850.0f * (puddleL - 0.38f) : 0.0f)`, analog `puddleDragR`. Dadurch erzeugt eine einseitige Pfütze ein reales Moment `(puddleDragR - puddleDragL) * 0.83f` um die Hochachse!

5. **Schritt D — Nichtlineare Seitenkraft (`LateralForce`) + Kamm'scher Kreis + Simcade-Drift-Integration:**
   - **Wichtige Koordinaten-Konvention prüfen!**
     - `ForwardXZ(yaw) = (sin(yaw), 0, -cos(yaw))`, `RightXZ(yaw) = (cos(yaw), 0, sin(yaw))`.
     - Bei Rechtslenkung (`steer > 0`) steigt `yawRad` im Uhrzeigersinn (`+yawRate`). Ein positiver `yawRate` dreht die Nase nach rechts (`+RightXZ`).
     - Schräglaufwinkel:
       ```cpp
       const float lf{config_.physics.wheelbaseM * (1.0f - config_.physics.frontWeightBias)};
       const float lr{config_.physics.wheelbaseM * config_.physics.frontWeightBias};
       const float speed01{std::clamp(state_.speedKmh / std::max(config_.physics.topSpeedNormalKmh, 1.0f), 0.0f, 1.0f)};
       const float maxSteerRad{glm::mix(glm::radians(28.0f), glm::radians(11.5f), speed01)};
       // Im ActiveDrift unterstützt ein sanfter Countersteer-Assist das Halten des Driftwinkels auf Tastatur/Pad
       const float deltaF{steer * maxSteerRad};
       const float vLongSafe{std::max(std::abs(vForward_), 2.5f)};
       const float alphaF{std::atan2(vLateral_ + lf * yawRate_, vLongSafe) - deltaF};
       const float alphaR{std::atan2(vLateral_ - lr * yawRate_, vLongSafe)};
       ```
     - **Pacejka-inspirierte Kraftfunktion:**
       ```cpp
       auto evalLatForce = [](float alphaRad, float fz, float mu, float cornerStiff, float peakAlphaRad) noexcept -> float {
           const float fyMax{mu * fz};
           const float s{alphaRad / std::max(peakAlphaRad, 0.05f)};
           // Weiche Sättigung mit leichtem Abfall nach dem Grip-Peak (B=1.55, E=-0.2)
           const float normCurve{std::sin(1.42f * std::atan(1.55f * s))};
           const float linearBlend{std::clamp(cornerStiff * std::abs(alphaRad) / std::max(fyMax, 1.0f), 0.0f, 1.2f)};
           return -fyMax * normCurve * std::clamp(0.45f + 0.55f * linearBlend, 0.35f, 1.0f);
       };
       ```
     - **Kamm'scher Reibungskreis:** Für Hinterachse gilt `fyMaxR = muRear * FzRear`, und bei Kombination mit `fxDrive + fxBrakeRear`: falls `hypot(fxR, fyR) > fyMaxR`, beide mit `fyMaxR / hypot(fxR, fyR)` skalieren (Vorderachse analog mit `fxBrakeFront`).
     - **Simcade-Drift-Brücke (hält `ArcadeCarTest` 100 % grün!):**
       - Wenn `driftState == DriftInitiation`: Heck-Grip `muRear *= 0.72f` und sanftes Einlenk-Giermoment `yawAssist = driftDir * 2400.0f * (1.0f - abs(beta)/maxBeta)` für knackigen Drift-Einstieg innerhalb `0.11 s`.
       - Wenn `driftState == ActiveDrift`: Heck-Grip `muRear *= 0.78f` + **Countersteer-Stabilisierung**, die `yawRate_` sanft Richtung Ziel-Kurvenkrümmung dämpft, wenn der Fahrer gegenlenkt (`steer * driftDir < 0`), und `betaRad = atan2(-vLateral_, vLongSafe)` sicher innerhalb `±maxAngleDeg` hält (`std::clamp` auf Querimpuls bei Überschreitung!).
     - **Banking-Querkraft & Längs-Steigung:**
       - `F_slope_long = -m * g * std::clamp(curSample.tangent.y, -0.45f, 0.45f)`
       - `F_bank_lat = -m * g * std::clamp(curSample.right.y, -0.45f, 0.45f)`
     - **Semi-Implizite Euler-Integration (120 Hz):**
       ```cpp
       const float fxTotal{fxLongFront + fxLongRear + fxAero + fxRoll + F_slope_long - puddleDragL - puddleDragR};
       const float fyTotal{fyFront + fyRear + F_bank_lat};
       const float tauYaw{lf * fyFront - lr * fyRear + (puddleDragR - puddleDragL) * 0.83f + yawAssist};

       const float axBody{fxTotal / m + vLateral_ * yawRate_};
       const float ayBody{fyTotal / m - vForward_ * yawRate_};
       vForward_ += axBody * safeDt;
       vLateral_ += ayBody * safeDt;
       yawRate_ += (tauYaw / config_.physics.yawInertiaKgM2) * safeDt;
       // Sicherheits-Klammer bei Stillstand gegen Mikrozittern unter 0.4 m/s
       if (std::abs(vForward_) < 0.4f && throttle < 0.05f && !state_.isReversing) {
           vForward_ = 0.0f;
           vLateral_ *= std::exp(-25.0f * safeDt);
           yawRate_ *= std::exp(-25.0f * safeDt);
       }
       state_.yawRad = WrapAnglePi(state_.yawRad + yawRate_ * safeDt);
       const glm::vec3 fwdW{ForwardXZ(state_.yawRad)};
       const glm::vec3 rightW{RightXZ(state_.yawRad)};
       const glm::vec3 velW{fwdW * vForward_ + rightW * vLateral_};
       state_.speedMs = std::min(glm::length(velW), (config_.physics.topSpeedBoostKmh + 44.0f) * kKmhToMs);
       state_.speedKmh = state_.speedMs * kMsToKmh;
       state_.velAngleRad = (state_.speedMs > 0.25f) ? std::atan2(velW.x, -velW.z) : state_.yawRad;
       state_.slipAngleDeg = glm::degrees(WrapAnglePi(state_.yawRad - state_.velAngleRad));
       filteredAx_ = ExpSmooth(filteredAx_, axBody, 45.0f, safeDt);
       filteredAy_ = ExpSmooth(filteredAy_, ayBody, 45.0f, safeDt);
       state_.longitudinalG = filteredAx_ / g;
       state_.lateralG = filteredAy_ / g;
       ```
       *(Prüfe explizit `Test(ArcadeCarTest, DriftFsmTransitionsSlipClampAndSwitchCombo)`: mit `steer = 0.85, throttle = 1.0, driftHeld = true, driftPressed = true` muss das Auto innerhalb `120` Ticks bei `120 Hz` in `ActiveDrift` sein, `|slipAngleDeg| <= maxAngleDeg + 0.5f` einhalten, `boostPercent > 5.0f` aufladen und beim Lösen `DriftExitBoost` + `DriftSwitch` auslösen!)*

6. **Schritt E — Impuls-Wandkollision & `RaceWorld`-Rivalen-Seitenimpuls:**
   - Statt hartem `LerpAngle(velAngleRad, tangentYaw, 0.85f)` in `ArcadeCar.cpp:893`:
     - Berechne Normalgeschwindigkeit in die Wand `vDotN = glm::dot(velW, proj.sample.right * wallSign)`.
     - Falls `vDotN > 0.0f`: reflektiere Normalanteil mit Elastizität `e = 0.24f`, dämpfe Tangentialgeschwindigkeit um `1.0f - 0.18f * (vDotN / max(speedMs, 1.0f))`, projiziere zurück in `(vForward_, vLateral_)` und drehe `yawRate_` sanft Richtung Wand-Tangente (`yawRate_ += WrapAnglePi(tangentYaw - state_.yawRad) * 2.5f`).
   - In [`src/sim/RaceWorld.cpp`](src/sim/RaceWorld.cpp#L47-L56): Ergänze `ArcadeCar::ApplyLateralImpulse(float deltaVLatMs, float yawKickRadSec)` und rufe sie in `ResolveCarPairCollision` bei Seitenremplern zusätzlich zu `ApplyExternalBump` auf.

### Aufgabe 1.3 — KI-Basis-Kurvenbremsen (`AiRivalController.cpp`) *(Pflicht, sonst crasht die KI mit der neuen Physik)*

> **Grund:** [`AiRivalController::Step`](src/sim/AiRivalController.cpp#L99) setzt aktuell konstant `input.throttle = 1.0f`. Mit echter Reifenphysik (Aufgabe 1.2) fliegen die Rivalen sonst in jeder engen Kurve ab und `AiRivalsTest` kann rot werden.

1. Werte Krümmung an `s + {18, 48, 85} m` aus (`track.EvaluateAtS(track.WrapS(...)).curvature`) und berechne je Punkt `vMax = sqrt(muEff * 9.81f / max(|curv|, 1e-4f))` mit `muEff = rivalCfg.physics.tireGripMu * wetGripFactor * 0.92f`.
2. Bremsweg-Check: `vReq = sqrt(vMax² + 2 * decel * dist)` mit `decel = 0.85f * muEff * 9.81f`; ist `speedMs > vReq` für einen der Punkte → `input.throttle = 0.0f`, `input.brake = clamp((speedMs - vReq) / 6.0f, 0.25f, 1.0f)`; sonst Gas wie bisher.
3. Rubberbanding (bestehende Logik) bleibt, darf aber den Brems-Befehl **nicht** überschreiben.
4. Schwierigkeitsgrade, echte Fahrzeugklassen und Abwehrverhalten folgen erst in Aufgabe 5.2.

- **Gate Phase 1:**
  - Ergänze 4 Unit-Tests (`tests/test_arcade_car.cpp` bzw. `tests/test_ai_rivals.cpp`):
    1. `WeightTransferShiftsFrontAndRearLoads` (Vollgas erhöht `wheelLoadN[2..3]`, Vollbremsung erhöht `wheelLoadN[0..1]`).
    2. `BankedCornerGeneratesHigherSustainedSpeed` (`bankDeg = 12°` erlaubt engere/schnellere Kurve ohne Abflug).
    3. `PowertrainReachesTopSpeedEquilibriumWithoutNaN`.
    4. `AiRivalsBrakeBeforeTightCornersWithoutWallHardImpact` (3 Runden auf `coral_coast`, kein `WallHardImpact`-Event eines Rivalen).
  ```bash
  cmake --build build/Release --target racer_sim_tests -j8 && ./build/Release/racer_sim_tests
  ```
  Ergebnis: **100 % PASSED (0 FAILED)** inkl. `AirborneTest` und `ArcadeCarTest`!

---

## Phase 2 — Butterweiche Steuerung, Animationen, Fullscreen/ESC, Kamera & GPU Frame-Pacing *(Wichtigster Punkt!)*

> **Ziel:** Jede einzelne Bewegung im Spiel (Lenken, Gas, Federung, Räder, Lenkrad, Wischer, Rivalen, Ghost, Skidmarks, Kamera, Partikel und Swapchain-Ausgabe) wird auf einen **einzigen, lückenlos synchronisierten Sub-Frame-Zeitpunkt** gebracht und von jedem GPU-Stall befreit. Außerdem startet die App immer im nativen Borderless Fullscreen und ist mit `ESC` sofort beendbar.

### Aufgabe 2.1 — WebGPU-Default, Immer im Fullscreen starten & mit `ESC` beendbar (`RacerApp.hpp/.cpp`, `EngineCore.hpp/.cpp`, `main.cpp`, `InputRouter.hpp/.cpp`, `RacerHud.cpp`, `controls.json`)

0. **WebGPU als Standard-Backend in `3d_racer` setzen ([`src/app/RacerApp.hpp`](src/app/RacerApp.hpp#L41)):**
   - Ändere `bgl::core::BackendType backend{bgl::core::BackendType::Auto};` zu **`bgl::core::BackendType backend{bgl::core::BackendType::WebGpu};`** (`--backend vulkan` / `--backend auto` bleibt in `main.cpp` als Override erhalten).
   - Prüfe [`engine/src/engine/EngineCore.cpp`](../../engine/src/engine/EngineCore.cpp#L50-L53): `SDL_WINDOW_VULKAN` wird bei `WebGpu` korrekt weggelassen, sodass `WebGpuBackend` das native X11/Wayland-Surface sauber übernimmt.
1. **`EngineCoreConfig::fullscreen` & `vsync` in [`engine/src/engine/EngineCore.hpp`](../../engine/src/engine/EngineCore.hpp#L38-L46) und [`Context.hpp/.cpp`](../../engine/src/gpu/Context.cpp#L168-L176):**
   - Füge `bool fullscreen{false};` und `bool vsync{true};` zu `EngineCoreConfig` hinzu und reiche `config.vsync` an `rhi::DeviceConfig::vsync` weiter (`WebGpuBackend::SelectPresentMode` wählt bei `vsync=false` automatisch `WGPUPresentMode_Mailbox` / `Immediate` für minimale Latenz auf 120/144/240-Hz-Monitoren!).
2. **Fullscreen-Fenstererzeugung + echte Drawable-Auflösung in [`engine/src/engine/EngineCore.cpp`](../../engine/src/engine/EngineCore.cpp#L49-L78):**
   - Falls `config.fullscreen && !config.headless`:
     - Setze `winFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;` (Borderless Fullscreen — sofortiges Alt-Tab, kein Monitor-Moduswechsel-Flackern).
     - Direkt nach erfolgreichem `SDL_CreateWindow(...)` frage echte Backbuffer-Größe ab:
       ```cpp
       int drawW{static_cast<int>(width)};
       int drawH{static_cast<int>(height)};
       SDL_GetWindowSize(window, &drawW, &drawH);
       ```
       Nutze bei `SDL_WINDOW_VULKAN` `SDL_Vulkan_GetDrawableSize(window, &drawW, &drawH)`, sonst `SDL_GetWindowSizeInPixels` / `SDL_GetWindowSize` (wichtig für **WebGPU** unter HiDPI/Wayland!) und setze `cfg.width = static_cast<uint32_t>(std::max(1, drawW))`, `cfg.height = static_cast<uint32_t>(std::max(1, drawH))`, bevor `gpuContext_.Initialize(cfg)` aufgerufen wird!
3. **`RacerApp` Fullscreen-Default & `--windowed` / `--no-vsync` Flags:**
   - In [`src/app/RacerApp.hpp`](src/app/RacerApp.hpp#L38-L52): `bool fullscreen{true}; bool vsync{true};` setzen; in `RacerApp::Initialize` `coreCfg.fullscreen = config.fullscreen; coreCfg.vsync = config.vsync;` durchreichen.
   - In [`src/app/main.cpp`](src/app/main.cpp#L20-L76): `--windowed` (`cfg.fullscreen = false;`) und `--no-vsync` (`cfg.vsync = false;`) ergänzen.
   - In [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L640-L648): Reagiere neben `SDL_WINDOWEVENT_RESIZED` auch auf `SDL_WINDOWEVENT_SIZE_CHANGED` mit `gpuContext_.Resize(...)` + `InvalidateBindGroup()`, damit `WebGpuBackend::ResizeSurface` beim Fullscreen-Toggle/Monitorwechsel sauber rekonfiguriert.
4. **`ESC` beendet immer direkt & Rennmenü auf `Tab` / `P`:**
   - In [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L651-L654): Bei `SDL_KEYDOWN` mit `ev.key.keysym.sym == SDLK_ESCAPE && ev.key.repeat == 0` **immer** `RequestClose();` aufrufen (auch wenn HUD/Menü offen ist!).
   - In [`src/app/InputRouter.hpp`](src/app/InputRouter.hpp#L25) & [`data/controls.json`](data/controls.json): `pause` von `Escape` auf `["Tab", "P"]` umlegen (und `ParseKeyName` in `InputRouter.cpp` um `"Tab"` → `bgl::Key::Tab` und `"P"` → `bgl::Key::P` erweitern!).
   - In [`src/render/RacerHud.hpp`](src/render/RacerHud.hpp#L42-L55) (`std::function<void()> onQuit{};`), [`RacerApp.cpp`](src/app/RacerApp.cpp#L212) (`.onQuit = [this]() { RequestClose(); }`) & [`RacerHud.cpp`](src/render/RacerHud.cpp#L397-L448): Titel auf `"RACE MENU [TAB / P]"`, `"Resume [Tab / P]"` und ganz unten einen klaren Button `"Quit Game [Esc]"` ergänzen.

### Aufgabe 2.2 — WebGPU-RHI-Optimierung, Frame-Pacing & Elimination aller Mid-Frame-Stalls (`WebGpuBackend.cpp`, `WebGpuResources.cpp`, `RacerApp.cpp`, `EngineCore.hpp/.cpp`, `ShadowPass.cpp`)

0. **WebGPU-RHI Stabilitäts- & Performance-Fixes (`engine/src/rhi/webgpu/`):**
   - **`R-06` Zero-Copy `WriteTexture` ([`WebGpuResources.cpp:328-350`](../../engine/src/rhi/webgpu/WebGpuResources.cpp#L328-L350)):** Entferne die unnötige zeilenweise CPU-Kopie in `std::vector<std::byte>` bei `bytesPerRow % 256 != 0` — `wgpuQueueWriteTexture` erfordert laut WebGPU-Spec **kein** 256-Byte-Alignment! Direkter Upload beschleunigt das Hochladen der `1024 px` Fahrzeug-/Umwelttexturen spürbar.
   - **`R-10` Callback-Safety ([`WebGpuBackend.cpp:314`](../../engine/src/rhi/webgpu/WebGpuBackend.cpp#L314)):** `uncapturedErrorCallbackInfo.userdata1` hält bisher rohes `health_.get()`. Halte analog zu `deviceLostCallbackInfo` einen `shared_ptr<BackendHealth>`-Wrapper bzw. lösche den Callback sauber im `Shutdown()`.
   - **`R-13` Korrekte Uniform-Alignment-Ausgabe ([`WebGpuBackend.cpp:271-278`](../../engine/src/rhi/webgpu/WebGpuBackend.cpp#L271-L278)):** Setze `caps_.minUniformBufferOffsetAlignment = 256u;` (entspricht `requiredLimits.minUniformBufferOffsetAlignment`), statt den rohen kleineren Adapterwert zurückzugeben.
   - **Browser-WebGPU / Emscripten-Vorbereitung ([`games/3d-racer/CMakeLists.txt:19`](CMakeLists.txt#L19)):** Halte alle neuen Racer-Renderer & Shader 100 % WGSL-konform (kein SPIR-V-Fallback vorausgesetzt), vermeide plattformgebundene Blocking-Aufrufe (`ReadBufferSync` auf WASM) im Render-Loop und ziehe `racer_sim` + `3d_racer`-Quellen perspektivisch sauber für Emscripten-WASM (`#if defined(BGL_PLATFORM_WASM)` Loop/PNG-Guard) vor.
   - **Lochfreie High-Poly-LODs ohne externe Libs ([`engine/src/scene/SceneMeshOps.cpp:105-142`](../../engine/src/scene/SceneMeshOps.cpp#L105-L142), `C-08`):** Ersetze das blinde Löschen kleiner Dreiecke in `DecimateTrianglesByArea` durch konsequentes Multi-Pass-`ClusterMeshWithGrid` (Grid-Auflösung schrittweise halbieren statt unverbundene Dreiecke zu löschen!) → `95k–145k`-Tri-Showcars & Alpha-Bäume behalten saubere `LOD1–LOD3` ohne Löcher und bleiben in WebGPU butterweich!
1. **Mid-Frame-`Submit(smokeEnc)` & `Submit(weatherEnc)` in [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L1098-L1115) abschaffen:**
   - In [`engine/src/engine/EngineCore.hpp`](../../engine/src/engine/EngineCore.hpp) unter `protected:` hinzufügen:
     `virtual void OnBeforeGpuSimulate(rhi::CommandEncoder& encoder, float dt) { (void)encoder; (void)dt; }`
   - In [`engine/src/engine/EngineCore.cpp`](../../engine/src/engine/EngineCore.cpp#L305) direkt neben `gpuParticles_.Simulate(...)` aufrufen:
     `OnBeforeGpuSimulate(gpuContext_.GetCommandEncoder(), lastDeltaTime_);`
   - In [`src/app/RacerApp.hpp`](src/app/RacerApp.hpp) & [`RacerApp.cpp`](src/app/RacerApp.cpp): überschreibe `OnBeforeGpuSimulate` und führe dort sowohl `gpuSmokeParticles_.Simulate(encoder, dt)` als auch `weatherParticles_.SimulateWeather(encoder, ...)` aus; **lösche** die separaten `CommandEncoder smokeEnc` / `weatherEnc` + `Submit(...)`-Blöcke in `RacerApp::Run()` komplett! (Spart pro Frame zwei synchrone Queue-Submits!)
2. **Schattenkaskaden Texel-Snapping & Safe Abort (`engine/src/gpu/ShadowPass.cpp`):**
   - Prüfe `ComputeFocusedLightMatrix` in `ShadowPass.cpp`: Runde die Lichtraum-Kamera-Origin auf ein ganzzahliges Vielfaches von `texelSizeWorld = (2.0f * radius) / 1024.0f` (`std::floor(x / texelSizeWorld) * texelSizeWorld`) → **beseitigt Schattenkanten-Flimmern bei Fahrzeugbewegung vollständig!**
   - In `ShadowPass.cpp:427`: Wenn `!perDrawBg || !instanceBuffer_.GetBuffer()`, breche sauber ab ohne die vorherige ShadowMap durch `LoadOp::Clear` zu löschen (`PP-12`).
3. **Zeitbasis-Synchronisation & Delta-Time-Stabilisierung (`RacerApp.cpp:903-1065`):**
   - **Fix `AnimateScenery` Frame-Verzug:** In `RacerApp::Run()` wird `AnimateScenery` vor `UpdateSimulation(dtFloat)` aufgerufen, sodass `elapsedTime_` noch vom *vorherigen* Frame stammt. Übergib explizit `elapsedTime_ + dtFloat` an `AnimateScenery` und `SyncVisualCars`!
   - **Sanfte `rawDt`-Spike-Glättung:** Speichere `smoothedFrameDt_`; wenn `rawDt` um `> 2.5×` vom laufenden Mittel abweicht (z. B. durch kurzen OS-Wakeup), klemme das einzelne Frame-Delta auf `min(rawDt, smoothedFrameDt_ * 1.8f)` (bis max `0.05 s`), damit kein plötzlicher Kamera-/Zeitsprung entsteht.

### Aufgabe 2.3 — Lückenlos synchrone `VisualCarState`-Interpolation (`RacerApp.cpp`, `RacerPrefabManager.cpp`, `ArcadeCar.cpp`, `GhostRecorder.cpp`)

1. **Wrap-sicheres `wheelSpinRad` in [`src/sim/ArcadeCar.cpp`](src/sim/ArcadeCar.cpp#L337-L355):**
   - Halte `state_.wheelSpinRad[i]` am Ende jedes Ticks mittels `std::fmod(..., glm::two_pi<float>())` in `[0.0f, glm::two_pi<float>())`!
   - Schreibe eine kleine Helper-Funktion `LerpAngleWrapped2Pi(float a, float b, float alpha)` (berechnet vorzeichenrichtiges kürzestes Delta `d = b - a; if (d > pi) d -= 2pi; if (d < -pi) d += 2pi; return a + d * alpha;`), damit Räder bei `alpha`-Interpolation niemals an der `2π`-Naht rückwärts zucken und auch nach 60 Minuten Spielzeit 100 % präzise rotieren.
2. **Neues Struct `VisualCarState` in [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp) (`InterpolateCarState(prev, curr, alpha)`):**
   - Interpoliere **jeden** sichtbaren Wert exakt mit demselben `alpha ∈ [0, 1]`:
     - `worldPos = glm::mix(prev.worldPos, curr.worldPos, alpha)`
     - `groundRot = glm::slerp(prev.groundRot, curr.groundRot, alpha)`
     - `yawRad`, `velAngleRad` (via `WrapAnglePi`-Interpolation!)
     - `trackGroundY`, `chassisHeaveM`, `chassisPitchRad`, `chassisRollRad`, `airPitchRad`
     - `frontSteerVisualRad`, `activeAeroPitchRad`, `brakeHeat01`, `rpm01`, `speedKmh`, `slipAngleDeg`, `slipstreamStrength`
     - `wheelOffsetY[0..3]`, `wheelSteerRad[0..3]`, `wheelCamberRad[0..3]`
     - `wheelSpinRad[0..3]` (via `LerpAngleWrapped2Pi`!)
     - `isBraking`, `boostActive`, `isOverdrive`, `isAirborne`, `driftState`, `s`, `d` aus `curr` (bzw. `s` wrap-sicher interpoliert).
3. **Verbindliche Nutzung von `visPlayer` (und `visRivals[i]`) in `RacerApp::Run()`:**
   - **Zuerst** `visPlayer` + `visRivals[i]` berechnen und `SyncVisualCars` damit aufrufen (aktualisiert alle `SceneNode::worldTransform` sofort mit `alpha`!).
   - **Danach** dasselbe `visPlayer` übergeben an:
     - `chaseCam_.Update(..., visPlayer, ...)` (**eliminiert den Sub-Frame-Judder zwischen Auto und Kamera zu 100 %!**),
     - `SkidmarkPass::EmitWheelTrail(...)` (nutzt die frisch interpolierten `carRig_.wheel*->worldTransform`!),
     - `vfx_.UpdateAndEmit(..., visPlayer, ...)`,
     - `pipelineManager_.SetShadowFocusRegion(visPlayer.worldPos + visFwd * 15.0f, 28.0f)`.
4. **Kubische `GhostRecorder`-Interpolation (`src/sim/GhostRecorder.cpp:114-140`):**
   - Ersetze in `GhostRecorder::SamplePlayback` lineare Position-Interpolation durch **Catmull-Rom-Spline-Interpolation** über `(s_{i-1}, s_i, s_{i+1}, s_{i+2})` (Clamping an den Rändern) → macht den 15-Hz-Ghost bei 120+ FPS völlig gleitend!

### Aufgabe 2.4 — Butterweiche Steuerung & Eingabe-Pipeline (`InputRouter.hpp/.cpp`)

Ersetze in [`src/app/InputRouter.cpp`](src/app/InputRouter.cpp#L155-L265) die ruckige / doppelt gelagte Eingabeverarbeitung durch:
1. **Geschwindigkeitsadaptive Tastatur-Lenkung (Single-Stage S-Kurve):**
   - Füge `void SetCurrentSpeedKmh(float speedKmh) noexcept` an `InputRouter` (vor der Substep-Schleife aus `world_.GetCarState().speedKmh` gefüttert).
   - Im Substep (`120 Hz`):
     ```cpp
     const float speed01{std::clamp(currentSpeedKmh_ / 240.0f, 0.0f, 1.0f)};
     const bool counterSteering{(rawKbTarget * kbSteerValue_) < -0.05f};
     if (std::abs(rawKbTarget) < 0.01f) {
         const float recenterRate{glm::mix(14.0f, 11.0f, speed01)};
         kbSteerValue_ *= std::exp(-recenterRate * safeDt);
         if (std::abs(kbSteerValue_) < 0.003f) kbSteerValue_ = 0.0f;
     } else {
         // Schneller präziser Initial-Bite near-zero (für ruhige Geraden-Korrekturen),
         // kontrollierter Maximalanstieg bei Highspeed, sofortiger Countersteer im Drift!
         const float baseRate{glm::mix(9.5f, 5.8f, speed01)};
         const float nearZeroBoost{(std::abs(kbSteerValue_) < 0.25f) ? 1.55f : 1.0f};
         const float rate{counterSteering ? 20.0f : (baseRate * nearZeroBoost)};
         kbSteerValue_ += (rawKbTarget - kbSteerValue_) * (1.0f - std::exp(-rate * safeDt));
     }
     ```
2. **Gamepad-Stick Anti-Bounce-Glättung:**
   - Halte `float smoothedPadSteer_{0.0f};` und filtere `padSteer_` mit `rate = 34.0f` (~30 ms kritischer Tiefpass — nimmt Stick-Zurückprellen und Sensor-Zittern komplett raus ohne fühlbaren Input-Lag!).
3. **Weiche Tastatur-Gas-/Brems-Rampe (`45 ms`):**
   - Unterscheide in `LatchFrameInputs` zwischen analogem Trigger (`padThr`, `padBrk`) und digitaler Taste (`kbThr`, `kbBrk`); rampe den digitalen Anteil in `ConsumeSubstepInput` mit `rate = 25.0f` (`kbThrottleValue_`, `kbBrakeValue_`) statt `0 → 1` Hart-Sprung!

### Aufgabe 2.5 — Seidige Mechanik-, Lenkrad- & Fahrwerks-Animationen (`gen_car.py`, `RacerPrefabManager.cpp`, `ArcadeCar.cpp`, `RacerApp.cpp`)

1. **Lenkrad-Drehachse in [`tools/assets/gen_car.py`](tools/assets/gen_car.py#L695) & [`src/render/RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L414) korrigieren:**
   - **Befund:** `sw_c` wurde in Blender um `72°` um `X` geneigt, aber `SyncCarPose` dreht um `(0, 0, 1)` → das Lenkrad taumelt schief!
   - **Fix (in `gen_car.py` UND `RacerPrefabManager.cpp` sauber lösen):**
     - In `gen_car.py`: Baue das Lenkrad-Mesh unrotiert um lokales `Z` (flach in XY) und setze `sw_obj.rotation_euler = (math.radians(72.0), 0.0, 0.0)` auf das Node-Objekt! Dann dreht `rig.driverWheelBaseRot * angleAxis(-frontSteerRad * 1.9f, {0, 0, 1})` in `RacerPrefabManager.cpp:415` exakt in der eigenen Lenkrad-Ebene!
2. **Achsphasenversetzte Fahrwerks-Compliance & Schalt-Nicken (`ArcadeCar.cpp`):**
   - **Schalt-Nick-Impuls:** Bei `GearShift` (Hochschalten) setze `shiftCutTimer_ = 0.075f` und gib `pitchSpring_.velocity += glm::radians(11.0f)` (kurzes Vor-Nicken beim Kupplungstrennen, gefolgt vom Squat beim Einkuppeln!).
   - **Vorder-/Hinterachs-Phasenversatz (`wheelSprings_[0..3]`):**
     - Bei Curbs oder Brücken-Dehnungsfugen (`curSample.isElevatedBridge`, alle `32 m`):
       ```cpp
       const float axleDelayS{config_.physics.wheelbaseM};
       const float sFront{state_.s + axleDelayS * 0.5f};
       const float sRear {state_.s - axleDelayS * 0.5f};
       ```
       Berechne die Brückenfugen-Impulse (`exp(-pow(fmod(sAxle, 32.0f), 2.0f) / 0.18f) * 0.022f`) getrennt für `sFront` (Räder `0,1`) und `sRear` (Räder `2,3`) — man sieht richtig, wie erst die Vorderachse und einen Augenblick später die Hinterachse über Fugen/Curbs federt!
   - **GT-Fahrwerks-Tuning:** `pitchSpring_` (`k=68, d=13.5`), `rollSpring_` (`k=74, d=14.0`), `heaveSpring_` (`k=145, d=19.5`), `wheelSprings_` (`k=210, d=21.0`).
3. **Weiche Scheibenwischer & fließende Tumbleweeds:**
   - In `RacerPrefabManager`: speichere `float wiperPhase_{0.0f};`, `float wiperAngle_{0.0f};` und `float prevWiperTime_{-1.0f};` pro `CarVisualRig` (leitet `dt` aus `animTimeSec` ab, damit `SyncCarPose`-Signatur stabil bleibt). Bei `isRain`: `wiperPhase_ += dt * 1.15f`; `const float cyc{0.5f - 0.5f * std::cos(wiperPhase_ * glm::two_pi<float>())};` (`smoothstep(0.05f, 0.95f, cyc)` ergibt sanftes Abbremsen am Umkehrpunkt!). Bei `!isRain`: drehe `wiperAngle_` weich per `ExpSmooth(..., 0.0f, 7.0f, dt)` in die Parkposition `0°` zurück!
   - In [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L893): Statt hartem `fmod`-Sprung der Tumbleweeds nutze eine weiche geschlossene Acht-/Ellipsenbahn mit sanftem Abbremsen/Rollen.

### Aufgabe 2.6 — Kamera mit $C^1$-stetigen `SmoothDamp`-Federn (`ChaseCamController.hpp/.cpp`)

Ersetze in [`src/app/ChaseCamController.hpp`](src/app/ChaseCamController.hpp) / [`ChaseCamController.cpp`](src/app/ChaseCamController.cpp) die 1.-Ordnung-`exp`-Filter durch **echte kritisch gedämpfte 2.-Ordnung-Federn (`SmoothDamp`)**:

```cpp
inline float SmoothDamp(float current, float target, float& currentVelocity, float smoothTime, float dt) noexcept {
    const float st{std::max(0.0001f, smoothTime)};
    const float omega{2.0f / st};
    const float x{omega * dt};
    const float expFactor{1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x)};
    const float change{current - target};
    const float temp{(currentVelocity + omega * change) * dt};
    currentVelocity = (currentVelocity - omega * temp) * expFactor;
    return target + (change + temp) * expFactor;
}
```
*(Und `SmoothDampAngle` mit `WrapAnglePi(current - target)` für `camYawRad_` und `smoothRollRad_` sowie `SmoothDampVec3` für `camPos_` und `camLookAt_`!)*

1. **Zustands-Felder in `ChaseCamController`:** `glm::vec3 camPos_{}, camPosVel_{}, camLookAt_{}, camLookVel_{}; float camYawVel_{}, rollVel_{}, fovDeg_{60.0f}, fovVel_{}, boostVel_{};`.
2. **Fließende Zielrichtung & Längsträgheit:**
   - Look-Ahead-Sample: `const auto aheadSample{track.EvaluateAtS(track.WrapS(car.s + std::clamp(car.speedMs * 0.35f, 8.0f, 24.0f)))};`
   - `desiredYaw = BlendAngles(YawFromDirXZ(aheadSample.tangent), car.velAngleRad, 0.72f)` (folgt primär dem realen Geschwindigkeitsvektor des Autos + weicher Vorausschau!).
   - **Längsträgheit (`longInertiaOffsetM`):** `std::clamp(-car.longitudinalG * 0.42f, -0.25f, 0.52f)` — beim harten Gasgeben/Boost zieht die Kamera elastisch nach hinten, beim Anbremsen schiebt sie leicht nach vorn.
   - **Weiches `SmoothMax` gegen Boden-Sprünge (`ChaseCamController.cpp:110`):**
     ```cpp
     const float minFloorY{std::max(car.trackGroundY, floorSurfaceY) + 0.85f};
     const float diff{desiredEye.y - minFloorY};
     desiredEye.y = 0.5f * (desiredEye.y + minFloorY + std::sqrt(diff * diff + 0.20f));
     ```
   - `SmoothDampVec3(camPos_, desiredEye, camPosVel_, 0.065f, safeDt)` & `SmoothDampVec3(camLookAt_, desiredTarget, camLookVel_, 0.045f, safeDt)` (bei `HoodCam`/`BumperCam` direkt `0.005f` ohne Verzögerung!).
3. **Nahtloser Countdown-Flyby-Übergang:** In den letzten `0.35 s` des Countdowns `camPos_` und `camLookAt_` mit dem Flyby-Ziel synchronisieren (`camPosVel_ = (flyEye - prevCamPos) / dt`), sodass `GO!` völlig ruckfrei in die Chase-Kamera übergeht!
4. **3-Frequenz-Trauma-Vibration:** Kombiniere `sin(p*17) * 0.5 + sin(p*29) * 0.32 + sin(p*43) * 0.18` für Impacts + subtilen `<= 3 mm` Highspeed-Vibe über `215 km/h`.

- **Gate Phase 2 (primär auf WebGPU mit Validation!):**
  ```bash
  cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j8 && \
  ./build/Release/racer_sim_tests && \
  ./build/Release/3d_racer --backend webgpu --validation --windowed --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 240 --screenshot /tmp/racer_v5_smooth_check.png
  ```

---

## Phase 3 — Realistischere Grafik, dezenter Bloom & Hochwertige High-Poly Assets / Texturen / Fahrzeuge

### Aufgabe 3.1 — Engine-Beleuchtung, Bloom-Reduktion, IBL & Shader-Realismus (`RacerApp.cpp`, `PipelineIBL.cpp`, `skybox.wgsl`, `bloom.wgsl`, `tonemap.wgsl`, `fxaa.wgsl`)

1. **Comic-PBR abschalten & Bloom runterschrauben in [`src/app/RacerApp.cpp`](src/app/RacerApp.cpp#L103-L157, #L1077):**
   - `SetStyleConfig`: **`rimLightStrength = 0.0f`**, **`shadowFillBoost = 0.0f`**.
   - **Bloom deutlich zurückfahren:**
     - `baseBloomIntensity_ = isNight ? 0.16f : 0.08f;`
     - `pp.SetBloomThreshold(1.90f);`
     - `pp.SetBloomSoftKnee(0.50f);`
     - `pp.SetBloomScatter(1.35f);`
     - `pp.SetBloomIntensity(baseBloomIntensity_);`
     - In [`RacerApp.cpp#L1077`](src/app/RacerApp.cpp#L1077): `pp.SetBloomIntensity(baseBloomIntensity_ + 0.05f * boostActive01);` (statt `+0.14f`!).
   - **Realistisches Post-Processing & Schatten:**
     - `pipelineManager_.GetShadowPass().SetCascadeSplits({16.0f, 68.0f, 320.0f}, true);`
     - `pp.SetSsaoIntensity(0.90f); pp.SetSsaoRadius(0.048f);`
     - `pp.SetSsrIntensity(isRain_ ? 0.68f : 0.22f);`
     - `pp.SetColorGradingPreset(bgl::gpu::ColorGradingPreset::None);` *(neutraler Weißpunkt statt Gelbstich, da `AgX` selbst filmisch arbeitet!)*
     - `pp.SetAutoExposureEnabled(true);` mit tageszeitabhängigen Bounds: `Day: (0.18f, 0.48f, 1.25f)`, `Sunset: (0.16f, 0.52f, 1.40f)`, `Night: (0.12f, 0.65f, 1.85f)`.
     - **Optionale echte HDRI-Ladung (`assets/hdris/`):** Wenn `assets/hdris/{day,sunset,night}.hdr` existiert, lade sie via `pipelineManager_.LoadCustomHdrEnvironment(...)` statt prozeduraler IBL!
2. **Realistische Außenwelt-IBL ([`engine/src/gpu/PipelineIBL.cpp`](../../engine/src/gpu/PipelineIBL.cpp#L62-L154)):**
   - Entferne bei `MediterraneanCourtyard` und `SunsetStudio` den künstlichen `fillColor`-Softbox-Gegenlicht-Fleck und nutze stattdessen **Rayleigh/Mie-Himmelsstreuung + Horizon-Haze + realistischen Asphalt-/Erd-Bounce (`ground = {0.14, 0.13, 0.12}`)**.
3. **WebGPU-Grafik-Engine-Upgrades (`Context.cpp`, `bloom.wgsl`, `auto_exposure.wgsl`, `tonemap.wgsl`, `fxaa.wgsl`):**
   - **`Depth32Float` + `near >= 0.35 m` (`Context.cpp:117`, `RacerApp.cpp:427,524`):** Zentralisiere `Context::GetDepthFormat()` auf `rhi::Format::Depth32Float` (Standard in Core-WebGPU) und ersetze alle hartcodierten `Format::Depth24Plus`-Stellen konsistent über `Context::GetDepthFormat()` bzw. `Depth32Float`: Engine (`Context.cpp`, `Pipeline.cpp`, `Skybox.cpp`, `GpuParticleSystem.cpp`, `SpriteRenderer.hpp`, `AabbRenderer.hpp`, `EngineCore.cpp`, `engine/src/rhi/Descriptors.hpp`), Engine-Tests (`engine/tests/test_shaders_pipeline_safety.cpp`, `engine/tests/test_golden_image.cpp`), Racer (`TrackPass.cpp`, `BeachTerrainPass.cpp`, `OceanPass.cpp`, `SkidmarkPass.cpp`) sowie Medieval (`games/medieval/src/render/{Overlay3D.cpp, TerrainPass.cpp, WaterPass.cpp}`), damit `bgl_unit_tests` und alle Targets fehlerfrei bleiben. Setze dazu an beiden Stellen (`ActivateWorld` & `ReloadTrackAssets`) `SetClipPlanes(0.35f, 2500.0f, 0.35f)` — eliminiert Fern-Z-Fighting auf `2500 m`-Bergen/Brücken und verbessert `SSR` & `GTAO` auf Distanz!
   - **`S-09` ([`bloom.wgsl`](../../engine/src/gpu/shaders/bloom.wgsl#L73-L115)):** Im `else`-Zweig von `fs_bloom_downsample` (Mip 1–4) alle Samples auf Finite + Clamp (`min(..., vec3(64.0))`) prüfen; in `fs_bloom_upsample` das Ergebnis mit `0.26` gewichten, damit die 5 additiven Mips nicht zu `5×` kumulieren!
   - **`PP-17` Flackerfreies Auto-Exposure ([`auto_exposure.wgsl`](../../engine/src/gpu/shaders/auto_exposure.wgsl#L14-L28)):** Statt nur 1 Pixel pro Thread (`64` Pixel insgesamt) pro Thread ein `4×4`-Box-Mittel (`1.024` verteilte Samples) über den Bildschirm mitteln → völlig ruhige, flackerfreie Belichtungsanpassung beim Einfahren/Ausfahren aus Tunneln!
   - **Screen-Space Contact Shadows (`tonemap.wgsl`):** Vor dem Tonemapping 6 kurze Screen-Space-Strahlen (`0.04..0.38 m` in Sonnenrichtung auf `linearDepthTex`) bei `centerZ < 45.0` auswerten → Reifen, Schweller, Gräser und Leitplankenfüße kleben förmlich ohne Shadow-Bias-Spalt auf dem Asphalt!
   - **`PP-16` ([`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl#L425-L443) & [`fxaa.wgsl`](../../engine/src/gpu/shaders/fxaa.wgsl#L130-L138)):** Wenn FXAA aktiv ist (`ubo.flags.z > 0.5` in `fxaa.wgsl`), wende 8-Bit-Triangular-Dither **nach** dem FXAA-Sampling an (und überspringe Dither/Grain in `tonemap.wgsl` wenn `PostProcessPassRender` `enableFxaa_` setzt — z. B. via `fxUbo.extraEffects.w > 0.5` Flag!), damit FXAA niemals auf Dither-Rauschen anspringt!
   - **`AgX Punchy` Kontrast ([`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl#L86-L90)):** Vor `pow(outLin, vec3(2.2))` dezente Punchy-Sättigung (`mix(vec3(dot(outLin, luma)), outLin, 1.12)`) und knackigere Schwarztöne (`pow(outLin, vec3(2.28))`), damit Farben realistisch tief wirken.
   - **Realistische Wolken ([`skybox.wgsl`](../../engine/src/gpu/shaders/skybox.wgsl#L106-L125)):** Berechne einen zweiten Noise-Tap Richtung Sonne (`cloudProj + sunVector.xz * 0.045`) für echte **Beer-Lambert-Wolken-Eigenverschattung** (dunklere Unterseiten, helle sonnenzugewandte Ränder) + sanften Horizont-Dunst.

### Aufgabe 3.2 — Photorealistischer Asphalt, Beton-/Stahl-Barrieren, Terrain & Ozean (`track.wgsl`, `TrackMeshBuilder.cpp`, `beach_terrain.wgsl`, `BiomeTerrainHeight.hpp`, `BeachTerrainPass.cpp`, `ocean.wgsl`)

1. **Track & Barrieren ([`src/render/shaders/track.wgsl`](src/render/shaders/track.wgsl) & [`TrackMeshBuilder.cpp`](src/render/TrackMeshBuilder.cpp)):**
   - **Asphalt (`surfaceId == 0`):**
     - Dunkles Anthrazit `vec3(0.072, 0.075, 0.081)` (linear) + 2-skaliges Aggregat-Korn (`fbm2D(worldPos.xz * 3.8)` + `valueNoise2D(worldPos.xz * 26.0)` mit Distanz-Fading) + unregelmäßige Längs-Teerfugen (`abs(u - 0.5) < 0.008` mit leichtem `sin`-Wobble) + Bremszonen-Gummiabrieb vor Kurven (`smoothstep(0.005, 0.014, abs(in.attrs.y))`).
     - Abgenutzte Thermoplastik-Fahrbahnmarkierungen (`paintWear` reduziert Deckung auf `0.62..0.88`, `baseRoughness = 0.52`).
   - **Verwitterter Stahlbeton statt Spielzeug-Cyan (`surfaceId == 2`, `track.wgsl:361-370`):**
     - **Lösche `cyanCol = vec3(0.06, 0.74, 0.78)` komplett!**
     - Ersetze durch natürlichen Schalungsbeton `mix(vec3(0.30, 0.31, 0.32), vec3(0.40, 0.41, 0.42), macroTone)` + dunklen Schmutz-/Spritzwassersockel unten (`u < 0.25`) + schwarze Gummi-Streifspuren (`u ∈ [0.25, 0.55]`) + 3-m-Dehnfugen.
   - **6-Punkt-W-Profil Armco-Leitplanke (`surfaceId == 3`, `TrackMeshBuilder.cpp:154-169`):**
     - Erweitere `railProf` auf ein Profil mit **2 Wellenbergen und mittlerer Sicke**:
       ```cpp
       std::vector<ProfileNode> railProf{
           {0.0f,         baseY,         0.00f, 0.78f},
           {0.09f * sign, baseY + 0.06f, 0.22f, 0.96f},
           {0.02f * sign, baseY + 0.17f, 0.50f, 0.76f},
           {0.09f * sign, baseY + 0.28f, 0.78f, 0.98f},
           {0.0f,         baseY + 0.34f, 0.92f, 0.85f},
           {0.0f,         baseY,         1.00f, 0.72f},
       };
       ```
       In `track.wgsl`: verzinkter Stahl `albedo = vec3(0.56, 0.59, 0.62) * (0.90 + 0.14 * valueNoise2D(vec2(s * 0.4, u * 6.0)))`, `metallic = 0.86`, `baseRoughness = 0.34`, vertikale Stützpfosten alle `4 m` über dunklere Fugen angedeutet!
   - **Curbs (`surfaceId == 1`):** Entsättigter verwitterter Beton (`vec3(0.54, 0.11, 0.10)` / `vec3(0.68, 0.67, 0.64)`) mit schwarzen Reifenspuren und Elementfugen alle `1.8 m`.
2. **Terrain (`BiomeTerrainHeight.hpp`, `BeachTerrainPass.cpp`, `beach_terrain.wgsl`):**
   - `BeachTerrainPass.cpp:166`: `kGridN = 448` setzen (`~1.8 m` Zellauflösung!).
   - `BiomeTerrainHeight.hpp`: Domain-Warped Erosionsrinnen (`ridgeNoise` durch `detailNoise` versetzt) für schärfere Grate.
   - `beach_terrain.wgsl`: Realistische lineare Natur-Albedos (`drySand = (0.42, 0.34, 0.23)`, `meadowA = (0.07, 0.17, 0.05)`, `meadowB = (0.14, 0.21, 0.08)`, `redRock = (0.34, 0.11, 0.06)`, `ochreRock = (0.48, 0.22, 0.10)`) + 3-Oktaven-Triplanar-Felsnormalen (`steepMask`) + grober Schotter-Randstreifen direkt neben den Track-Banden.
3. **Ozean (`src/render/shaders/ocean.wgsl`):**
   - Exakte analytische Gradienten `(dh/dx, dh/dz)` von 3 Swells + 3 Kapillarwellen-Schichten (keine Gitter-Sinus-Wellen!).
   - Tiefe Marine-Farben (`shallow = (0.045, 0.22, 0.24)`, `mid = (0.015, 0.10, 0.17)`, `deep = (0.005, 0.028, 0.078)`), gedämpftes SSS (`vec3(0.04, 0.34, 0.32) * 0.26`), Schlick-Fresnel (`0.02 + 0.98 * pow(1.0 - NdotV, 5.0)`), mit `fbm2D` aufgebrochener Brandungsschaum (keine künstlichen Parallelstreifen!) + physikalisches Sonnenspekular (ohne `* 4.2`-Übertreibung).

### Aufgabe 3.3 — Hochwertige High-Poly-Assets, Texturen & Fahrzeuge (`tex_gen.py`, `normalize_glb.py`, `gen_car.py`, `gen_*_props.py`, `fetch_real_assets.py`, `rig_external_car.py`, `validate_racer_glb.mjs`)

#### Teil 3.3.A — 1024 px PBR- & RGBA-Alpha-Texturen + Cavity-AO-Baking (`tex_gen.py` + `normalize_glb.py`)
1. **In [`tools/assets/tex_gen.py`](tools/assets/tex_gen.py):**
   - Ergänze `write_png_rgba(path, rgba_u8)` (PNG Color Type `6` RGBA, `zlib`).
   - Hebe `gen_tire`, `gen_cliff_strata`, `gen_wood_plank` auf **`1024×1024`** und füge 6 neue Textur-Generatoren hinzu:
     - **`gen_car_flake(size=1024)` (`normal`, `mr`):** Zufällige hochfrequente Metallic-Flake-Normalen (`±0.08`) + subtile Clearcoat-Orangenhaut (`freq=12`, sehr flach `±0.015`) + feines Roughness-Rauschen (`0.16..0.24`).
     - **`gen_tail_optic(size=512)` (`base`, `emissive`, `normal`):** Tiefrote Fresnel-Mikroprismen-Zellen (`base = (0.38, 0.02, 0.02)`, `emissive = (0.95, 0.06, 0.04)`).
     - **`gen_foliage_palm(size=512)` (`base` RGBA, `normal`, `mr`):** Gezeichnete gebogene Palmwedel-Mittelrippe + 34 einzelne spitze Fiederblätter mit Blattadern & Alpha-Cutout (`alpha = 0` zwischen den Fiedern!) in natürlichem Dunkel-/Olivgrün (`(0.11, 0.24, 0.07)` bis `(0.18, 0.30, 0.10)`).
     - **`gen_foliage_pine(size=512)` (`base` RGBA, `normal`, `mr`):** Verzweigte Nadelzweige mit Hunderten feinen `2–4 px` Nadelbüscheln auf transparenter RGBA-Fläche (`alpha = 0` außen) in natürlichem Tannengrün (`(0.06, 0.16, 0.06)`).
     - **`gen_foliage_broadleaf(size=512)` (`base` RGBA, `normal`, `mr`):** Überlappende gezackte Laubblätter mit sichtbaren Adern auf Alpha-Clusterkarte (für `city_tree`, `hibiscus_bush`, `fern`).
     - **`gen_concrete_weathered(size=1024)` (`base`, `normal`, `mr`, `occ`)**, **`gen_facade_glass(size=1024)` (`base`, `normal`, `mr`, `emissive`)** (Vorhangfassade mit Pfosten-Rastern, abgedunkeltem Reflexionsglas & unterschiedlich hellen Büro-Innenräumen!), **`gen_sandstone_canyon(size=1024)`** & **`gen_granite_alpine(size=1024)`**.
2. **In [`tools/assets/normalize_glb.py`](tools/assets/normalize_glb.py):**
   - **Alpha-Masking in `make_textured_pbr_mat(..., alpha_mode="OPAQUE", alpha_cutoff=0.45)`:** Wenn `alpha_mode == "MASK"`, verbinde `n_base.outputs["Alpha"] -> bsdf.inputs["Alpha"]` und setze `mat.blend_method = "CLIP"`, `mat.alpha_threshold = alpha_cutoff`.
   - **Automatisches Mesh-Cavity-AO-Baking (`generate_uv_cavity_ao` oder Vertex-Ambient-Occlusion):** Da `pbr.wgsl` `occlusionTexture` nutzt, erzeuge für Hero-Teile/Props saubere `occ`-Texturen und binde sie über `glTF Settings -> Occlusion`.

#### Teil 3.3.B — High-Poly Showcar-Fahrzeugmodelle (`tools/assets/gen_car.py`, `95k–145k` Tris LOD0)
Ersetze alle groben Box-Anbauteile in [`tools/assets/gen_car.py`](tools/assets/gen_car.py) durch **echte mehrteilige Class-A-Baugruppen** (inkl. `Car_Root`/`Chassis_Sprung`/`Wheel_Hub_*`/`Wheel_*`/`Caliper_*`/Sockets 100 % kompatibel, Budget in [`validate_racer_glb.mjs`](tools/validate_racer_glb.mjs#L116) auf `160000` Tris erhöhen):
1. **Getrennte Karosserie-Baugruppen (`Body_Mesh` + `Body_Panels` unter `Chassis_Sprung`):**
   - **Karosserie-Grundform:** Erhöhe Haupt-Loft auf `56 × 34` mit `SUBSURF` Level 2 + gezielte scharfe Kanten (`crease_edge = 0.90` auf Schulterkante, Kotflügelbördelung, Seitenschweller, Diffusor-Kante).
   - **Eingezogene Radhaus-Schalen (`Wheelhouse_Liner`):** Umschließen jeden Radkasten halbkreisförmig nach innen (`radius = 0.43 m`, Tiefe `0.36 m`, mattschwarz `roughness = 0.88`), damit beim Einlenken oder aus Tiefwinkel-Kameras kein Hohlraum entsteht!
   - **Separate Motorhaube, Türen & Heckdeckel:** Schneide bzw. forme echte `4 mm`-Spaltmaße (`Panel_Gaps_Dark`) + bündige **versenkte Türgriffe**, **Windschutzscheiben-Keramikrand (`Windshield_Frit` in Schwarz)** und **Gummi-Fensterdichtungen (`Window_Seal_Rubber`)**.
   - **3D-Lufteinlässe, Kühler & Auspuff:** Tief zurückgesetzte Front-Einlässe mit Waben-Maschengitter (`grille_mesh`), sichtbarem Aluminium-Ladeluftkühler dahinter, und **doppelwandigen, hohlen zylindrischen Auspuff-Endrohren** (`32`-Segment-Rohr mit dünner Wandstärke + geschwärztem Innenkonus — keine Box!).
   - **Skulptierte Außenspiegel:** Aerodynamischer geschwungener Spiegelfuß + tropfenförmiges Gehäuse (`SUBSURF`) + verchromtes Spiegelglas + schmale Amber-Blinker-LED.
   - **Mehrteil-3D-Leuchten:**
     - Vorne: Verchromte Parabol-Reflektortöpfe + kugelförmige Projektorlinsen + geschwungener 5500K-LED-Tagfahrlichtstreifen hinter glatter `Headlight_Lens_Glass`-Abdeckung (`transmission = 0.92`, `ior = 1.52`, `roughness = 0.02`).
     - Hinten: **`Taillight_Cyan_LED`-Node-Name aus Validator-Kompatibilität beibehalten**, aber das Material **karmesinrot (`tail_optic_*`, `#D81014`, Emissive `#FF1418`, `strength = 1.6`)** ausführen (ebenso in [`RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L401) Standlicht-Farbe von Cyan auf Karmesinrot `{0.95f, 0.08f, 0.08f}` umstellen!) + 3D-OLED-Lamellen + abgedeckte klare Rücklicht-Scheibe.
   - **Lenkrad (`Driver_Wheel_Rig`):** Mesh flach in lokaler XY-Ebene bauen (echter Torus-Lenkradkranz + 3 Speichen + Naben-Logo + Schaltwippen) und Node `Driver_Wheel_Rig` um `72°` um `X` kippen (löst Achsen-Taumeln endgültig!).
2. **High-Poly Schmiedefelgen, Reifen & Bremsen (`Wheel_*` / `Caliper_*`):**
   - **Reifen (`96 × 28` Lathe):** Gerundete Reifenschulter, Felgenschutzlippe und **zylindrische UV-Abwicklung** (`u = Profilbreite [0..1]`, `v = Umfang * 6`), sodass `tire_*` (`1024×1024`) echtes Profil und Seitenwand-Text sauber abbildet!
   - **Geschwungene CNC-Speichenfelge:** Statt `add_beveled_box`-Klötzen echte konische/geschwungene 3D-Speichenprofile (`bmesh` Loft mit verjüngtem Querschnitt + Innenbett-Stufe + 5 Radschrauben + Ventil).
   - **2-teilige Bremsscheibe (`rotor_*` `512/1024 px`) + 6-Kolben-Bremssattel (`Caliper_*`):** Gesculpteter Bogen-Sattel mit abgerundeter Brücke, Bremsbelag-Fenster und Entlüfternippel.
3. **Realistische Fahrzeug- & Rivalen-Lackierungen:**
   - `Body_Mesh` nutzt `car_flake_*` unter `Clearcoat = 1.0, Clearcoat Roughness = 0.035, Metallic = 0.45`.
   - `Glass_Mesh`: dunkles getöntes Autoglas (`#0A0F14`, `Transmission = 0.52`, `IOR = 1.52`, `Roughness = 0.02`).
   - Rivalen in [`AiRivalController.cpp`](src/sim/AiRivalController.cpp#L23-L29): *Rosso Corsa* `{0.65, 0.05, 0.05}`, *Giallo Modena* `{0.84, 0.60, 0.06}`, *Silverstone Metallic* `{0.62, 0.65, 0.69}`, *British Racing Green* `{0.05, 0.22, 0.10}`, *Midnight Sapphire* `{0.06, 0.15, 0.40}`.

#### Teil 3.3.C — Realistische Natur-, Stadt- & Strecken-Props (`gen_beach_props.py`, `gen_alpine_props.py`, `gen_canyon_props.py`, `gen_city_props.py`)
1. **Bäume mit organischem Astwerk & Alpha-Blattkarten (`alphaMode = MASK`):**
   - `palm_a/b/c.glb`: Gekrümmter `28`-Segment-Stamm (`bark_palm`) + `18–22` gebogene Wedel aus jeweils 2 gekreuzten/gewölbten 10-Segment-Blattstreifen mit `foliage_palm` (`alphaMode="MASK"`).
   - `pine_a/b/c.glb`: Verästelter Stamm (`bark_pine`) + `36–50` leicht hängende, radial geschichtete Zweig-Karten mit `foliage_pine` (`alphaMode="MASK"` — wirkt wie echte Fotogrammetrie-Nadelbäume!).
   - `city_tree.glb`, `hibiscus_bush.glb`, `fern_cluster.glb`: Organische Äste + geschichtete Alpha-Cluster mit `foliage_broadleaf` (`alphaMode="MASK"`).
2. **Voronoi-Felsen & Architektur:**
   - Alle Felsen (`cliff_*`, `rock_arch.glb`, `mesa_butte_*`, `alpine_cliff_*`) mit `subdivisions=4..5` + Multi-Frequenz-Voronoi-Bruchkanten + `sandstone_canyon` / `granite_alpine` / `cliff_strata` (`1024 px`).
   - `skyscraper_a/b/c.glb`: Tiefe 3D-Fensterpfeiler, Balkone, Dach-Klimageräte/Antennen & `facade_glass` (`1024 px`).
   - `suspension_bridge.glb`: Gitter-Versteifungsträger, echte parabolische Tragseile + dichte Hängeseile + `concrete_weathered` Pfeiler.
   - **Neue Trackside-Realismus-Props:** `delineator_post.glb` (Leitpfosten alle `36 m`), `brake_marker_board.glb` (`150m/100m/50m` Schilder vor Kurven in `coral_coast.json`, `alpine_ridge.json`, `red_rock_arch.json`, `bay_bridge_metro.json`).

#### Teil 3.3.D — Externe High-Poly CC0/CC-BY Asset- & HDRI-Brücke (`fetch_real_assets.py` + `rig_external_car.py` 2.0)
Für echte Studio-/Photogrammetrie-Drops (sobald online ausgeführt oder Dateien in `assets/raw/` abgelegt werden):
1. **Neues Tool [`tools/assets/fetch_real_assets.py`](tools/assets/fetch_real_assets.py):**
   - Lädt verifizierte CC0/CC-BY-Quellen nach `assets/raw/` und `assets/hdris/`:
     - Autos: Three.js `ferrari.glb` (CC BY 4.0), Khronos `CarConcept` (CC BY 4.0), plus Drop-In-Anleitung für `assets/raw/cars/{coupe,apex_s,phantom_r}.glb`.
     - Poly Haven API (`api.polyhaven.com`, 100 % CC0): 2K-HDRIs (`golden_bay`, `kloppenheim`, `kloofendal`, `shanghai_bund`) + 2K-Texturen/Natur-GLBs (`pine_tree_01`, `island_tree`, `boulder_01`, `fern`).
2. **Upgrade [`tools/assets/rig_external_car.py`](tools/assets/rig_external_car.py) zu v2.0:**
   - Auto-Orientierungserkennung (`+Y`/`-Z`/`+X`), Normierung auf `4.35 m` Länge + `min.y == 0`, exakte **Vertex-Bounding-Box-Mittelpunkt-Zentrierung** für alle 4 Räder (verhindert Eiern!), automatisches Anlegen von `Caliper_*`, `Brake_Glow_*`, `Suspension_Arm_*`, roten `Brakelight_Red_LED`/`Taillight_Cyan_LED`, `Headlight_LED` & 7 Sockets, Clearcoat-Lack-Upgrade, `2048 px` Textur-Cap & Auto-Aufruf von `validate_racer_glb.mjs`.

### Aufgabe 3.4 — Engine-Audio-Architektur & Realistisches Multi-Layer-Audio (`SoundEngine`, `NodeComponents`, `EngineCore`, `gen_racer_audio.py`, `RacerAudio`)

> **Ziel:** Baut [`bgl::audio::SoundEngine`](../../engine/src/audio/SoundEngine.hpp) von einem einfachen Dateilader (`ma_sound_init_from_file`, ohne Buses, ohne DSP, unter WASM komplett deaktiviert) zu einer vollwertigen **3D-Echtzeit-Audio-Engine** (Desktop + Browser-WebGPU/WASM) aus und nutzt diese für mehrschichtiges Racing-Audio.

#### Teil 3.4.A — Fehlende Audio-Features in der Engine (`SoundEngine.hpp/.cpp`, `NodeComponents.hpp`, `EngineCore.cpp`, `engine/CMakeLists.txt`)

1. **Hierarchische Mixing-Buses (`AudioBus` über `ma_sound_group`) & Sidechain-Ducking:**
   - Statt manueller Volumen-Multiplikation pro Sound (`masterVol * sfxVol` in `RacerAudio.cpp`) führt `SoundEngine` 6 feste Bus-Gruppen ein:
     ```cpp
     enum class AudioBus : uint8_t { Master = 0, Engine = 1, Sfx = 2, Ambience = 3, Music = 4, Ui = 5 };
     ```
   - API: `SetBusVolume(bus, vol)`, `SetBusMute(bus, muted)`, `FadeBusVolume(bus, targetVol, fadeSec)`, `SetBusLowPassCutoff(bus, hz)`, `SetBusHighPassCutoff(bus, hz)` sowie `SetGlobalTimeScale(scale)` (skaliert Pitch von `Engine`/`Sfx`/`Ambience` bei Slow-Mo/Replay, lässt `Ui`/`Music` unberührt).
   - **Master-Bus Soft-Limiter / Clipper (Custom `ma_node_vtable` DSP-Node):** Glättet Summensignale `> -1.5 dBFS` (`tanh`/Soft-Knee), damit Boost + Kollision + Donner + Nachbarn niemals digital clippen.
   - **Automatischer Sidechain-Ducker:** `TriggerBusDuck(AudioBus targetBus, float reductionDb, float attackSec, float holdSec, float releaseSec)` senkt z. B. `Engine`/`Music` beim `BoostIgnite` oder `Overdrive` klickfrei ab.

2. **RAM-Preload-Cache, echtes One-Shot-Instancing (`ma_sound_init_copy`) & Polyphonie-Stealing:**
   - **Aktuelles Problem (`SoundEngine.cpp:96,104`):** Jeder Play-Aufruf lädt neu von Platte (`ma_sound_init_from_file`), zerstört gleichnamige aktive Sounds (`exh_pop` bricht sich selbst ab!) und räumt erst ab `32` aktiven Sounds auf.
   - **Lösung:**
     - `PreloadSound(soundKey, filePath, decodeToRam = true)` (`MA_SOUND_FLAG_DECODE`) + `UnloadSound(soundKey)`.
     - **Typsicheres `VoiceHandle` (`uint64_t`) & Fire-and-Forget One-Shots:** `PlayOneShot2D(...)` / `PlayOneShot3D(...)` klont eine preloaded Template-Instanz via `ma_sound_init_copy` (**0 ms Disk-I/O**, beliebig viele überlappende Auspuff-Pops/Funken/Kollisionen!).
     - **`SoundEngine::Update(float dt)` + Voice Budget (`maxVoices_ = 48`):** Räumt beendete One-Shots jeden Frame auf, interpoliert Fades und verdrängt per Priorität (`Ui > Player > Gameplay > Ambience`) bei Überlast automatisch die leiseste/entfernteste Stimme.

3. **Vollständige 3D-Spatialisierung, Doppler, Cone & `EngineCore`-Synchronisation:**
   - **Listener mit `Up`-Vektor & Geschwindigkeit:** Erweitere `UpdateListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up, const glm::vec3& velocity)` mit `ma_engine_listener_set_world_up` (unverzichtbar bei Kamera-Banking/Neigung!) und `ma_engine_listener_set_velocity`.
   - **Emitter-Parameter (`AudioSpatialParams`):** `minDistance`, `maxDistance`, `rolloff`, `attenuationModel` (`Inverse`/`Linear`/`Exponential`), `dopplerFactor`, `reverbSend01`, `airAbsorption01`, sowie **Richtcharakteristik (`Cone`: `innerAngleDeg`, `outerAngleDeg`, `outerGain`)** via `ma_sound_set_cone(...)` (z. B. Auspuff nach hinten lauter als nach vorne) + `SetEmitterVelocity(handle, vel)` (`ma_sound_set_velocity`).
   - **`AudioEmitterComponent` ([`NodeComponents.hpp`](../../engine/src/scene/NodeComponents.hpp#L20)) & [`EngineCore::UpdateSimulation`](../../engine/src/engine/EngineCore.cpp#L250):** Ergänze `prevWorldPos`, `bus`, `minDistance`, `maxDistance`, `rolloff`, `dopplerFactor`; `EngineCore` speist daraus automatisch `SetEmitterVelocity(..., (pos - prevPos) / dt)` sowie in `SyncCameraAndListener()` `camera_.GetUp()` und Kamera-Geschwindigkeit!

4. **Echtzeit-DSP-Graph: Filter (`LPF`/`HPF`), Environmental Reverb (`Tunnel/Canyon`), Air-Absorption & Occlusion:**
   - **Per-Voice / Per-Bus `ma_lpf_node` + `ma_hpf_node`:** `SetVoiceLowPass(handle, hz)` & `SetVoiceHighPass(handle, hz)` für dumpfe Cockpit-/Hood-Kamera (`850 Hz` LPF), Gaswegnehmen-Muffeln und Pause-Menü.
   - **Distanz-Luftabsorption:** 3D-Stimmen mit `airAbsorption01 > 0` dämpfen Höhen automatisch über die Entfernung (`20 kHz` bei `minDist` bis `2.8 kHz` bei `maxDist`).
   - **Globaler Send-Reverb (`ma_delay_node` FDN/4-Tap-Echo-Matrix):** `SetReverbPreset(AudioReverbPreset::OpenAir | Tunnel | Bridge | Canyon | Forest)` bzw. `SetReverbParams(wet01, decaySec, preDelayMs, dampingHz)` — ersetzt den künstlichen `+22 %`-Tunnel-Pitch-Hack durch echte frühe Reflexionen + Nachhallfahne!
   - **Occlusion-Hook:** Optionaler Line-of-Sight-Callback (`SetOcclusionQuery(...)`) regelt bei verdeckten 3D-Quellen (hinter Wand/Fels) sanft Gain (`-6 dB`) und LPF (`1800 Hz`) herunter.

5. **Klickfreies Fading, Synchronisierte Loops, Streaming & Prozedurale Nodes:**
   - **Click-Free Fading:** `StopVoiceWithFade(handle, fadeOutSec)` und `FadeVoiceVolume(handle, target, fadeSec)` (`ma_sound_set_fade_in_milliseconds`) verhindern Start-/Stop-/Pause-Knackser komplett.
   - **Phase-Synced Loops (`GetVoiceCursorSec` / `SeekVoiceSec`):** Ermöglicht phasenstarres Starten/Crossfaden von Multi-Layer-Schleifen (`engine_idle/mid/high`) und Musik-Stems.
   - **Musik-Streaming (`MA_SOUND_FLAG_STREAM`):** `CrossfadeMusic(filePath, fadeSec, loop)` streamt komprimiertes Audio (OGG/FLAC/MP3/WAV) direkt über Bus `AudioBus::Music` ohne großen RAM-Bedarf.
   - **Procedural Audio Hook (`ma_data_source_vtable`):** Interface `RegisterProceduralSource(id, bus, callback)` für spätere reine Echtzeit-Synthese (z. B. stufenlose Motor-Oberschwingungen oder Windrauschen) direkt im `miniaudio`-Callback.

6. **Browser-WebGPU / WASM Audio-Freischaltung (`engine/CMakeLists.txt:105,139` & `SoundEngine.cpp:5,191`):**
   - **Kritische Lücke für das WebGPU-Ziel:** Aktuell deaktiviert `if(BGL_ENABLE_AUDIO AND NOT EMSCRIPTEN)` + `#if !defined(BGL_PLATFORM_WASM)` die gesamte `SoundEngine` im Browser vollständig!
   - **Fix:** `miniaudio` unter Emscripten über WebAudio/AudioWorklet aktivieren (`BGL_ENABLE_AUDIO` auch für `EMSCRIPTEN` bauen), `SoundEngine::UnlockOnUserGesture()` bei der ersten `SDL`-Tasten-/Maus-Eingabe aufrufen und im Browser WebAudio-kompatible Formate (`.ogg`/`.wav`) streamen.
   - **Diagnose (`AudioStats`) & Tests:** `GetStats()` (`activeVoices`, `preloadedBytes`, `peakDb`, `limiterActive`, `xruns`) für das `F11`-HUD + neue Tests in [`engine/tests/test_audio_engine.cpp`](../../engine/tests/test_audio_engine.cpp) (`BusRoutingAndDucking`, `PreloadAndOneShotPolyphony`, `DopplerAndSpatialParamsClamping`, `ReverbAndFilterStateSafety`).

#### Teil 3.4.B — Hochwertige Sound-Synthese & Racing-Layering (`gen_racer_audio.py`, `RacerAudio.hpp/.cpp`)
1. **3-Band-Crossfade-Motor:** `engine_idle.wav` (~900 RPM), `engine_mid.wav` (~3500 RPM), `engine_high.wav` (~7200 RPM) mit 4-Takt-Zündimpulsen & Auspuff-Resonanzformanten (130 Hz / 310 Hz) auf `AudioBus::Engine` statt einzelnem Sinus-Sweep + `transmission_whine.wav` (Getriebeheulen).
2. **Untergrund-Abrollgeräusche & mechanische SFX:** `road_roll_dry.wav`, `road_roll_wet.wav`, `gravel_roll.wav`, `gear_shift_clunk.wav` (passend zum `0.075 s` Schalt-Cut!), Klick-freies `Sidechain`-Ducking bei Boost/Schalten, echtes Tunnel-Reverb über `SetReverbPreset(bgl::audio::AudioReverbPreset::Tunnel)`, Kamera-LPF in Cockpit/Hood-Ansicht sowie kontinuierlich getrackte 3D-Motoren (`SetEmitterPosition` + `SetEmitterVelocity` mit Doppler & Cone!) der 2 nächsten KI-Rivalen und 3D-Wasserfall-Rauschen! Dazu `RacerAudio::Update(...)` um `bool inCockpitOrHood`, `listenerUp`, `listenerVel` und `rivalVelocities` ergänzen.

### Aufgabe 3.5 — Realistische GPU-Partikeleffekte 2.0 (`GpuParticleSystem.hpp/.cpp`, `particles_sim.wgsl`, `particles_render.wgsl`, `weather_sim.wgsl`, `RacerVfx.cpp`)

> **Ziel:** Verwandelt die aktuellen matten Mathe-Kreise & blauen Neon-Perlenketten in physikalisch motivierte, beleuchtete, mit dem Fahrtwind interagierende Partikeleffekte (volumetrischer Reifenrauch mit FBM-Erosion & Sonnenschattierung, Schwarzkörper-Funken mit Bodenabprall, zweistufige Regen-Gischt-Fahnen hinter dem Heckdiffusor, realistische Backfire-Stichflammen & Schotter-/Pulverschnee-Aufwirbelung) — bei **geringerer GPU-Last dank `DrawIndirect`**.

1. **`GpuParticle` auf 80 Bytes erweitern (`GpuParticleSystem.hpp`, `particles_sim.wgsl`, `particles_render.wgsl`, `weather_sim.wgsl`):**
   - Ersetze das starre 64-Byte-Struct durch `5 × vec4<f32>` (`80 Bytes`, `static_assert(sizeof(GpuParticle) == 80)`):
     ```cpp
     struct alignas(16) GpuParticle {
         glm::vec4 posSize{0.0f, 0.0f, 0.0f, 0.25f}; // xyz = world pos, w = startSize (m)
         glm::vec4 velLife{0.0f, 0.0f, 0.0f, 0.0f};  // xyz = velocity, w = remaining life (s)
         glm::vec4 color{1.0f};                      // rgba HDR linear (Basis-/Albedofarbe oder Peak-Glow)
         glm::vec4 params{1.0f, 1.0f, 0.2f, 0.0f};   // x = maxLife, y = gravityScale, z = drag, w = floorY
         glm::vec4 misc{0.0f, 0.0f, 0.0f, 0.5f};     // x = typeId (0=Smoke/Dust, 1=Spark, 2=Mist/Spray, 3=Flame, 4=Debris/Leaf),
                                                     // y = rotRad, z = angularVelRadSec, w = growthOrHeatParam
     };
     ```
   - **SimUniforms erweitern (`GpuParticleSystem.hpp`):**
     - `glm::vec4 simParams{dt, maxCount, timeSec, 0};`
     - `glm::vec4 carWakePosRadius{carPos, 2.8f};` *(für realistische Wirbelschleppen-Verdrängung!)*
     - `glm::vec4 carWakeVelSpeed{carVel, speedMs};`
     - `RenderUniforms`: `sunDirIntensity` (`vec4`), `sunColor` (`vec4`), `ambientSkyColor` (`vec4`), `headlightPosDir` (`vec4` für beleuchteten Nacht-Rauch!).
   - **`particles_sim.wgsl` Upgrades:**
     - **Rotation & Expansion:** `rotRad += angularVel * dt`; bei `typeId == 0u` (Smoke) steigt Partikelradius glatt mit Alter (`growthParam`) und verliert langsam Auftrieb durch Luftmischung.
     - **Schwarzkörper-Abkühlung (`typeId == 1u` Spark):** Beim Bodenkontakt (`pos.y <= floorY`) asymmetrische Streuung (Hash aus `idx + timeSec`) auf `vel.xz` (`±28 %` Richtungssprung) statt spiegelglattem Abprall + doppelte Reibungsbremse!
     - **Fahrtwind-Verdrängung (Car Wake Turbulence):** Wenn `dist(pos, carPos) < 4.5 m` (für Rauch, Staub, Mist, Laub `typeId ∈ {0, 2, 4}`), füge radialen Outwash (`normalize(pos.xz - carPos.xz) * 6.5`) + Wirbelschleppen-Sog hinter das Auto (`-carVel * 0.18 * wakeWeight`) hinzu → Nebel, Staub und Laub stieben sichtbar um das vorbeirasende Auto herum!
     - **Lebend-Kompaktierung:** **Nicht hier umsetzen** — erfolgt in `Perf-4` (`aliveIndices[]` + `DrawIndirectArgs`). In Aufgabe 3.5 bleibt `pass.Draw(6u, maxParticles_, 0u, 0u)` bestehen; nur Struct-Layout, Simulation und Shading ändern sich.

2. **Realistisches Partikel-Shading in `particles_render.wgsl` (pro `typeId` differenziert):**
   - **2D-Rotationsmatrix pro Billboard:** Drehe lokale UV-Koordinaten um `rotRad` (`mat2x2(cosR, -sinR, sinR, cosR)`), bevor Noise/Textur gesampelt wird → kein synchrones Starren von Rauchwolken!
   - **`typeId == 0` (Volumetrischer Rauch, Bremsstaub, Schotterstaub, Wasserfall-Nebel):**
     - **Multi-Oktaven-FBM + Wisp-Erosion:** Ersetze den einfachen `sin*cos` durch einen 3-Oktaven rotierten Value-FBM im Polar-/Quad-Raum (`fbmSmoke(uvRot * 2.4 + seedOffset)`), der den Partikelrand zum Lebensende hin organisch auflöst (`alpha *= smoothstep(erosionThresh, erosionThresh + 0.35, density)`).
     - **Sphärische Pseudo-Normalen-Beleuchtung:** Berechne pro Pixel auf der Billboardsphäre eine weiche Normale `N_puff = normalize(vec3(relRot.x, -relRot.y, sqrt(max(0.0, 1.0 - dot(relRot, relRot)))))`, transformiere sie grob mit `camRight/camUp/camFwd` und werte **`0.35 + 0.65 * max(dot(N_world, sunDir), 0.0)`** (Halb-Lambert / Forward-Scattering-Phase `Heney-Greenstein g=0.45`!) + `ambientSkyColor` + **rotes Rücklicht-/weißes Scheinwerfer-Streulicht bei Nacht** aus! Dadurch sind Rauchwolken tagsüber sonnenplastisch und nachts realistisch schattiert statt selbstleuchtend weiß!
     - **Größenwachstum:** `scale = posSize.w * mix(0.60, 1.0 + growthParam * 1.9, ageT)`.
   - **`typeId == 1` (Schwarzkörper-Funken):**
     - Geschwindigkeitsgestreckt (`stretch = clamp(1.0 + speed * 0.24, 1.0, 5.5)`), schmale Nadel (`narrow = 0.14`).
     - Temperaturgesteuerter Farbverlauf entlang `lifeRatio`:
       `tTemp = lifeRatio;` → `6200K` Weißgelb (`vec3(5.5, 4.2, 2.4)`) über `2600K` Glut-Orange (`vec3(4.2, 1.3, 0.18)`) bis `1200K` Tiefrot (`vec3(1.5, 0.18, 0.04)`).
   - **`typeId == 2` (Regen-Gischt-Fahne & Spritzwasser):**
     - Bei großer Partikelgröße (`mist`) weiche, geschwindigkeitsgedehnte Wolke mit starker Sonnen-/Scheinwerfer-Vorwärtsstreuung (`(V·L)` Phase); bei kleinen Tropfen (`droplets`) scharfer Kern + Fresnel-Glanzkante (`alpha * 0.45`).
   - **`typeId == 3` (Auspuff-Backfire & Mach-Disk-Nachbrenner):**
     - Zylindrische Flammkegel-Maske entlang `dir2` (breit am Auspuff, spitz zulaufend) + hochfrequentes Flackern (`hash(time * 42.0)`) + 2 pulsierende Schockknoten (`sin(uv.x * 18.0)`).
   - **`typeId == 4` (Schottersteine / Laub / Grasbüschel):**
     - Harte, leicht gekerbte Alpha-Silhouette (Blatt- oder Kieselform ohne verwaschenen Schein) + feste Rotation + Erd-Schwerkraft `1.4 g`.

3. **Neue realistische Fahrzeug- & Umwelt-Emitter in [`RacerVfx.cpp`](src/render/RacerVfx.cpp):**
   - **Schotter-/Runoff-Untergrund-Erkennung:** Wenn `!car.isAirborne && abs(car.d) > trackWidth * 0.48f` (auf Curb/Bankett/Runoff): emittiere erdfarbene/sandige Staubwolken (`typeId = 0`) + herumfliegende Schotter-/Erdpartikel (`typeId = 4`, dunkelbraun/grau) hinter den angetriebenen Rädern!
   - **Reifen-Schlupf-gesteuerter Rauch (`wheelSlipRatio` + `wheelLoadN`):** Nutze die neuen Phase-1-Daten! Rauchstärke pro Rad hängt direkt ab von `wheelLoadN[i]` und Schräglauf — das kurvenäußere stärker belastete Hinterrad raucht deutlich dichter als das entlastete kurveninnere Rad!
   - **Bremshitze & Carbon-Bremsfunken:** Wenn `car.isBraking && car.speedKmh > 175.0f` (`brakeHeat > 0.65`), emittiere an `wheelFL/FR` dunklen Bremsstaub + einzelne feine orange Bremsfunken!
   - **Realistischer Regen-Diffusor-Nebel (`Mist Wake`):** Bei `isRain && speedKmh > 50`: hinter dem Heckdiffusor (`exhL..exhR`) 2–3× breitere, sanft geschichtete `typeId=2` Sprühnebel-Wolken (`posSize.w = 0.75..1.25 m`, `alpha = 0.14..0.24`, beleuchtet!) zusätzlich zu den scharfen Rad-Spritzern!
   - **Auspuff-Backfire statt Perlenschnur:** Kompakter, kurzlebiger (`0.06..0.09 s`) orange-blauer Stichflammenstoß am Auspuff bei `GearShift`/`ThrottleLiftPop`, schlanker gebündelter Nachbrenner bei Boost (`typeId = 3`).
   - **Herumwirbelnde Blätter/Schneeflocken:** Am Straßenrand in `Alpine` feiner aufwirbelnder Pulverschnee (`typeId = 0/4`), in `Beach`/`City` vereinzelte Blätter/Blüten (`typeId = 4`), die durch `carWake` sichtbar hochgewirbelt werden!

- **Gate Phase 3:**
  ```bash
  python3 games/3d-racer/tools/assets/gen_racer_audio.py && \
  python3 -c "import sys; sys.path.append('games/3d-racer/tools/assets'); import tex_gen; tex_gen.generate_all()" && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_car.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_beach_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_alpine_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_canyon_props.py && \
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/gen_city_props.py && \
  node games/3d-racer/tools/validate_racer_glb.mjs games/3d-racer/assets/models/*/*.glb && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check && \
  cmake --build build/Release --target 3d_racer bgl_unit_tests -j8 && \
  ./build/Release/bgl_unit_tests
  ```

---

## Phase 4 — Engine-Performance-Blueprint: Bottleneck-Analyse & WebGPU-Optimierungsplan (`Perf-1` bis `Perf-10`)

> **Ziel:** Tiefgreifende Beseitigung aller identifizierten CPU-, RHI-, Shader-, Memory-, Fillrate- und Pass-Bottlenecks in `engine/` und `games/3d-racer/` mit Fokus auf **konstant hohe Framerates (120–144+ FPS nativ WebGPU, 60 FPS WebGPU WASM) ohne Frame-Time-Spikes**.

### 4.1 Audit: Alle 15 konkret nachgewiesenen Engine- & Racer-Bottlenecks (`B1`–`B15`)

| ID | Nachgewiesener Bottleneck (Datei & exakte Ursache) | Auswirkung auf CPU / GPU / RAM | Ziel-Einsparung durch `Perf-*` |
|---|---|---|---|
| **B1** | **Pro-Textur `Submit()`-Sturm beim Szenenladen** (`PipelineEffects.cpp:25-93`, `PipelineScene.cpp:475`): Jede einzelne RGBA8-Textur öffnet über `EncodeGpuMipChain` einen eigenen `CommandEncoder`, erzeugt `3*(mips-1)` transiente `TextureView`/`BindGroup`-Objekte und ruft separat `device_->Submit()` auf! | Hunderte RHI-Handles + 50–100 Queue-Submits beim Laden; lange Laderuckler beim Track-Wechsel | `Perf-1`: **1 einzelner Batch-`CommandEncoder`** + `2*(mips-1)` Views total → **> 85 % weniger Load-Stall** |
| **B2** | **Synchrones Validation-Blocking auf jedem `CreateBindGroup`** (`WebGpuPipelines.cpp:178-186`): Wenn `enableValidation == true`, ruft *jedes* `CreateBindGroup` `PopValidationScopeBlocking` mit `wgpuDevicePoll(..., WGPU_TRUE)` auf! | Hartes CPU-GPU Pipeline-Flushing beim Erzeugen von Material-/Transient-BindGroups | `Perf-1`: Runtime-Scope-Pop nur beim Shader-/Init-Check (`config.strictBindGroupValidation`), null Sync-Polls im Spielbetrieb |
| **B3** | **CommandEncoder Redundante Bindings & Dual-Submit** (`CommandList.hpp:239`, `RacerApp.cpp:1100`): `SetBindGroup`/`SetVertexBuffer`/`SetIndexBuffer` tracken in `RenderPassEncoder` keinen Vorzustand (nur `lastPipeline_`); `smokeEnc` verursachte einen zweiten `Submit()` pro Frame. | Unnötige WebGPU C-API Calls & `SlotPool`-Lookups pro Draw + zweiter Fence/Queue-Submit | `Perf-1`: Dirty-Tracking für `@group(0..3)` & `Slot 0/1` + IB + **Single-Submit** pro Frame |
| **B4** | **Leerlauffahrt von `GpuCuller`** (`EngineCore.cpp:334`, `RacerApp.cpp:395`, `PipelineRender.cpp:508`): `RacerApp` aktiviert `GpuCuller` (`gpu_cull.wgsl` läuft jedes Frame über alle Primitives!), aber `PipelineRender.cpp` liest `indirectArgsBuffer_` nie und macht zusätzlich volles CPU-Culling! | Reine Compute-Pass-Verschwendung jede Millisekunde ohne einzigen Nutzen | `Perf-2`: Entweder **echtes GPU Multi-Draw-Indirect** für statische Meshes anschließen ODER Doppelarbeit eliminieren |
| **B5** | **Shadow-Cache-Invalidierung durch `scene.transformVersion_`** (`Scene.cpp:300`, `ShadowPass.cpp:283`): Bewegte Räder/Möwen rufen `UpdateDirty()` -> `++transformVersion_`, wodurch `ShadowPass::Render` seinen Cache (`lastTransformVersion_`) JEDEN Frame verwirft! | Vollständiges Neu-Durchsuchen des Quadtrees + kompletter Neu-Aufbau aller 3 Shadow-Kaskaden 120×/s | `Perf-2` + `Perf-3`: Statische vs. dynamische Dirty-Version + Kaskaden-Staggering |
| **B6** | **`ShadowPass` rendert alle Primitives 3× durch alle 3 Kaskaden** (`ShadowPass.cpp:400-515`): Es wird *nur* einmal gegen `cascadeViewProj_[2]` (`320 m`) gecullt und diese komplette Draw-Liste in Kaskade 0 (`16 m`), 1 (`68 m`) und 2 (`320 m`) gereicht + `3×` in `cascadePerDrawScratch_` kopiert! | **Massivster GPU-Vertex- & Shadow-Bottleneck:** 3× zu viele Triangles & Alpha-Discard-Tests im Shadow-Pass (25–45 % der GPU-Zeit!) | `Perf-3`: **Per-Cascade Frustum & Size Culling** + Kaskaden-Update-Frequenz (`K1` alle `2`, `K2` alle `4` Frames) → **~55–65 % schnellere Shadows** |
| **B7** | **Per-Frame `Quadtree::QueryVisible` CPU-Rasterizer & Heap-Churn** (`Quadtree.cpp:200-500`, `DrawHelpers.hpp:297`): Pro Frame (und nochmal im ShadowPass) 8-Corner Mat4-AABB-Projektion + `64×32` CPU-OcclusionBuffer-Reset + `std::unordered_map`-Heap-Alloc in `CollectVisibleInstanceTransforms`. | Spürbare CPU-Framezeit (2–4 ms) in objekt- & baumreichen Szenen (`City`/`Alpine`) | `Perf-2`: Flat-Vector NodeCache, vereinfachter Occluder-Fast-Path & Instance-Distance-LOD |
| **B8** | **Fehlender Depth Pre-Pass (`Z-Pre-Pass`) & Heavy PBR Overdraw** (`pbr.wgsl:250,667,720`): Komplexe überlappende Geometrie (Auto-Baugruppen, Armco-Planken, Bäume, Gebäude) schattiert verdeckte Pixel mit **12-Tap Poisson PCF + IBL-GGX + POM + Bump-8-Tap**. | Quad-Overdraw-Faktor ~2.2×–3.5× auf High-Poly-Autos und Straßenrand-Props | `Perf-6`: **Leichtgewichtiger Opaque `Z-Pre-Pass`** + Early-Z (`Equal`) im `pbr.wgsl`-Pass → **0 % Shading-Overdraw** |
| **B9** | **`4× MSAA` + Doppel-Renderpass-Split durch `HasTransmissiveItems()`** (`EngineCore.cpp:393`, `Context.cpp:290`): Sobald das Auto eine transmissive Windschutzscheibe hat, beendet die Engine den `4× MSAA`-Pass, kopiert Full-Res `RGBA16Float`, generiert 5 Mips via 4 Renderpasses, löst `4× MSAA`-Depth auf und öffnet den `Transparent`-Pass mit `LoadOp::Load`! | ~120+ MB extra Memory-Bandbreite pro Frame auf 1440p/4K; kritisch für integrierte GPUs & WebGPU | `Perf-5`: Auto-Scheiben-Material wählbar ohne Full-Scene-5-Mip-Rebuild (`opaqueSnapshot` auf Half-Res, 2 Mips, oder konfigurierbares `MSAA 1x/2x/4x`) |
| **B10** | **Full-Res Post-Processing-Monster in `tonemap.wgsl`** (`tonemap.wgsl:200-400`): Rechnet auf **100 % aller Screen-Pixel** `SSR` (`24+3+5` Depth/HDR-Taps) + `God Rays` (`16` Taps) + `Motion Blur` (`8` Taps) + `Lens Flare` (`5` Taps) + `DoF` in einem Monolith-Pass! | Auf 1440p/4K über **200 Mio. Textur-Taps/Frame**; größter Pixel-Shader-Flaschenhals | `Perf-7`: **Half-Res SSR** + **Quarter-Res GodRays** + Depth-Aware Bilateral Upsample + Quality Presets |
| **B11** | **`GpuParticleSystem` zeichnet bis zu `53.248` Instanzen pro Frame (`32k + 16k + 4k Weather`) — auch wenn 98 % tot sind!** (`GpuParticleSystem.cpp:245`, `particles_render.wgsl:34`): `pass.Draw(6u, maxParticles_, 0u, 0u)` schickt statisch alle Buffer-Slots! | Vertex-Fetch/Shader-Verschwendung + massiver Alpha-Overdraw bei nahem Regen/Rauch | `Perf-4`: **GPU `AliveList` + `DrawIndirect`** (`particles_sim` & `weather_sim`!) + **Half-Res Soft Smoke Composite** |
| **B12** | **Ungecullte Riesen-Grids in `BeachTerrainPass` (`401k` Tris) & `OceanPass` (`130k` Tris)** (`BeachTerrainPass.cpp:166`, `OceanPass.cpp:155`): Zeichnen je einen einzigen monolithischen Draw-Call über `±1600 m` bzw. `±2600 m`, selbst wenn der Spieler in die Gegenrichtung blickt oder im Canyon fährt! | Hunderttausende frustrierte/verdeckte Dreiecke pro Frame im Main-Pass | `Perf-8`: **8×8 Chunk-Unterteilung mit Frustum-Culling & 2-stufigem Grid-LOD** + 1 merged Buffer pro `TrackPass` |
| **B13** | **Teurer PBR-Wetter-Raymarch (`calculateRainStreaks`) + Redundanter Bump-Pass** (`pbr.wgsl:667,994`): Auf jedem PBR-Material werden bei Regen Streifen berechnet & ohne NormalMap `4–8` Extra-TextureSamples (`occR/L/U/D` + `baseR/L/U/D`) gemacht! | 8–12 zusätzliche Textur-Lookups pro Pixel auf Prop-Materialien | `Perf-6`: Distanz-Fade `< 25 m` für Normal-Fallback-Bump + optionales Abschalten von `calculateRainStreaks` wenn `weather_sim` aktiv ist |
| **B14** | **Unkomprimierte RGBA8-Texturen & doppeltes RAM/VRAM-Vorhalten** (`PipelineScene.cpp:198`, `tex_gen.py`): `1024 px` PNG-Maps belegen je `~5.3 MB` VRAM unkomprimiert, plus `cpuImages[i].rgba` bleibt dauerhaft im System-RAM liegen! | 4× höhere Textur-Bandbreite & unnötiger System-RAM-Verbrauch (~200–350 MB extra) | `Perf-9`: Optionales offline **KTX2/BC7`-Transcoding (4:1 Kompression!) + **RAM-Freigabe** (`cpuImages[i].rgba`) nach GPU-Upload |
| **B15** | **Fehlende Pass-Level GPU-Timings & RenderGraph-Nutzung** (`RenderGraph.hpp` ungenutzt, `RacerHud.cpp`): Entwickler/Helium sehen nur Gesamt-FPS, nicht welcher RenderPass (`Shadow` vs `PBR` vs `SSR` vs `Particles`) den Frame bremst. | Blindflug bei Performance-Tuning auf verschiedenen GPUs/WebGPU | `Perf-10`: **`TimestampQuery` Pass-Profiler** + **`F11` Live-Budget-HUD** + **4 Qualitäts-Presets** |

---

### 4.2 Umsetzungsplan `Perf-1` bis `Perf-10` (Exakte Engine-Architektur für Gemini Helium)

#### `Perf-1` — Zero-Stall RHI-Batching, Dirty-State-Elision & WebGPU Queue-/Validation-Hygiene
> **Ziel:** Reduziert Lade-Stalls durch GPU-Submits auf **1 Batch pro Szene**, verhindert CPU-GPU-Pipeline-Flushes beim BindGroup-Bau und verkleinert den Command-Stream um **30–45 %**.

- **Betroffene Dateien:**
  - [engine/src/rhi/CommandList.hpp](../../engine/src/rhi/CommandList.hpp)
  - [engine/src/rhi/Device.hpp](../../engine/src/rhi/Device.hpp)
  - [engine/src/rhi/webgpu/WebGpuBackend.cpp](../../engine/src/rhi/webgpu/WebGpuBackend.cpp)
  - [engine/src/rhi/webgpu/WebGpuPipelines.cpp](../../engine/src/rhi/webgpu/WebGpuPipelines.cpp)
  - [engine/src/rhi/webgpu/WebGpuCommand.cpp](../../engine/src/rhi/webgpu/WebGpuCommand.cpp)
  - [engine/src/rhi/webgpu/WebGpuResources.cpp](../../engine/src/rhi/webgpu/WebGpuResources.cpp)
  - [engine/src/gpu/PipelineEffects.cpp](../../engine/src/gpu/PipelineEffects.cpp)
  - [engine/src/gpu/PipelineScene.cpp](../../engine/src/gpu/PipelineScene.cpp)

1. **Gebündelte GPU-Mipmap-Generierung in 1 einzigen `CommandEncoder` (`PipelineEffects.cpp:25-93`, `PipelineScene.cpp:475`):**
   - Refaktoriere `EncodeGpuMipChain` zu einer Encoder-empfangenden Hilfsfunktion mit Lebenszeit-Pool, sodass `UniqueTextureView`s und `UniqueBindGroup`s erst **nach** `device_->Submit()` freigegeben werden:
     ```cpp
     struct MipTransientPool {
         std::vector<rhi::UniqueTextureView> views;
         std::vector<rhi::UniqueBindGroup> bindGroups;
     };
     void RecordTextureMipsGpu(rhi::CommandEncoder& encoder, rhi::Device* device,
                               rhi::BindGroupLayoutHandle mipGenBgl, rhi::TextureHandle texture,
                               uint32_t mipLevels, rhi::Format fmt, rhi::RenderPipelineHandle pipeline,
                               MipTransientPool& transientOut, std::string_view passLabel);
     ```
   - In `PipelineManager::PrepareScene(scene)`: Lege **vor** der `pendingMipGens`-Schleife exakt **einen** `rhi::CommandEncoder mipBatchEnc{"PrepareSceneMipBatch"}` und einen `MipTransientPool pool` an (`views.reserve(totalMips * 2)`, `bindGroups.reserve(totalMips)`).
   - Zeichne alle Mip-Downsamples aller Texturen nacheinander in `mipBatchEnc`, rufe anschließend **ein einziges Mal** `device_->Submit(mipBatchEnc)` auf und lösche erst dann `pool`.
   - Behalte `GenerateTextureMipsGpu(...)` als kompatiblen 1-Textur-Wrapper (`KTX2`-Reload / Cubemap).
   - *Messbare Wirkung:* Statt `~60` `wgpuQueueSubmit()`-Calls bei Showcars + Biomen exakt **1 Submit** beim Szenenladen!

2. **Lückenlose State-Elision im inline `RenderPassEncoder` (`CommandList.hpp:225-345`):**
   - Aktuell cached `RenderPassEncoder` nur `lastPipeline_`. Ergänze ihn um leichtgewichtige Caches für BindGroups `0..3` (inkl. bis zu 4 Dynamic Offsets), VertexBuffer `0..3` und den IndexBuffer:
     ```cpp
     std::array<BindGroupHandle, 4> lastBindGroups_{};
     std::array<uint32_t, 4> lastDynOffsets_{};
     std::array<uint8_t, 4> lastDynCount_{};
     std::array<BufferHandle, 4> lastVb_{};
     std::array<uint64_t, 4> lastVbOffsets_{};
     BufferHandle lastIb_{};
     IndexFormat lastIbFmt_{IndexFormat::Uint32};
     ```
   - In `SetBindGroup(idx, group, dyn)`: Falls `idx < 4` und `lastBindGroups_[idx]` identische `BindGroupHandle` + `dynamicOffsets` hält → sofort `return;` (kein `MakeSetBindGroup`, kein `emplace_back`, kein `WebGpuCommand`-Replay!). Dasselbe in `SetVertexBuffer` (inkl. Offset/Size) und `SetIndexBuffer`. `End()` setzt alle Caches zurück.
   - Implementiere `ComputePassEncoder::SetBindGroup` Elision identisch für Compute-Pässe!
   - **Pre-Reserve für Pass-Vektoren:** In `CommandEncoder::BeginRenderPass`, reserviere basierend auf dem Vorframe-Zähler (`prevPassCmdCount_`) direkt `commands.reserve(prevCmdCount)` in der PMR-Arena → eliminiert Vektor-Reallokationen im Render-Loop!
3. **Asynchroner Validation-Modus ohne Fence-Stalls (`WebGpuPipelines.cpp:178` & `Device.hpp`):**
   - Ergänze `rhi::DeviceConfig` um `bool syncBindGroupValidation{false};`.
   - In `WebGpuBackend::CreateBindGroup`: Rufe `wgpuDevicePushErrorScope` / `PopValidationScopeBlocking` (`wgpuDevicePoll(..., WGPU_TRUE)`) **nur** auf, wenn `enableValidation_ && syncBindGroupValidation_` gesetzt ist!
   - *Begründung:* Im regulären `--validation`-Modus meldet `wgpuDeviceSetUncapturedErrorCallback` jeden WebGPU-BindGroup-/Shader-Fehler bereits **sofort asynchron ohne GPU-Stall**. Die blockierenden Sync-Scopes werden nur noch in Unit-Tests / `--strict-validation` genutzt.
4. **Upload- & Queue-Hygiene in `WebGpuBackend` (`WebGpuBackend.cpp`, `WebGpuResources.cpp`):**
   - Alle dynamischen Frame-Uniforms (`SceneLighting`, `PerDrawRing`, `InstanceBuffer`, `Track/Terrain/Ocean/Skidmark`) werden gebündelt **vor** `device_.Submit(encoder_)` über `wgpuQueueWriteBuffer` geschrieben, niemals mitten zwischen RenderPasses mit neuem Encoder.
   - `WriteTexture` (`R-06` Zero-Copy-Fix in `WebGpuResources.cpp:328`) vermeidet unnötige CPU-Row-Padding-Kopien; `DynamicUniformRing` pre-allokiert bei Init mindestens `1024` Slots (keine In-Race Resizes).

#### `Perf-2` — Statisch/Dynamisch-Entkopplung, Allokationsfreies Culling & GPU-Indirect Rendering
> **Ziel:** Drückt CPU-Culling & Szenen-Prep unter **`< 1.8 ms`**, nutzt `GpuCuller` produktiv per `DrawIndexedIndirect` und eliminiert jede Hash-Map-Allokation im Frame-Loop.

- **Betroffene Dateien:**
  - [engine/src/scene/Scene.hpp](../../engine/src/scene/Scene.hpp) & [Scene.cpp](../../engine/src/scene/Scene.cpp)
  - [engine/src/scene/Quadtree.hpp](../../engine/src/scene/Quadtree.hpp) & [Quadtree.cpp](../../engine/src/scene/Quadtree.cpp)
  - [engine/src/gpu/DrawHelpers.hpp](../../engine/src/gpu/DrawHelpers.hpp)
  - [engine/src/gpu/GpuCuller.hpp](../../engine/src/gpu/GpuCuller.hpp) & [GpuCuller.cpp](../../engine/src/gpu/GpuCuller.cpp)
  - [engine/src/gpu/shaders/gpu_cull.wgsl](../../engine/src/gpu/shaders/gpu_cull.wgsl)
  - [engine/src/gpu/PipelineRender.cpp](../../engine/src/gpu/PipelineRender.cpp)
  - [games/3d-racer/src/app/RacerApp.cpp](src/app/RacerApp.cpp)

1. **Getrennte Versionszähler `staticTransformVersion_` vs. `dynamicTransformVersion_` (`Scene.hpp/.cpp`):**
   - Erweitere `scene::Scene` um `uint64_t staticTransformVersion_{1};` und `uint64_t dynamicTransformVersion_{1};` (`transformVersion_` bleibt Summe/Kompatibilitätsalias).
   - In `Scene::Update()`: Inkrementiere `staticTransformVersion_`, `dynamicTransformVersion_` und `transformVersion_`.
   - In `Scene::UpdateDirty()`: Tracke `bool anyStaticNode{false};` über `dirtyNodesScratch_` (statisch = `!node->isDynamic` und kein dynamischer Vorfahre). Erhöhe `staticTransformVersion_` **nur**, wenn `anyStaticNode == true`; `dynamicTransformVersion_` immer bei Dirty-Updates.
   - **Nutzen:** Räder, Lenkrad, Möwen und Riesenrad invalidieren den statischen Umgebungs-Shadow-Cache und statische GPU-Bounds nicht mehr!

2. **Allokationsfreier `FlatNodeInstanceCache` statt `std::unordered_map` (`DrawHelpers.hpp:297`, `PipelineRender.cpp:555`):**
   ```cpp
   struct FlatNodeInstanceCache {
       std::vector<InstanceSlice> slices;
       std::vector<uint32_t> stamps;
       uint32_t frameToken{1u};
       void BeginFrame(size_t maxNodes) {
           if (slices.size() < maxNodes) { slices.resize(maxNodes); stamps.resize(maxNodes, 0u); }
           if (++frameToken == 0u) { std::fill(stamps.begin(), stamps.end(), 0u); frameToken = 1u; }
       }
       [[nodiscard]] const InstanceSlice* Find(int32_t nodeIdx) const noexcept {
           return (nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < stamps.size() &&
                   stamps[static_cast<size_t>(nodeIdx)] == frameToken)
                      ? &slices[static_cast<size_t>(nodeIdx)] : nullptr;
       }
       void Insert(int32_t nodeIdx, InstanceSlice slice) noexcept {
           if (nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < stamps.size()) {
               slices[static_cast<size_t>(nodeIdx)] = slice;
               stamps[static_cast<size_t>(nodeIdx)] = frameToken;
           }
       }
   };
   ```
   Ersetzt `std::unordered_map<const SceneNode*, InstanceSlice>` in `MainPass` und `ShadowPass` komplett (`0 Heap-Allocs`, O(1)-Lookup)!

3. **Echter GPU-Driven Frustum + LOD Culling Path (`GpuCuller` + `gpu_cull.wgsl`):**
   - **Sofortmaßnahme gegen Leerlauf:** Solange ein Render-Pass noch `Quadtree::QueryVisible` nutzt, schalte unnötiges Compute-Culling aus (`SetGpuCullerEnabled(false)`), **oder** binde den echten GPU-Indirect-Pfad direkt an:
   - **GPU-Indirect Architektur für statische Umwelt-Meshes:**
     - Erweitere `GpuBoundingBox` (`GpuCuller.hpp`) um `vec4<f32> lodParams` (`maxRenderDist, lodBias, 0, 0`) und `array<vec4<u32>, 4> lodSlices` (`(indexCount, firstIndex, 0, 0)` je LOD0..3).
     - Erweiterung in [`gpu_cull.wgsl`](../../engine/src/gpu/shaders/gpu_cull.wgsl):
       ```wgsl
       let center = (minB + maxB) * 0.5;
       let radius = max(0.001, length((maxB - minB) * 0.5));
       let dist = length(center - uniforms.cameraPos.xyz);
       if (b.lodParams.x > 0.0 && dist > b.lodParams.x + radius) { isVisible = 0u; }
       let metric = (dist / radius) * b.lodParams.y;
       var lodLvl = 3u;
       if (metric < 8.0) { lodLvl = 0u; }
       else if (metric < 25.0) { lodLvl = 1u; }
       else if (metric < 85.0) { lodLvl = 2u; }
       indirectArgs[index * 5u + 0u] = b.lodSlices[lodLvl].x; // indexCount
       indirectArgs[index * 5u + 1u] = select(0u, baseInstances, isVisible == 1u);
       indirectArgs[index * 5u + 2u] = b.lodSlices[lodLvl].y; // firstIndex
       ```
     - In `PipelineRender.cpp`: Halte statische nicht-geskinnte Opaque-Batches in einer nach `(pipeline, materialBg, vb, ib)` vorsortierten Liste und emittiere `pass.DrawIndexedIndirect(gpuCuller_.GetIndirectArgsBuffer(), cullIdx * 20u)` (`WebGpuCommand.cpp:304` hat `DrawIndexedIndirect` bereits produktiv!).

4. **`Quadtree::QueryVisible` CPU-Fast-Path (`Quadtree.cpp:200-400`):**
   - Mache `OcclusionBuffer` zum Member (`occlusionScratch_`), führe `ProjectAABB` erst ab `radius > 1.0f` / `CountSubtreeItems() > 3` aus und deaktiviere `OcclusionBuffer` im `ShadowPass` strikt.
   - Reduziere `Quadtree::Refit(true)`: Nur wenn `scene.dynamicTransformVersion_` gestiegen ist; speichere `dynamicItemsFlat_` als separaten schnellen Vektor statt den ganzen Quadtree für 6 fahrende Autos zu durchsuchen!

#### `Perf-3` — `ShadowPass` 2D-Array CSM, Per-Cascade-Culling & Temporal Staggering (`-60 %` Shadow-GPU-Zeit)
> **Ziel:** Reduziert `ShadowPass` von `25–45 %` der GPU-Framezeit auf **`<= 1.2 ms`** ohne Atlas-Bleed und spart 25 % Shadow-VRAM.

- **Betroffene Dateien:**
  - [engine/src/gpu/ShadowPass.hpp](../../engine/src/gpu/ShadowPass.hpp) & [ShadowPass.cpp](../../engine/src/gpu/ShadowPass.cpp)
  - [engine/src/gpu/Pipeline.cpp](../../engine/src/gpu/Pipeline.cpp) & [PipelineRender.cpp](../../engine/src/gpu/PipelineRender.cpp)
  - [engine/src/gpu/shaders/pbr.wgsl](../../engine/src/gpu/shaders/pbr.wgsl#L230-L310)
  - [games/3d-racer/src/render/TrackPass.hpp](src/render/TrackPass.hpp) & [TrackPass.cpp](src/render/TrackPass.cpp)

1. **`Depth32Float` 2D-Array (`1024 × 1024 × 3 Layer`) statt `2048 × 2048` Atlas:**
   - **WebGPU-Problem am Einzel-Atlas:** Einzelne Kaskaden lassen sich in einem Einzel-Atlas in WebGPU nicht unabhängig über `RenderPassDepthAttachment::loadOp = Clear` löschen!
   - **Saubere Architektur (`EnsureShadowArray`):**
     ```cpp
     // Texture: {kCascadeSize, kCascadeSize, 3}, Depth32Float, RenderAttachment | TextureBinding
     // Shader View (@group(0) @binding(2)): dimension = TextureViewDimension::View2DArray, arrayLayerCount = 3
     // RenderPass Layer Views: cascadeLayerViews_[c] (dimension = View2D, baseArrayLayer = c, arrayLayerCount = 1)
     ```
   - **VRAM-Gewinn:** `3 × 1024² × 4 B = 12 MB` statt `2048² × 4 B = 16 MB` (spart das tote 4. Atlas-Quadrant komplett!).
   - In [`pbr.wgsl`](../../engine/src/gpu/shaders/pbr.wgsl#L230-L310) (`computePCFShadow`):
     ```wgsl
     @group(0) @binding(2) var shadowMap : texture_depth_2d_array;
     var cascadeIdx : i32 = 2;
     if (camDist < sceneLighting.cascadeSplits.x) { cascadeIdx = 0; }
     else if (camDist < sceneLighting.cascadeSplits.y) { cascadeIdx = 1; }
     let texelSize = 1.0 / 1024.0;
     // Rotated 12-Tap Poisson PCF bei LOD < 2, 1-Tap Compare bei LOD >= 2:
     shadow = textureSampleCompareLevel(shadowMap, shadowSampler, rawUv, cascadeIdx, compareDepth);
     ```

2. **Striktes Per-Cascade Frustum-, Radius- & LOD-Culling (`ShadowPass.cpp:315-500`):**
   - Statt 1 globaler Sammelliste gegen `cascadeViewProj_[2]` baut jede aktive Kaskade `c ∈ {0, 1, 2}` ihre eigene verdichtete Liste `cascadeDraws_[c]` mit eigenem Ring-Slice (`cascadePerDrawScratch_` entfällt komplett!):
     - **Kaskade `0` (`16 m`):** Frustum `[0]` → Autos (`LOD0/1`), Brücken, nahe Leitplanken & Bäume (`~85 %` weniger Draws!).
     - **Kaskade `1` (`68 m`):** Frustum `[1]`, skip Objekte `< 0.40 m` Radius, erzwinge `minLod = 1`.
     - **Kaskade `2` (`320 m`):** Frustum `[2]`, skip alles `< 2.0 m` Radius (keine Autos, Pylonen, Pfosten, Sträucher!), erzwinge **`LOD2`/`LOD3`** (`~75 %` weniger Dreiecke!).

3. **Temporal Cascade Staggering (Amortisiertes Schatten-Update):**
   - Speichere `uint64_t shadowFrameCounter_{0}`, `glm::vec3 lastCascadeCenter_[3]` und `glm::vec3 lastCascadeLightDir_[3]`:
     - **`c == 0`:** Jeden Frame (`period = 1`, `0 ms` Nachzug am Auto).
     - **`c == 1`:** Alle `2` Frames (`frame % 2 == 0`) oder `distance(focusCenter_, lastCascadeCenter_[1]) > 7.5f` (`Radius = 68 + 8 = 76 m` mit Texel-Snap).
     - **`c == 2`:** Alle `4` Frames (`frame % 4 == 1`, versetzt zu `c == 1`!) oder `distance(focusCenter_, lastCascadeCenter_[2]) > 22.0f` (`Radius = 320 + 22 = 342 m`).
   - Übergib `c` an `extraCasters(pass, cascadeViewProj_[c], c)` und erweitere `EngineCore::OnRenderShadow(rhi::RenderPassEncoder&, const glm::mat4&, uint32_t cascadeIndex = 0)` sowie `RacerApp::OnRenderShadow` & `TrackPass::RenderShadow`, sodass auch Track-Geometrie pro Kaskade sauber gecullt/aktualisiert wird!

4. **Dynamic-vs-Static Cache Check (`ShadowPass.cpp:283`):**
   - Nutze `scene.staticTransformVersion_` für statische Kaskaden-Validierung (`c == 2`), falls keine dynamischen Objekte in Kaskade `2` liegen (`Perf-2`)!

#### `Perf-4` — GPU-Indirect Partikel (`AliveList`) & Half-Res Soft-Smoke Composite
> **Ziel:** Reduziert Partikel-Vertex-Aufrufe von `53.248` (`32k Additive + 16k Smoke + 4k Weather`) auf **tatsächlich lebende ~300–2.500 (`-95 %` bis `-99 %`)** und senkt Alpha-Rauch-Fillrate um **16×** unter `4× MSAA`.

- **Betroffene Dateien:**
  - [engine/src/gpu/GpuParticleSystem.hpp](../../engine/src/gpu/GpuParticleSystem.hpp) & [GpuParticleSystem.cpp](../../engine/src/gpu/GpuParticleSystem.cpp)
  - [engine/src/gpu/shaders/particles_sim.wgsl](../../engine/src/gpu/shaders/particles_sim.wgsl) & [weather_sim.wgsl](../../engine/src/gpu/shaders/weather_sim.wgsl)
  - [engine/src/gpu/shaders/particles_render.wgsl](../../engine/src/gpu/shaders/particles_render.wgsl)
  - Neu: `engine/src/gpu/shaders/particles_composite.wgsl` *(sowie Registrierung in `ShaderManager.cpp` + `compile_shaders_spirv.mjs` — gilt analog für alle neuen Engine-`.wgsl` in `Perf-5..7` & `Phase 5 TAA`, geprüft via `check_shader_sync.py`!)*
  - [engine/src/engine/EngineCore.cpp](../../engine/src/engine/EngineCore.cpp) & [games/3d-racer/src/app/RacerApp.cpp](src/app/RacerApp.cpp)

1. **GPU-Compute `AliveList` + `DrawIndirectArgs` (`GpuParticleSystem`, `particles_sim.wgsl` UND `weather_sim.wgsl`):**
   - Lege 2 GPU-Buffer an:
     - `aliveIndexBuffer_` (`maxParticles_ * sizeof(uint32_t)`, `Storage`)
     - `indirectArgsBuffer_` (`DrawIndirectArgs { vertexCount=6, instanceCount=0, firstVertex=0, firstInstance=0 }`, `Storage | Indirect | CopyDst`)
   - In `Simulate(encoder, dt)` **und** `SimulateWeather(encoder, ...)`: `encoder.ClearBuffer(indirectArgsBuffer_.Get(), 4ull, 4ull)` setzt `instanceCount = 0` auf GPU; sowohl `cs_simulate` (`particles_sim.wgsl`) als auch `cs_weather` (`weather_sim.wgsl`) binden `@group(0) @binding(2) aliveIndices` und `@group(0) @binding(3) drawArgs` und kompakten alle aktiven/sichtbaren Partikel (inkl. aktivem Wetteranteil bei `weather_sim`):
     ```wgsl
     let slot = atomicAdd(&drawArgs.instanceCount, 1u);
     aliveIndices[slot] = idx;
     ```
   - In `vs_particle` (`particles_render.wgsl`): `let realIdx = aliveIndices[instIdx]; let p = particles[realIdx];` (Read-Only Storage `@group(0) @binding(3)`).
   - In `GpuParticleSystem::Render`: Ersetze `pass.Draw(6u, maxParticles_, 0u, 0u);` durch **`pass.DrawIndirect(indirectArgsBuffer_.Get(), 0u);`** (0 verworfene Vertices für Rauch, Funken *und* Wetter!).

2. **Half-Res Volumetric Smoke/Mist Offscreen Target + Premultiplied Composite (`particles_composite.wgsl`):**
   - Für `gpuSmokeParticles_` (`additiveBlend == false`) ergänze `SetHalfResEnabled(bool enabled)`.
   - Bei Aktivierung rendern Rauch, Bremsstaub, Schotter und Diffusor-Regenmist in ein gepooltes `(fullW/2 × fullH/2)` `RGBA16Float`-Target (`sampleCount = 1`, `Clear(0,0,0,0)`) mit **Premultiplied Alpha Blend** (`srcFactor = One, dstFactor = OneMinusSrcAlpha`).
   - In `particles_render.wgsl`: Bei Premultiplied Mode (`ubo.renderParams.w > 0.5`) gib `vec4<f32>(litColor * finalAlpha, finalAlpha)` zurück.
   - Im Haupt-`TransparentPass` (`HDR`): Ein einziger Fullscreen-Triangle (`particles_composite.wgsl`, Blend `One, OneMinusSrcAlpha`) samplet `halfSmokeTex` bilinear zurück ins HDR-Bild:
     ```wgsl
     // particles_composite.wgsl (Single Fullscreen Composite Pass)
     @group(0) @binding(0) var halfSmokeTex : texture_2d<f32>;
     @group(0) @binding(1) var linearSampler : sampler;
     @fragment fn fs_composite(@location(0) uv : vec2<f32>) -> @location(0) vec4<f32> {
         let s = textureSampleLevel(halfSmokeTex, linearSampler, uv, 0.0);
         if (s.a < 0.001) { discard; }
         return s; // already premultiplied RGBA16F
     }
     ```
   - **Ergebnis:** Rauch-Overdraw sinkt um Faktor **16×** (`1/4` Pixelzahl × `1/4` MSAA-Samples)!

#### `Perf-5` — RenderPass-Konsolidierung, Smart Transmission Bypass, MSAA-Scaling & `RenderGraph`
> **Ziel:** Spart auf `1440p` `~100+ MB` Speicherbandbreite pro Frame durch Wegfall unnötiger MSAA-Resolve+Load-Splits und allokiert über `RenderGraph` nur aktive Pass-Targets.

- **Betroffene Dateien:**
  - [engine/src/gpu/Context.hpp](../../engine/src/gpu/Context.hpp) & [Context.cpp](../../engine/src/gpu/Context.cpp)
  - [engine/src/engine/EngineCore.cpp](../../engine/src/engine/EngineCore.cpp#L390-L435)
  - [engine/src/gpu/Pipeline.hpp](../../engine/src/gpu/Pipeline.hpp) & [PipelineRender.cpp](../../engine/src/gpu/PipelineRender.cpp#L375-L385)
  - [engine/src/gpu/PipelineEffects.cpp](../../engine/src/gpu/PipelineEffects.cpp#L220-L280)
  - [engine/src/gpu/RenderGraph.hpp](../../engine/src/gpu/RenderGraph.hpp) & [RenderGraph.cpp](../../engine/src/gpu/RenderGraph.cpp)
  - Neu: `engine/src/gpu/shaders/mipgen_compute.wgsl`

1. **Smart Transmission Bypass gegen `4× MSAA`-Pass-Split (`EngineCore.cpp:393`, `PipelineRender.cpp:378`):**
   - **Ursache:** Autoglas (`Glass_Mesh`) setzt `hasTransmissiveItems_ = true`, obwohl es keine raumgreifende Milchglas-Brechung braucht. Das löst jedes Frame `SnapshotOpaqueToCopy` + 4 Fullscreen-Mip-Passes + `PreLinearizeDepth` + `LoadOp::Load` auf `4× MSAA` aus!
   - **Fix in `AppendRenderItem` (`PipelineRender.cpp:378`):**
     ```cpp
     const bool needsSceneRefraction{hasMat && scene.materials[prim.materialIndex].transmissionFactor > 0.05f &&
                                     (scene.materials[prim.materialIndex].roughnessFactor > 0.08f ||
                                      scene.materials[prim.materialIndex].thicknessFactor > 0.02f)};
     if (allowRefractionCopy_ && needsSceneRefraction) { hasTransmissiveItems_ = true; }
     ```
   - Da `OceanPass` in `3d_racer` Wasser aus `shoreDepth` + IBL rendert (`NeedsOpaqueSnapshot() == false`), läuft **der komplette HDR-Pass (`Opaque + Track + Terrain + Skybox + Ocean + Autoglas + Partikel`) in EINEM RenderPass!**
   - Falls ein Spiel (`medieval`) echte `OpaqueCopyMips` benötigt: Skaliere `opaqueColorCopyTexture_` auf **`Half-Res`** (`max 3 Mips`) und berechne alle Mips per `mipgen_compute.wgsl` ohne RenderPass-Transitions:
     ```wgsl
     // engine/src/gpu/shaders/mipgen_compute.wgsl
     @group(0) @binding(0) var srcMip : texture_2d<f32>;
     @group(0) @binding(1) var dstMip : texture_storage_2d<rgba16float, write>;
     @compute @workgroup_size(8, 8, 1)
     fn cs_mipgen(@builtin(global_invocation_id) gid : vec3<u32>) {
         let dstDims = vec2<i32>(textureDimensions(dstMip));
         if (i32(gid.x) >= dstDims.x || i32(gid.y) >= dstDims.y) { return; }
         let srcDims = vec2<i32>(textureDimensions(srcMip));
         let base = vec2<i32>(gid.xy) * 2;
         let c0 = textureLoad(srcMip, min(base + vec2<i32>(0, 0), srcDims - vec2<i32>(1)), 0);
         let c1 = textureLoad(srcMip, min(base + vec2<i32>(1, 0), srcDims - vec2<i32>(1)), 0);
         let c2 = textureLoad(srcMip, min(base + vec2<i32>(0, 1), srcDims - vec2<i32>(1)), 0);
         let c3 = textureLoad(srcMip, min(base + vec2<i32>(1, 1), srcDims - vec2<i32>(1)), 0);
         textureStore(dstMip, vec2<i32>(gid.xy), (c0 + c1 + c2 + c3) * 0.25);
     }
     ```

2. **Konfigurierbares `MSAA` (`1× / 2× / 4×`) (`EngineCoreConfig`, `RacerAppConfig`, `main.cpp`):**
   - Ergänze `--msaa 1|2|4` (`2u` Standard in `Balanced WebGPU`, `1u` in `Low/WASM`, `4u` in `Realistic High/Ultra`). WebGPU-GPUs lösen `2×` + `FXAA` + `SpecularAA` in halber Speicherbandbreite gegenüber `4× MSAA`.

3. **Aktivierung von [`RenderGraph`](../../engine/src/gpu/RenderGraph.hpp) für transiente Post-Targets:**
   - Registriere pro Frame nur aktivierte Pässe im `RenderGraph`, damit `Compile()` abgeschaltete Features automatisch aus dem Plan streicht und VRAM-Slots aliased:
     ```cpp
     rg.ResetFrame();
     auto hLinDepth = rg.CreateTransient("Post_LinearDepth", {w, h, rhi::Format::R32Float, 1});
     rg.AddPass("DepthLin", [&](RGPassBuilder& b){ b.WriteColor(hLinDepth); }, ...);
     if (enableSsao_) {
         auto hGtaoRaw = rg.CreateTransient("Post_GtaoRaw", {w/2, h/2, rhi::Format::RGBA8Unorm, 1});
         auto hGtaoBlur = rg.CreateTransient("Post_GtaoBlur", {w/2, h/2, rhi::Format::RGBA8Unorm, 1});
         rg.AddPass("GTAO", [&](RGPassBuilder& b){ b.ReadTexture(hLinDepth); b.WriteColor(hGtaoRaw); }, ...);
         rg.AddPass("GTAOBlur", [&](RGPassBuilder& b){ b.ReadTexture(hLinDepth); b.ReadTexture(hGtaoRaw); b.WriteColor(hGtaoBlur); }, ...);
     }
     if (enableSsr_) {
         auto hSsrHalf = rg.CreateTransient("HalfRes_SSR", {w/2, h/2, rhi::Format::RGBA16Float, 1});
         rg.AddPass("HalfSSR", [&](RGPassBuilder& b){ b.ReadTexture(hLinDepth); b.WriteColor(hSsrHalf); }, ...);
     }
     // Tonemap liest nur aktive Handles und markiert b.SideEffect();
     rg.Compile();
     rg.Execute(encoder);
     ```

#### `Perf-6` — Opaque `Z-Pre-Pass`, `PerDrawUniforms`-Verschlankung & `pbr.wgsl`-Optimierung
> **Ziel:** Eliminiert Quad-Overdraw (`2.2×–3.5× → 1.0×`), halbiert Dynamic-UBO-Transfer und entschlackt `pbr.wgsl`.

- **Betroffene Dateien:**
  - [engine/src/gpu/Uniforms.hpp](../../engine/src/gpu/Uniforms.hpp)
  - [engine/src/gpu/Pipeline.hpp](../../engine/src/gpu/Pipeline.hpp) & [Pipeline.cpp](../../engine/src/gpu/Pipeline.cpp) & [PipelineRender.cpp](../../engine/src/gpu/PipelineRender.cpp)
  - [engine/src/engine/EngineCore.cpp](../../engine/src/engine/EngineCore.cpp)
  - Neu: `engine/src/gpu/shaders/depth_prepass.wgsl`
  - [engine/src/gpu/shaders/pbr.wgsl](../../engine/src/gpu/shaders/pbr.wgsl)

1. **Schlanker Opaque `Z-Pre-Pass` (`depth_prepass.wgsl`):**
   - Zwei minimale Pipelines (`colorTargets = {}`, Depth-Format `Context::GetDepthFormat()` = `Depth32Float`, `depthWriteEnabled = true`, `depthCompare = CompareOp::Less`):
     - `zPreOpaquePipeline_` (Backface-Culled) & `zPreOpaqueDoubleSidedPipeline_` (`CullMode::None`): **ohne Fragment-Shader** für 2× Hardware-Z-Fillrate!
     - `zPreMaskPipeline_` (`alphaMode == MASK`, `@fragment fs_depth_mask` testet `baseColorTexture.a < matUbo.alphaCutoff`):
       ```wgsl
       // engine/src/gpu/shaders/depth_prepass.wgsl
       // Bindet @group(0) SceneGlobals (ViewProj/WeatherTime), @group(1) PerDraw, @group(2) Material, @group(3) Skin
       @vertex fn vs_depth_prepass(...) -> DepthVsOut {
           // Exakt identische Morph/Skin/FoliageWind-Vertex-Transformation wie pbr.wgsl -> Bit-identisches Z!
           out.clipPos = drawUbo.viewProj * worldPos;
           return out;
       }
       @fragment fn fs_depth_mask(in : DepthVsOut) {
           if (textureSample(baseColorTexture, defaultSampler, in.uv).a * matUbo.baseColorFactor.a < matUbo.alphaCutoff) {
               discard;
           }
       }
       ```
   - Ausführungsreihenfolge in `EngineCore::Render()`:
     1. Z-Pre-Pass schreibt `Depth32Float` (`loadOp = Clear(1.0)`, `storeOp = Store`).
     2. Direkt danach laufen `PreLinearizeDepth` + `GTAO` auf der bereits fertigen Szenentiefe (Overlap-freundlich!).
     3. Main-`HDR_SceneRenderPass` nutzt `loadOp = Load` auf Depth + `opaqueEqualPipeline_` (`depthWriteEnabled = false, depthCompare = CompareOp::Equal`) → **Hardware Early-Z verwirft 100 % aller überdeckten Pixel *vor* `computePCFShadow` (12 Taps), IBL und `POM`!**
   - *Wichtige Regel:* Wenn `Z-Pre-Pass` aktiv ist, müssen alle dynamischen/custom `OPAQUE`-Draws (`TrackPass`, `BeachTerrainPass`), die erst später im `HDR_SceneRenderPass` gezeichnet werden, weiterhin Depth schreiben (`CompareOp::LessEqual`), während die im `Z-Pre-Pass` gezeichneten `PipelineManager`-Meshes mit `Equal` testen!

2. **Schlankere `PerDrawUniforms` (`Uniforms.hpp:51`):**
   - Verlagere das pro Frame identische `viewProj` nach `SceneLightingUniforms` (`@group(0)` — 1× pro Frame, `64 B`), statt es in ~400 Draws zu replizieren (`300 × 64 B` Einsparung/Frame); prüfe perspektivisch Indexierung über `array<PerDrawData>` (`128 B` Storage-Buffer) per `firstInstance`/`drawId`, wodurch WebGPU-`256 B` Alignment-Padding komplett entfällt.

3. **`pbr.wgsl` Micro-Optimierungen (`pbr.wgsl:667,994`):**
   - **Normal-Fallback-Bump (`pbr.wgsl:667`):** Begrenze die `4–8` Extra-`textureSampleGrad`s auf `if (lodLevel == 0u && viewDist < 26.0 && ...)`.
   - **Regen-Streak-Gating (`pbr.wgsl:994`):** Begrenze `calculateRainStreaks` auf `horizonDist < 34.0` (spart ~70 % Trig-Kosten auf Bergen & Skyline bei Regen).
   - **Foliage Wind & Skinning Fast-Path:** Halte Sinus-Wellen strikt hinter `(flags & 67108864u) != 0u` und Vertex-Skinning-Loops hinter `(flags & 131072u) != 0u`.
   - **POM Early-Out (`pbr.wgsl:630`):** Bleibt bereits bei `lodLevel == 0u && pomDistFade > 0.02`; reduziere `maxLayers` in `Balanced` von `32` auf `16` bei identischer Optik (`parallaxOcclusionMapping`).

#### `Perf-7` — Post-Processing Resolution Scaling (`Half-Res SSR`, `Quarter-Res GodRays`, `3-Frame AutoExposure`)
> **Ziel:** Drückt die gesamten Post-Processing-Kosten auf **`<= 2.2 ms` GPU-Zeit** bei `1440p`.

- **Betroffene Dateien:**
  - [engine/src/gpu/PostProcessPass.hpp](../../engine/src/gpu/PostProcessPass.hpp)
  - [engine/src/gpu/PostProcessPassTargets.cpp](../../engine/src/gpu/PostProcessPassTargets.cpp)
  - [engine/src/gpu/PostProcessPassRender.cpp](../../engine/src/gpu/PostProcessPassRender.cpp)
  - Neu: `engine/src/gpu/shaders/ssr_half.wgsl`, `engine/src/gpu/shaders/godrays_quarter.wgsl`
  - [engine/src/gpu/shaders/tonemap.wgsl](../../engine/src/gpu/shaders/tonemap.wgsl)

1. **`ssr_half.wgsl` — Screen-Space Reflections auf `width/2 × height/2` (`RGBA16Float`):**
   - Lagert den SSR-Raymarcher aus `tonemap.wgsl:200-282` komplett in einen eigenen Half-Res-Pass (`25 %` Pixel) aus:
     ```wgsl
     // engine/src/gpu/shaders/ssr_half.wgsl
     @group(0) @binding(0) var<uniform> fxUbo : PostProcessExtraUniforms;
     @group(0) @binding(1) var srcSampler : sampler;
     @group(0) @binding(2) var hdrTex : texture_2d<f32>;
     @group(0) @binding(3) var linearDepthTex : texture_2d<f32>;
     @fragment fn fs_ssr_half(@location(0) uv : vec2<f32>, @builtin(position) pos : vec4<f32>) -> @location(0) vec4<f32> {
         let centerZ = textureLoad(linearDepthTex, vec2<i32>(pos.xy) * 2, 0).r;
         if (centerZ > 500000.0 || fxUbo.ssrParams.x < 0.5) { return vec4<f32>(0.0); }
         // Rekonstruiere Normal + Fresnel; Early-Out auf matten Steilwänden:
         if (vNorm.y < 0.25 && fresnel < 0.06) { return vec4<f32>(0.0); }
         // 16 Jittered Raymarch Steps (interleavedNoise(pos.xy)) + 2 Binary-Steps -> 1/6 der Kosten!
         return vec4<f32>(reflSample * weight, hitMask);
     }
     ```
   - `tonemap.wgsl` ersetzt den 82-Zeilen-Raymarch-Loop durch ein **einziges Sample** aus `ssrHalfTex` (`textureSampleLevel(ssrHalfTex, srcSampler, uv, 0.0).rgb`).

2. **`godrays_quarter.wgsl` — Volumetrische Sonnenstrahlen auf `width/4 × height/4` (`RGBA16Float`):**
   - Lagert die `16` radialen Strahlen-Taps aus `tonemap.wgsl:290-318` auf **`1/16` der Pixel** aus! Bilineare Vergrößerung im Tonemap-Pass glättet Strahlen ohne zusätzliches Banding und spart `~93 %` Raymarch-Bandbreite.

3. **Auto-Exposure Intervall (`PostProcessPassRender.cpp:320`):**
   - `uint32_t autoExposureIntervalFrames_{3u};` → `cs_auto_exposure` läuft nur bei `(autoExpFrameCounter_ % interval) == 0u` mit `deltaTime * interval` (`66–75 %` weniger Reduction-Dispatches).

4. **Dither/Grain + FXAA Clean-Pass:**
   - `Pass_TonemapToLdr` überschreibt alle Texel ohne redundante Clears (`PP-16` Dither erst nach FXAA in `fxaa.wgsl`).

#### `Perf-8` — `BeachTerrainPass`, `OceanPass` & `TrackPass` Chunk-LOD + Single-Buffer-Merge
> **Ziel:** Spart **~65–70 %** der Terrain-, Ozean- & Track-Dreiecke pro Frame und minimiert Buffer-Rebinds in `3d_racer`.

- **Betroffene Dateien:**
  - [games/3d-racer/src/render/BeachTerrainPass.hpp](src/render/BeachTerrainPass.hpp) & [BeachTerrainPass.cpp](src/render/BeachTerrainPass.cpp)
  - [games/3d-racer/src/render/OceanPass.hpp](src/render/OceanPass.hpp) & [OceanPass.cpp](src/render/OceanPass.cpp)
  - [games/3d-racer/src/render/TrackPass.hpp](src/render/TrackPass.hpp) & [TrackPass.cpp](src/render/TrackPass.cpp)
  - [games/3d-racer/src/render/SkidmarkPass.cpp](src/render/SkidmarkPass.cpp)

1. **`BeachTerrainPass` `8 × 8` Chunk-Grid + `LOD0` / `LOD1` & nahtlose Rand-Skirts:**
   - Teile `448²`/`384²`/`256²` (alle durch `16` teilbar!) in `64` Kacheln auf **1** VB + **1** IB:
     ```cpp
     struct TerrainChunk {
         bgl::core::AABB bounds{};
         uint32_t lod0FirstIndex{0}, lod0IndexCount{0};
         uint32_t lod1FirstIndex{0}, lod1IndexCount{0};
         bool wasLod0{false}; // 25m Hysterese gegen LOD-Flimmern!
     };
     ```
   - **Lochfreie Rand-Skirts für `LOD1`:** Füge in `LOD1` für die `4` Kanten einer Kachel jeweils alle `2` Zellen ein senkrechtes Skirt-Dreieck (`y - 1.5 m`) über duplizierte Rand-Indices/Vertizes an, sodass beim Wechsel von `LOD0` zu `LOD1` zwischen benachbarten Kacheln garantiert keine Pixellücke entsteht!
   - **Hysterese-Schwelle in `BeachTerrainPass::Render`:** `const float thr{chunk.wasLod0 ? (lod0DistM_ + 25.0f) : lod0DistM_}; chunk.wasLod0 = (distToCam - radius < thr);` → **~85k–130k statt `401k` Tris ohne jedes Popping!**

2. **`OceanPass` `8 × 8` Küsten-Tiles:**
   - Prune reine Land-Kacheln beim Build (`indexCount = 0`), Frustum-Culle verbleibende Kacheln in `Render()` → **`0` Ozean-Dreiecke** im Tunnel/Canyon!

3. **`TrackPass` Single-Buffer-Merge (`TrackPass.cpp:225-350`):**
   - Verkette alle `TrackChunk`s in **1** `mergedVb_`, **1** `mergedIb_` und **1** `mergedShadowIb_` (Offsets `firstIndex` + `baseVertex`) → Buffer-Bind exakt **1×** pro Pass!

4. **`SkidmarkPass` Dirty-Range Ring-Upload (`SkidmarkPass.cpp`):**
   - Merke `[dirtyHead, dirtyTail)` beim Einfügen neuer Quads und lade pro Frame **nur** die neuen Quads (`~1 KB` statt `~256 KB`/Frame) hoch!

#### `Perf-9` — KTX2/BC7 Textur-Kompression, Paralleles Async-Decoding & RAM/VRAM-Hygiene
> **Ziel:** Senkt Textur-VRAM & Bandbreite um **75 %**, spart **150–300 MB RAM** und hält Ladebildschirme bei 60+ FPS flüssig.

- **Betroffene Dateien:**
  - [engine/src/gpu/Pipeline.hpp](../../engine/src/gpu/Pipeline.hpp) & [PipelineScene.cpp](../../engine/src/gpu/PipelineScene.cpp)
  - [games/3d-racer/tools/assets/tex_gen.py](tools/assets/tex_gen.py) & [normalize_glb.py](tools/assets/normalize_glb.py)
  - [games/3d-racer/src/app/RacerApp.cpp](src/app/RacerApp.cpp)

1. **CPU-Pixel-Freigabe (`PipelineScene.cpp:475`):** Nach `UploadRgbaSceneTexture` + `mipBatchEnc`-Submit bei `!retainCpuImagesAfterUpload_` alle `scene.cpuImages[i].rgba` und `mipLevels[m].data` via `.swap({})` freigeben (`150–300 MB` RAM-Ersparnis!).
2. **`KTX2 / BC7` 4:1 Kompression (`tex_gen.py` `--compress-ktx2`):**
   - Prüft `shutil.which("toktx")`: falls vorhanden, erzeugt automatisch Mipmap-komplette KTX2-Texturen (`toktx --t2 --encode uastc --uastc_quality 2 --genmipmap --zcmp 5 <out>.ktx2 <in>.png`, plus `--normal_mode` für NormalMaps).
   - Nutzt bereits implementiertes `TextureDecoder::DecodeKTX2` + `UploadCompressedSceneTexture` (`BC7RGBAUnorm` / `BC7RGBAUnormSrgb` bei `caps_.supportsBC == true`) → **`1.3 MB` statt `5.3 MB` pro `1024²`-Textur inkl. Mips, `0` GPU-Mipmap-Gen-Kosten**!
3. **Background-Worker Asset-Decoding (`RacerApp.cpp:290-450`):**
   - Entkopple GLB-Parsing & Textur-Decoding in `LoadStage::TrackScene`/`SceneryProps` in ein nicht-blockierendes Future (`AsyncTrackLoadJob`):
     ```cpp
     // LoadStage::TrackScene startet Worker & pollt ohne Render-Freeze:
     if (!pendingLoadFuture_.valid()) {
         pendingLoadFuture_ = bgl::core::ThreadPool::Instance().Submit([cfg]() { return LoadSceneCpuOnly(cfg); });
         return {}; // Lade-UI rendert mit 60+ FPS weiter!
     }
     if (pendingLoadFuture_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
         return {}; // Weiterhin animierter Ladebalken
     }
     masterScene_ = pendingLoadFuture_.get(); // Jetzt GPU-Upload auf Main-Thread
     ```

---

### 4.3 Speicher-Budget, Data-Oriented Layout & WebGPU Synchronization Audit

| Subsystem | Ist-Speicher / Bandbreite (1440p) | Ziel nach `Perf-1..9` | Konkrete technische Maßnahme |
|---|---|---|---|
| **HDR + MSAA + Depth** | `4× MSAA` `RGBA16F` (`~118 MB`) + `Depth` (`59 MB`) + Split-Copy | **`2× MSAA` (`~59 MB`)** oder `1×`, **0 Split-Copies** | Smart Transmission Bypass (`Perf-5`), konfigurierbares `--msaa` |
| **Shadow Maps** | `2048×2048` `Depth32F` (`16 MB`), 3× volle Draws | **`1024² × 3` Array (`12 MB`)**, 60 % weniger Draws | `Depth32F` 2DArray + Per-Cascade Culling + Staggering (`Perf-3`) |
| **Post-Processing Pyramide** | Ungepoolte Targets + Full-Res `SSR` & `GodRays` | **RenderGraph Aliasing** + `Half-SSR` + `Quarter-GodRays` | `RenderGraph::Compile()`, `ssr_half.wgsl`, `godrays_quarter.wgsl` (`Perf-5/7`) |
| **Szenen-Texturen (40× 1024²)** | `~212 MB` VRAM (`RGBA8`) + `~180 MB` CPU-RAM | **`~53 MB` VRAM (`BC7/KTX2`)** + **`0 MB` CPU-RAM** | `KTX2/BC7` + sofortiges `.swap({})` nach Upload (`Perf-9`) |
| **Partikel (52k Slots)** | `53.248` Vertices/Frame + Fullscreen `4× MSAA` Smoke | **`DrawIndirect` (~300–2.5k)** + `Half-Res Smoke` | GPU `AliveList` (`particles_sim` + `weather_sim`) + Premultiplied Composite (`Perf-4`) |
| **Terrain / Ocean / Track** | `~510k` ungecullte Tris + 120 Track-Buffers | **`~85k–130k` Tris** + **3 gemergte Track-Buffer** | `8×8` Chunk-LOD + Küsten-Prune + Single-Buffer-Merge (`Perf-8`) |

- **WebGPU Sync-Regelwerk für Gemini Helium (Strikt einhalten!):**
  1. **Zero `WaitIdle()` / `wgpuDevicePoll(WGPU_TRUE)` im Spiel-Loop:** Weder `GpuFrameProfiler` noch `PipelineManager` noch `Context` dürfen pro Frame synchron auf die GPU warten (Ausnahmen: Startup, Resize, Shutdown, `--headless`-Screenshot).
  2. **Single `Queue::Submit()` pro Frame:** Alle Compute-Passes (`GpuCuller`, `GpuParticleSim`, `WeatherSim`, `AutoExposure`, `MipGenCompute`) und Render-Passes (`Shadow`, `ZPrePass`, `HDR`, `HalfSmoke`, `GTAO`, `Bloom`, `HalfSSR`, `QuarterGodRays`, `Tonemap`, `FXAA`) laufen über **denselben** `CommandEncoder` in exakt **einer** Submission!
  3. **Triple-Buffered Readback-Lebensdauer:** Staging-/Readback-Buffer (`GpuFrameProfiler`) rotieren über `frameIndex % 3`, `DynamicUniformRing` nutzt sauber `256 B` Alignment (`R-13`).

---

#### `Perf-10` — Pass-Level WebGPU `TimestampQuery` Profiler, `F11` Budget-HUD & 4 Qualitäts-Presets
> **Ziel:** Exakte Pass-für-Pass-Messung (`0.01 ms` ohne Wait-Stalls) in Desktop-WebGPU + einheitliche Qualitätsstufen vom Browser bis zur High-End-GPU.

- **Betroffene Dateien:** Neu `engine/src/gpu/{GpuFrameProfiler.hpp, GpuFrameProfiler.cpp}`, `engine/src/engine/{EngineCore.hpp, EngineCore.cpp}`, `games/3d-racer/src/app/{RacerApp.hpp, RacerApp.cpp, main.cpp}`, `games/3d-racer/src/render/{RacerHud.hpp, RacerHud.cpp}`.
1. **`bgl::gpu::GpuFrameProfiler` via WebGPU `TimestampQuery` (`WebGpuCommand.cpp:17,183,318`):**
   ```cpp
   class GpuFrameProfiler {
   public:
       static constexpr uint32_t kMaxScopes{12u}; // 24 Query-Indices (Begin/End)
       static constexpr uint32_t kRingSlots{3u};  // Triple-Buffered Async Readback (Frame N-2)

       core::Result<void> Initialize(rhi::Device* device);
       void Shutdown() noexcept;
       void BeginFrame(uint64_t frameIndex);
       std::optional<rhi::PassTimestampWrites> NextScopeWrites(std::string_view name);
       void ResolveFrame(rhi::CommandEncoder& encoder); // ResolveQuerySet + Copy + MapReadAsync ohne Wait!
       struct ScopeResult { std::string name; double gpuMs{0.0}; };
       [[nodiscard]] std::span<const ScopeResult> GetLastTimings() const noexcept;
       [[nodiscard]] double GetTotalGpuMs() const noexcept;
       [[nodiscard]] double GetP95GpuMs() const noexcept;
   };
   ```
   - Nur aktiv bei `caps_.supportsTimestampQueries == true`. Liest Frame `N - 2` per `MapReadAsync` (`(tEnd - tStart) * timestampPeriodNs * 1e-6`), **niemals `WaitIdle()`**!
   - Misst: `ShadowPass`, `ZPrePass`, `OpaquePBR+Track`, `Terrain+Ocean`, `Skybox`, `ParticleSim+Render`, `GTAO+Blur`, `Bloom`, `HalfSSR+GodRays+Tonemap`, `FXAA+HUD`.
   - Togglebar via **`F11`** oben rechts + strukturierter `[Perf]`-Report nach `--headless`-Benchmarks!

2. **4 Verbindliche Qualitäts-Presets (`--quality low|balanced|high|ultra` + Live-Switch im `Tab`-Menü):**
   ```cpp
   enum class QualityPreset : uint8_t { LowWasm = 0, BalancedWebGpu = 1, RealisticHigh = 2, Ultra = 3 };
   ```
   | Parameter | `Low / WASM` | `Balanced WebGPU` *(Standard)* | `Realistic High` | `Ultra` |
   |---|---|---|---|---|
   | **HDR MSAA** | `1×` (+ FXAA) | `2×` (+ FXAA) | `4×` (+ FXAA) | `4×` (+ FXAA) |
   | **Opaque `Z-Pre-Pass`** | Aus | **An** | **An** | **An** |
   | **Shadow Array (`Depth32F`)** | `3× 512²` (Stagger `1/3/6`) | `3× 1024²` (Stagger `1/2/4`) | `3× 1024²` (Stagger `1/2/3`) | `3× 1024²` (Jeder Frame) |
   | **Terrain Grid / Chunk LOD** | `256²` (`LOD0 < 240 m`) | `384²` (`LOD0 < 320 m`) | `448²` (`LOD0 < 380 m`) | `448²` (`LOD0 < 480 m`) |
   | **GTAO** | Aus | `Half-Res` | `Half-Res` | `Half-Res` |
   | **SSR & GodRays** | Aus | `Half-Res` (`16` Steps) / `Quarter` | `Half-Res` (`20` Steps) / `Quarter` | `Half-Res` (`24` Steps) / `Half` |
   | **Rauch-/Nebel-Partikel** | `Half-Res`, `4k` Cap | `Half-Res`, `8k` Cap | `Half-Res`, `16k` Cap | `Full-Res`, `16k` Cap |
   | **Auto-Exposure Intervall** | Alle `4` Frames | Alle `3` Frames | Alle `2` Frames | Jeden Frame |

3. **Neue Performance- & Partikel-Unit-Tests (Pflicht für Gate Phase 4):**
   - `RenderPassEncoderElidesRedundantBinds`, `SceneSplitsStaticAndDynamicTransformVersions`, `ShadowPassCascadesCullIndependently`, `GpuParticleDrawIndirectLayoutAndShaders` (`sizeof(GpuParticle) == 80`, alle neuen `.wgsl` Naga-clean!) sowie `TerrainAndOceanChunkCulling`.

- **Gate Phase 4:**
  ```bash
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs && \
  cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j8 && \
  ./build/Release/bgl_unit_tests && \
  ./build/Release/racer_sim_tests && \
  ./build/Release/3d_racer --backend webgpu --no-vsync --quality balanced --validation --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 600 --screenshot /tmp/racer_v5_perf_gate.png
  ```

---

## Phase 5 — Public Beta Readiness (Spiel-Loop, KI-Bremsen, Settings-UI, Grafik-Polish & `TAA`)

> **Ziel:** Verwandelt den technisch schnellen Stand nach Phase 4 in eine runde, spielerfreundliche **Public Beta** ohne Stubs, Dead-Ends, blinde KI oder fehlende Menüs.

### Aufgabe 5.1 — Vollständiger Spiel-Loop, Hauptmenü, Settings & Persistenz (`RacerApp.cpp`, `RacerHud.cpp`, `SaveManager.hpp/.cpp`, `InputRouter.cpp`, `ConfigLoader.cpp`, `RaceWorld.hpp/.cpp`)

1. **Titelbildschirm, 3D-Garage & Streckenauswahl vor Rennstart (`AppFlowState`):**
   - Füge `enum class AppFlowState : uint8_t { TitleMenu = 0, GarageSelect, TrackSelect, LoadingRace, InRace, PostRaceSummary, Settings };` in `RacerApp` ein (`--headless` & `--quick-race` überspringen das Menü direkt nach `InRace`, damit alle automatisierten Benchmarks weiter ohne Klick laufen).
   - Im Hintergrund von `TitleMenu` / `GarageSelect` kreist eine sanfte **3D-Showcase-Kamera** um das aktuell gewählte Auto auf einer beleuchteten Ausstellungsplattform (kein grauer Start-Screen!).
   - **`TrackSelect` zeigt pro Kurs:** Biom, Länge, Bestzeit, beste Drift-Punkte, verdiente Medaille (`Bronze/Silver/Gold/Platinum`) sowie **Strecken-Richtung `Forward / Reverse`**!
   - **Reverse-Layouts für alle 4 Kurse (8 Strecken sofort!):** In [`TrackDef`](src/sim/RacerTypes.hpp) `bool reverse{false};` + Hilfsfunktion `ReverseTrackDef(TrackDef&)` in [`ConfigLoader.cpp`](src/sim/ConfigLoader.cpp) (aufgerufen vor `TrackSpline::Build` nach erstem Längen-Pass oder per geschätzter Bogenlänge `L`): kehrt `controlPoints`-Reihenfolge um, negiert Querneigung (`cp.bankDeg = -cp.bankDeg`), tauscht `curbLeft ↔ curbRight` sowie `barrierLeft ↔ barrierRight`, spiegelt Boost-Pads (`sStart' = L - sEnd`, `sEnd' = L - sStart`, **`dCenter' = -dCenter`** wegen umgekehrter Tangente!) und invertiert `sectors` (`{1.0f - s1, 1.0f - s0}`) → **sofort 8 spielbare Kurse** ohne Vorzeichenfehler!

2. **Vollständiger `Grand Prix`-Modus, `Drift Attack` & Ziel-Leaderboard (P1–P6):**
   - **Standings-API in [`RaceWorld.hpp/.cpp`](src/sim/RaceWorld.hpp):** Ergänze `struct RacerStandingEntry { int32_t position; std::string name; std::string carClass; double totalProgressS; float gapSec; int32_t gpPoints; bool isPlayer; };` + `GetStandings()` sowie `std::array<int32_t, 6> gpStandingsPts_{}` (Punkte `10, 6, 4, 3, 2, 1` für alle 6 Fahrer!).
   - **Ziel-Ergebnis-Tabelle in [`RacerHud.cpp`](src/render/RacerHud.cpp#L678-L697):** Zeigt im Finish-Overlay alle **6 Teilnehmer (`P1..P6`)** aus `GetStandings()` + **4 Buttons**: `"Next Race"` (im GP durchläuft `coral_coast → alpine_ridge → red_rock_arch → bay_bridge_metro` und krönt nach Lauf 4 Gesamtsieger + Pokalstufe!) / `"Instant Restart [R]"` / `"Track Select"` / `"Main Menu"`.
   - **`Drift Attack` Fokus-Regeln:** `2` Runden (oder `150 s` Zeitlimit), sichtbare **Clipping-Zone-Markierungen** am Scheitelpunkt/Außenrand mit `+2×`-Drift-Multiplikator sowie Live-Anzeige des nächsten Medaillen-Ziels.

3. **Einstellungs-Menü (`Settings`) & Erweiterte Persistenz (`SaveManager.hpp/.cpp`, `ArcadeCar.hpp/.cpp`):**
   - Neues `struct UserSettings` + `data/settings.json` (atomar via `.tmp` + `rename` in [`SaveManager`](src/app/SaveManager.hpp)): `qualityPreset` (`Low / Balanced / High / Ultra`), `msaaSamples`, `resolutionScale` (`0.65f..1.0f`), `fullscreen`, `masterVol`, `engineVol`, `sfxVol`, `uiVol`, `manualGearbox`, `aiDifficulty` (`0..3`), `absEnabled`, `tcsEnabled`, `driftAssistEnabled` (und geänderte Tastatur-/Gamepad-Bindings in `data/controls.json`).
   - **Manuelles Schalten & Fahrhilfen (`RacerTypes.hpp`, `InputRouter.hpp/.cpp`, `ArcadeCar.cpp`):** Ergänze `bool shiftUpPressed{false}; bool shiftDownPressed{false};` in `CarControlInput`, `bool manualGearbox{false}; bool absEnabled{true}; bool tcsEnabled{true}; bool driftAssistEnabled{true};` in `CarPhysicsConfig` (oder `AssistConfig`), `ShiftUp` (`E` / Pad `RB`) & `ShiftDown` (`Q` / Pad `LB`) in `ControlsConfig` + `data/controls.json`, und erweitere `ParseKeyName` in [`InputRouter.cpp`](src/app/InputRouter.cpp#L17-L48) sauber um `"E"` → `bgl::Key::E` und `"Q"` → `bgl::Key::Q`.
   - **Erste-30-Sekunden-Onboarding & Stuck-Hilfe:** Dezent eingeblendetes Steuerungs-Spickzettel-Overlay während des allerersten Countdowns (`[WASD/Pfeile] Fahren  [Space] Drift  [Shift] Boost  [V] Kamera  [Tab/P] Menü  [Esc] Beenden`) + automatischer HUD-Hinweis `"Stuck? Press [Backspace] to Reset"`, falls `speedKmh < 8` für `> 2.5 s`.

### Aufgabe 5.2 — Intelligente KI-Rivalen (`AiRivalController.hpp/.cpp`)

1. **Kurvenbremsen verfeinern (Basis existiert seit Aufgabe 1.3):**
   - Bremspunkt- und Kurvenspeed-Faktor pro `enum class AiDifficulty : uint8_t { Easy = 0, Normal, Pro, Ace }` skalieren (`Ace` bremst später, `Easy` früher) und Trail-Braking (Bremsdruck bis Scheitelpunkt linear abbauen) ergänzen.
2. **Schwierigkeitsgrade & Echte Fahrzeugklassen-Werte:**
   - Multiplikatoren: `Easy (0.86×)`, `Normal (0.94×)`, `Pro (1.00×)`, `Ace (1.05×)`.
   - Statt nur `baseConfig` für alle Rivalen zu skalieren, lade in `RaceWorld`/`AiRivalController::Reset(std::span<const CarConfig, kNumRivals> rivalConfigs, ...)` (Default-Overload für bestehende Tests beibehalten!) für jeden KI-Rivalen seine eigene JSON (`phantom_r.json`, `apex_s.json`, `coupe.json`).
3. **Echte Überhol- & Abwehrlogik:** Seitlicher Abstandscheck in `s ± 10 m` mit sanfter Spurwahl (`smoothDamp` auf `targetLaneD`) + Verteidigung auf der Innenlinie auf den letzten `400 m`.

### Aufgabe 5.3 — Grafik-, Cockpit-, Strecken-Lesbarkeits- & UI-Polish (`gen_car.py`, `ChaseCamController`, `TrackMeshBuilder`, `pbr.wgsl`, `RacerHud`)

1. **Detailliertes Interieur, Fahrer-Ausbau & `CockpitCam`:**
   - In [`tools/assets/gen_car.py`](tools/assets/gen_car.py) & [`RacerPrefabManager.cpp#L517-L530`](src/render/RacerPrefabManager.cpp#L517-L530): Auf bestehendem `Driver_Helmet` und `Dashboard_Emissive` aufbauen — Schalensitze, Armaturenbrett mit Mittelkonsole, Überrollbügel sowie **animierte Unterarme/Handschuhe** an `Driver_Wheel_Rig` ergänzen!
   - In [`ChaseCamController.hpp/.cpp`](src/app/ChaseCamController.hpp): Ergänze 5. Ansicht **`CockpitCam`** direkt hinter der Windschutzscheibe mit realistischer Kopf-Trägheit (triggert in `RacerAudio::Update` ebenfalls `inCockpitOrHood = true`).
2. **Tunnel-IBL-Dämpfung, Light-Popping-Fix & Pfützen-Wellen:**
   - **`pbr.wgsl` Tunnel-/Innenraum-Specular-Dämpfung:** Übergebe `tunnelFactor01` in `SceneGlobals` und blende bei `car.inTunnel` das blaue Himmel-IBL weich herunter (`* mix(1.0, 0.22, tunnelFactor)`), während warme Tunnel-Deckenlichter dominieren!
   - **Weiches Ausblenden entfernter Rivalen-Lichter:** In [`RacerApp.cpp`](src/app/RacerApp.cpp#L796-L819) Scheinwerfer-Intensität mit der Entfernung über die letzten `15 m` sanft auf `0` ausfaden statt beim Wechsel der 3 nächsten Rivalen hart umzuschalten + optionale weiche 3D-Lichtkegel-Meshes vor Scheinwerfern bei Nacht/Regen.
   - **Pfützen-Spritzwellen & leichtes Schmutz-/Kratzer-Feedback:** Bei `WallHardImpact` / `CarBump` erhöht sich `visualDamage01` / `visualDirt01` auf dem Karosserie-Shader (leichte matte Kratzer/Staub im unteren Schwellerbereich bis zum Reset/Neustart).
3. **Kurven-Lesbarkeit bei Highspeed & Start-Inszenierung (`TrackMeshBuilder.cpp`, `RacerPrefabManager.cpp`, `track.wgsl`):**
   - Automatische **reflektierende/leuchtende Kurven-Chevron-Tafeln (`>>>` / `<<<`)** am Kurven-Außenrand für alle Stellen mit `|curvature| > 0.011`.
   - **Startgrid-Boxen (`P1..P6`), weiße Startlinie & Startampel-Brücke** mit `3 × 2` roten auf Grün schaltenden LED-Paaren synchron zum Countdown.
   - **Biom-spezifische Fahrbahn-Übergänge (`track.wgsl`):** Eingewehter Sand auf den Seitenstreifen in `Beach`/`Canyon`, Schneematsch in `Alpine`, abgetrocknete Ideallinie bei Regen.
4. **HUD-Aufwertung, Proximity-Radar & Credits-Screen (`RacerHud.cpp`, `MinimapPass.cpp`):**
   - **Motorsport-HUD:** Drehzahl-/Tacho-Arc (Custom-Canvas/Quad-Bogen über `UiSystem`), großer Gang-Indikator, **Proximity-Radar** um den eigenen Pfeil herum (zeigt linke/rechte/hintere Gegner im toten Winkel!).
   - **Credits-/Lizenzen-Screen** im Hauptmenü für verwendete Engine-/CC0-/CC-BY-Assets (`miniaudio`, `Poly Haven`, `Three.js`/`Khronos`).

### Aufgabe 5.4 — Temporal Anti-Aliasing (`TAA`) & Shader-Prewarm (`EngineCore.cpp`, `PostProcessPass`, `ShaderManager.cpp`)

1. **Optionales `TAA` (`taa.wgsl` + Subpixel Halton-Jitter in `Camera`):** Historien-Buffer (`RGBA16F`) + Variance-Clamping (`3×3` Nachbarschaft) beseitigt Kantenflimmern an Speichen, Leitplanken und Alpha-Nadelbäumen; im Settings-Menü zwischen `FXAA` und `TAA` wählbar (`taa.wgsl` in `ShaderManager.cpp` & `compile_shaders_spirv.mjs` einbinden!).
2. **Pipeline-/Shader-Prewarm im Ladebildschirm:** Führe in `LoadStage::ActivateWorld` 1 stummen Offscreen-Warmup-Draw mit aktiven Regen-/Boost-/Partikel-/SSR-Pipelines aus → **null erster Ruckler** beim allerersten Boost oder Tunnel-Eintritt!

### Aufgabe 5.5 — Beta Gameplay & Modus-Tiefe (`Beta-01` bis `Beta-07`)

1. **`Beta-01` Rolling Start & `2.5 s` Start-Ghosting (`RaceWorld.hpp/.cpp`, `RaceSession.hpp/.cpp`, `RacerPrefabManager.cpp`):**
   - Optionales `bool rollingStart{false}` pro Track/Session: startet beim Übergang in `Racing` bei `0.65 * topSpeed1stGear` (`~36 km/h`) während des Countdowns mit gleitendem `GO!`.
   - **Startgrid-Kollisionsschutz:** Solange `session.GetState().totalRaceTimeSec < 2.5`, überspringt `RaceWorld::Step` `ResolveCarPairCollision` zwischen Fahrzeugen (`startGhostActive = true`) und rendert überlappende Rivalen leicht transparent (`tint alpha = 0.65`) → keine Massenkarambolage in Sekunde 1!

2. **`Beta-02` Track-Limits, Anti-Cut-Erkennung & Sektor-Strafe (`RaceSession.hpp/.cpp`, `RacerHud.cpp`):**
   - In `RaceSession::Step`: Tracke `float offTrackAccumSec_` wenn `!car.isAirborne && std::abs(car.d) > curSample.width * 0.5f + 1.35f && car.speedKmh > 60.0f`.
   - Innenkurven-Abkürzung (`car.d * curSample.curvature > 0.0f` bei starkem Offset `> halfW + 1.4 m` für `> 0.65 s`):
     - Im `TimeTrial`: setzt `state_.currentLapInvalidated = true` + HUD-Banner `"LAP INVALIDATED (TRACK CUT)"` (`Ghost` & `BestLap` dieser Runde werden nicht gespeichert!).
     - Im `ArcadeRace`/`GrandPrix`: nach Warnung `0.65 s` greift `cutPenaltyTimerSec_ = 2.0f` (drosselt Boost-Aktivierung + `-20 %` Gas-Cap mit Banner `"CUT PENALTY 2.0s"`).

3. **`Beta-03` Live Sektor-/Strecken-Delta-Leiste gegen Personal Best (`GhostRecorder.hpp/.cpp`, `RacerHud.cpp`):**
   - Erweitere `GhostRecorder` beim Aufnehmen einer Best-Runde um einen kompakten Abstand-Zeit-Vektor `std::vector<float> splitTimeAt10m_` (1 Float je `10 m` Streckenlänge `s`).
   - Im HUD (`centerBannerPanel_` / unterhalb `TIME`): Berechne pro Frame `liveDeltaSec = currentLapTimeSec - ghost_.SampleTimeAtS(car.s)` und zeige eine schmale **`+/- 0.00s` Live-Delta-Leiste** (Grün wenn `< 0`, Rot wenn `> 0`), sobald eine gespeicherte Best-Runde existiert!

4. **`Beta-04` Freie Fahrzeug-Lackierung, Bremssattel-Farbe & Kennzeichen-Auswahl (`UserSettings`, `RacerPrefabManager.cpp`, `GarageSelect`):**
   - Ergänze `struct CarCustomization { glm::vec3 paintRgb{0.08f, 0.34f, 0.85f}; float metallic{0.45f}; float clearcoat{1.0f}; glm::vec3 caliperRgb{0.85f, 0.10f, 0.08f}; uint32_t presetIndex{0}; };` (6 kuratierte Lackierungen + RGB-Regler in `GarageSelect`).
   - `RacerPrefabManager::ApplyCarCustomization(Scene&, CarVisualRig&, const CarCustomization&)` klont die Material-Slots `Body_Paint` und `Caliper_Mat` instanzspezifisch beim Fahrzeug-Spawn (kein Überschreiben der KI-Rivalen!).

5. **`Beta-05` `Knockout / Eliminator` Spielmodus (`RacerTypes.hpp`, `RaceWorld.cpp`, `RaceSession.cpp`):**
   - Ergänze `GameMode::Eliminator` (5. Modus): alle `30.0 s` (oder nach jeder Runde bei `4`+ Runden) scheidet das letztplatzierte Auto (`pos == aliveCount`) mit Blink-Warnung `5..0 s` + SFX aus (`RacerEntity::eliminated = true`, bremst sanft aus und wird transparent ausgeblendet); fällt der Spieler auf den letzten Platz beim Timer `0.0`, endet das Rennen als `"KNOCKOUT!"`.

6. **`Beta-06` Post-Race Instant-Replay (`20 s` TV-Streckenkameras) (`RaceWorld.hpp/.cpp`, `RacerApp.cpp`, `ChaseCamController.cpp`):**
   - Speichere für Spieler + 5 Rivalen pro Frame (gedrosselt auf `20 Hz`) die letzten `400` Posen in einem Ringbuffer (`ReplayFrame { float timeSec; std::array<ReplayCarPose, 6> cars; }`).
   - Neuer Button `"Watch Replay"` im Finish-Overlay wechselt in `ReplayPlayback`: spielt die letzten `20 s` mit automatischen **TV-Trackside-Kameras** (platziert alle `90 m` erhöht an der Kurvenaußenseite mit `LookAt(playerPos)` + dynamischem Zoom), steuerbar mit `[Space]` Pause / `[Esc/Tab]` Zurück!

7. **`Beta-07` Dynamischer 4-Phasen-Wetterwechsel & Streckenabtrocknung (`RaceWorld.hpp/.cpp`, `RacerApp.cpp`):**
   - Nutze das bereits vorhandene `RaceWorld::SetDynamicWeather(true)` ([`RaceWorld.hpp`](src/sim/RaceWorld.hpp#L48)) mit einem Optionstoggle `"Weather: Dynamic"`: über `180 s` Rennzeit durchläuft `weatherWetness_` eine sanfte Kurve (`0.0 Dry → 0.45 Drizzle → 1.0 Heavy Storm → 0.25 Drying`).
   - Kopple in `RacerApp::Run()` Himmelszenith, Wolkenbedeckung (`skybox_.SetProceduralStyle`), `RainLens`, `SSR`-Intensität (`0.22..0.72`) und `weatherParticles_`-Dichte live an `world_.GetWeatherWetness()`!

### Aufgabe 5.6 — Beta Grafik, Kamera & Welt-Immersion (`Beta-08` bis `Beta-14`)

8. **`Beta-08` Pfützen-Verdrängungsspuren & Spritzringe (`SkidmarkPass.cpp`, `skidmark.wgsl`):**
   - Ergänze `SkidVertex` um `float mode` (`0.0 = Gummiabrieb`, `1.0 = Wasserverdrängungsspur`). Wenn `rainLevel > 0.25f && !car.isAirborne`, emittieren alle 4 Reifen eine matte, leicht aufgehellte Trockenspur (`alpha = 0.38`, schnelleres Ausfaden nach `4.5 s`), plus 2 expandierende Wasser-Wellenringe (`typeId = 2`) beim `PuddleSplash`-Event.

9. **`Beta-09` Stufenlose Bremsscheiben-Glut (`800 K → 1400 K`) (`RacerPrefabManager.cpp`, `ArcadeCar.cpp`):**
   - Ersetze binäres `rig.brakeGlows[i]->visible = (brakeHeat01 > 0.25f)` ([`RacerPrefabManager.cpp#L544`](src/render/RacerPrefabManager.cpp#L544)) durch dynamische Emissiv-Faktor-Steuerung am geklonten Bremsscheiben-Material (`emissiveFactor = clamp((brakeHeat01 - 0.18f) * 3.8f, 0.0f, 3.2f) * vec3(1.0, 0.28, 0.06)`), gekoppelt mit exponentiellem Abkühlverhalten im `ArcadeCar`.

10. **`Beta-10` Animierte Strecken-Flaggen & Tribünen-Kamerablitze (`pbr.wgsl`, `RacerPrefabManager.cpp`, `RacerApp.cpp`):**
    - Versehe `start_arch`/`grandstand`/Kurvenposten-Flaggen in `gen_*_props.py` mit dem bestehenden Wind-Flag (`flags & 67108864u`), sodass Banner & Fahnen im Fahrtwind flattern.
    - Bei `NightNeon`: spawne in `RacerApp::AnimateScenery` alle `0.6–1.4 s` zufällige kurzlebige (`0.07 s`) weiße Kamera-Blitzlicht-Sprites (`SpriteRenderer`) auf den Tribünen-Nodes (`grandstand.glb`)!

11. **`Beta-11` Dynamischer Fahrzeug-Kontaktschatten unter allen 6 Autos (`SkidmarkPass.cpp` oder `TrackPass` Decal-Batch):**
    - Zeichne pro sichtbarem Auto ein weiches, radial verlaufendes Kontakt-AO-Quad bei `car.trackGroundY + 0.020 m` (rotiert mit `car.yawRad`), das in Tunneln/unter Brücken Bodenhaftung garantiert und sich bei Sprüngen (`car.carY - car.trackGroundY > 0.05 m`) proportional verbreitert und ausfadet (`alpha = exp(-airHeight * 1.4f)`).

12. **`Beta-12` Geschwindigkeitsabhängige Windschutzscheiben-Tropfen & Scheibenwischer-Wischfeld (`PostProcessPassRender.cpp`, `tonemap.wgsl`):**
    - Erweitere `PostProcessExtraUniforms` um `rainMotionParams = {wetness, speed01, inTunnel01, wiperAngleNorm}`:
      - Bei `inTunnel01 > 0.5`: neue Regentropfen frieren ein & fließen ab,
      - Mit steigendem `speed01`: vertikale Gravitation kippt nach oben/außen (realistisches Ablaufen am Glas über `110 km/h`),
      - In `CockpitCam` löscht der Bogen um `wiperAngleNorm` vorhandene Tropfen dynamisch weg!

13. **`Beta-13` Kamera-Tunneldecken-Kollision & Adaptive Komprimierung (`ChaseCamController.cpp`):**
    - In `ChaseCamController::Update`: Wenn `sample.isTunnel`, senke `desiredEye.y` sanft via `SmoothMin` auf `min(..., sample.pos.y + 3.25f)` und verkürze `chaseDistM` leicht (`* 0.86f`), sodass auch `ChaseFar` in Tunneln und Brückenunterführungen niemals durch die Decke clippt.

14. **`Beta-14` Nacht-Straßenlaternen- & Startampel-Halos (`SpriteRenderer`, `RacerApp.cpp`):**
    - Sammle im Umkreis von `140 m` vor der Kamera die bis zu `12` nächsten Straßen-/Tunnel-Laternenpositionen und zeichne dort weiche, additive `SpriteRenderer`-Halos (`radius = 1.6 m`, `alpha = 0.22`) bei `NightNeon`/`Rain` — verleiht Nachtrennen Tiefe ohne globalen Bloom hochzuschrauben!

### Aufgabe 5.7 — Beta UX, Audio-Polish, Accessibility, Resilienz & Telemetry (`Beta-15` bis `Beta-20`)

15. **`Beta-15` Untergrund-Haptic-Texturierung & Auto-Input-Prompt-Switch (`HapticMixer.hpp/.cpp`, `InputRouter.hpp/.cpp`, `RacerHud.cpp`):**
    - Ergänze `float rumbleStrength{0.85f};` in `UserSettings` & `HapticMixer::SetStrength(float)`. Füge Untergrund-Feedback hinzu (körniges `30 Hz`-Schotter-Rattern bei Runoff, niederfrequentes `14 Hz`-Wummern beim Aquaplaning in tiefen Pfützen).
    - `InputRouter::GetActiveDeviceHint()` liefert `"Keyboard"` vs. `"Gamepad"` je nach letzter aktiver Eingabe; `RacerHud` tauscht Tasten-Labels automatisch (`[Space]/[W]` ↔ `[A]/[RT]`).

16. **`Beta-16` Minimap-Upgrades (`MinimapPass.cpp`, `minimap.wgsl`): Sektor-Farben, Boost-Pads & Positions-Delta:**
    - Färbe S1/S2-Übergänge und Ziellinie klar markiert auf dem Spline, zeichne cyan Boost-Pad-Striche direkt auf die Minimap, skaliere den Zoom geschwindigkeitsabhängig (`120 m` langsam → `195 m` Highspeed) und blende bei Positionswechsel `▲ +1` / `▼ -1` für `1.2 s` am Positions-Label ein.

17. **`Beta-17` Barrierefreiheit: Farbenblinden-Modi, HUD-Skalierung & `KM/H`/`MPH`-Umschaltung (`RacerHud.cpp`, `MinimapPass.cpp`):**
    - In `UserSettings`: `hudScale` (`0.85f..1.25f`), `useMph` (`true`: `* 0.621371f` + `"MPH"`), und `colorblindPalette` (`Standard`, `Deuteranopia`, `Tritanopia`) für Split-Banners, Boost-Bar und Minimap-Gegnerfarben.

18. **`Beta-18` Erste-Start GPU-Auto-Detect & Frame-Time-Schutz (`RacerApp.cpp`, `EngineCore.cpp`):**
    - Falls `data/settings.json` beim Start fehlt: Wähle automatisch anhand `device->GetAdapterName()` & `caps_.supportsTimestampQueries` ein passendes Start-Preset (`SwiftShader/llvmpipe/Intel UHD` → `LowWasm` oder `BalancedWebGpu`; dedizierte GPU → `BalancedWebGpu`/`RealisticHigh`).
    - Übersteigt `gpuTotalMs > 28.0 ms` für `120` zusammenhängende Frames (kein Pause/Laden), schaltet das Auto-Tuning optional 1 Qualitätsstufe herunter und informiert per Toast (`"Performance adjusted to Balanced"`).

19. **`Beta-19` In-Game Beta-Diagnose-Report (`[F9]`) (`RacerApp.cpp`):**
    - Tastendruck `F9` (oder Button `"Save Bug Report"` im `Tab`-Menü) erstellt atomar einen Ordner `logs/beta_report_<timestamp>/` mit:
      - `screenshot.png` (via `SaveScreenshotPng`),
      - `state.json` (Track, Auto, Preset, Adapter, WebGPU/Vulkan, `car.{s,d,speedKmh,fps}`, `GpuFrameProfiler`-Timings + `AudioStats`),
      - Kopie der aktuellen `bgl.log` (letzte 250 Zeilen) + UI-Toast `"Bug Report saved!"`.

20. **`Beta-20` Dynamische Renn-Audio-Dramaturgie & Strecken-Musik (`RacerAudio.hpp/.cpp`, `SoundEngine.hpp/.cpp`):**
    - Verknüpfe `SoundEngine` (Aufgabe 3.4) mit Renn-Momenten:
      - Steigender **Countdown-Spannungs-Ton** (`3-2-1`) + druckvoller **Final-Lap-Stinger**,
      - Weiches `AudioBus::Engine`/`Sfx` Low-Pass-Sweeping beim Ein-/Ausfahren in Tunnel & unter Brücken + **Finish-Fanfare + Siegerehrungs-Ambience**,
      - Optionale gestreamte Musik (`AudioBus::Music`, pro Biom eigene Spur oder Loop, direkt per **`[M]`** stummschaltbar + Lautstärkeregler in `Settings`).

- **Gate Phase 5:**
  - Ergänze 5 Unit-Tests (`ReverseTrackPreservesBoostPadsAndBarriers`, `GrandPrixScoresAndAdvancesFourRounds`, `AiDifficultyAndManualGearboxWork`, `TrackCutInvalidatesTimeTrialLapAndWarns`, `GhostDeltaAt10mSamplesMonotonically`).
  ```bash
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node engine/scripts/compile_shaders_spirv.mjs --check && \
  NAGA_WASM_PATH=/tmp/naga_tools/node_modules/naga-wasm/dist/node.js node games/3d-racer/tools/compile_racer_shaders.mjs && \
  cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j8 && \
  ./build/Release/racer_sim_tests && \
  ./build/Release/bgl_unit_tests
  ```

---

## Phase 6 — Vollständige Gesamt-Verifikation, Performance-Benchmarks & Public-Beta-Abnahme

```bash
# 1. Architektur- & Shader-Sync-Checks
python3 engine/scripts/check_layering.py && \
python3 engine/scripts/check_shader_sync.py && \

# 2. Komplett-Build + alle Tests (Phase 1 Physik + Phase 3 Audio + Phase 4 Perf/Indirect-Particles + Phase 5 Reverse/KI-Braking/GP/TAA)
cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j8 && \
./build/Release/racer_sim_tests && \
ctest --test-dir build/Release --output-on-failure -R "RacerSmoke|TrackSpline|ArcadeCar|RaceSession|AiRivals|GhostRecorder|Airborne|H5Features|LayeringCheck|ShaderSyncCheck|AllUnitTests" && \

# 3. WebGPU Headless Performance Benchmark (mit --no-vsync / Timestamp Profiler Log über 600 Frames!)
./build/Release/3d_racer --backend webgpu --no-vsync --validation --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 600 --screenshot /tmp/racer_v5_webgpu_perf_beach.png && \

# 4. Headless Visuelle Abnahme — PRIMÄR WEBGPU (+ Validation!) über alle 4 Biome, Nacht+Regen, Drift-Rauch/Funken & Vulkan-Gegenprobe
./build/Release/3d_racer --backend webgpu --validation --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 25 --screenshot /tmp/racer_v5_webgpu_beach_start.png && \
./build/Release/3d_racer --backend webgpu --validation --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 260 --screenshot /tmp/racer_v5_webgpu_beach_action.png && \
./build/Release/3d_racer --backend webgpu --validation --track data/tracks/coral_coast.json --car data/cars/coupe.json --weather rain --time night --headless --frames 180 --screenshot /tmp/racer_v5_webgpu_night_rain.png && \
./build/Release/3d_racer --backend webgpu --validation --track data/tracks/alpine_ridge.json --car data/cars/apex_s.json --headless --frames 220 --screenshot /tmp/racer_v5_webgpu_alpine.png && \
./build/Release/3d_racer --backend webgpu --validation --track data/tracks/red_rock_arch.json --car data/cars/phantom_r.json --headless --frames 220 --screenshot /tmp/racer_v5_webgpu_canyon.png && \
./build/Release/3d_racer --backend webgpu --validation --track data/tracks/bay_bridge_metro.json --car data/cars/coupe.json --headless --frames 220 --screenshot /tmp/racer_v5_webgpu_city.png && \
./build/Release/3d_racer --backend vulkan --track data/tracks/coral_coast.json --headless --frames 25 --screenshot /tmp/racer_v5_vulkan_sanity.png
```

### Verbindliche Abnahme- & Performance-Gates (für Gemini Helium)
1. **WebGPU Validation & Parity:** Null `WebGPU uncaptured error` / `WGSL validation error` in den Logs über alle WebGPU-Läufe; saubere Parität zum Vulkan-Sanity-Shot.
2. **Performance-Zielwerte (`--backend webgpu` auf Desktop-GPU bei `1080p/1440p` Balanced Preset):**
   - CPU Frame-Vorbereitung (`Update + Culling + Encode`): **`< 1.8 ms`** (Zero Heap-Churn in Render-Loop, 1 `Submit()` pro Frame).
   - GPU ShadowPass: **`<= 1.2 ms`** (dank Per-Cascade Culling & Staggering).
   - GPU Post-Process (GTAO + Bloom + Half-Res SSR + Tonemap + FXAA/TAA): **`<= 2.2 ms`**.
   - **Gesamt-GPU-Framezeit:** **`< 6.9 ms`** (**`>= 144 FPS` Ziel** bei `Balanced WebGPU`, **`>= 100 FPS`** bei `Realistic High` `4× MSAA`).
3. **Realistische GPU-Partikel:** Im Action-/Regen-Screenshot (`read_file` Sichtprüfung!) deutlich sichtbare, sonnen-/scheinwerfer-beleuchtete volumetrische Drift-/Staub-Wolken (keine flachen Kreise!), realistische Diffusor-Regengischt & weiß-orange glühende Schwarzkörper-Funken; `GpuParticleSystem` nutzt nachweislich `DrawIndirect` ohne tote Instanz-Vertices (`particles_sim` + `weather_sim`).
4. **High-Poly-Fahrzeuge, Natur & Realismus:** Class-A-Karosserie ohne Block-Anbauteile, geschlossene Radhäuser, CNC-Speichenfelgen & Reifenprofil, echte Scheibenspiegelung, **karmesinrote** Rückleuchten, dezenter sauberer Bloom ohne Milchschleier, Alpha-Blattschatten (`MASK`) an Palmen/Tannen/Laubbäumen, verwitterte Betonwände, W-Profil-Leitplanken, Kurven-Chevrons & Tunnel-IBL-Dämpfung.
5. **Fluidität & Fullscreen/ESC:** Perfekte Ausrichtung von Auto, Rädern, Skidmarks und `SmoothDamp`-Kamera im Action-Shot (`260` Frames). Verifiziere im Code/Test, dass Fullscreen + WebGPU-Default + Titelmenü ohne `--windowed`/`--headless`/`--backend`/`--quick-race` greifen und `SDLK_ESCAPE` jederzeit sauber beendet.
6. **Audio-Engine-Features & WebAudio-Parity:** Alle `SoundEngineTest`-Fälle (`BusRoutingAndDucking`, `PreloadAndOneShotPolyphony`, `DopplerAndSpatialParamsClamping`, `ReverbAndFilterStateSafety`) bestehen; `UpdateListener` übergibt `up + velocity`, `ma_sound_init_copy` verhindert Disk-I/O während der Fahrt, Tunnel-Reverb nutzt DSP-Delay statt `+22 %`-Pitch-Hack, und `BGL_ENABLE_AUDIO` lässt sich sauber mit `EMSCRIPTEN`/WASM konfigurieren.
7. **Public-Beta-Flow-Check:** Start im **Fullscreen-Titelmenü** → Auto-/Streckenwechsel (`Forward` & `Reverse`) → Settings speichern/neu laden → KI bremst sauber vor Haarnadeln (`racer_sim_tests`) → Komplettes 3-Runden-Rennen / 4-Lauf-Grand-Prix → Ziel-Leaderboard (`P1..P6`) → sauberer Exit über `ESC`.
