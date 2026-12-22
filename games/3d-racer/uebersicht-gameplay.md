# Übersicht: 3D Arcade Racer — Gameplay-, Strecken- & Produkt-Konzept

**Rolle des Dokuments:** Menschliches **Übersichts- & Design-Dokument** (Vision, Spielgefühl, Strecken, Meilensteine & Track-Datenformat)  
**Status:** Konsolidierte Spezifikation für Prototyp v0.1 (*Coral Coast Loop*) + Ausbau v0.2–v0.4  
**Verwandte Dokumente:** [`ai-instructions-grafik-sound.md`](ai-instructions-grafik-sound.md) (AI-Instructions: Grafik, Render-Passes, Shader, Assets, HUD, Sound) · [`ai-instructions-game-engine.md`](ai-instructions-game-engine.md) (AI-Instructions: Engine-Patches, Sim-Kern, Runtime, Optimierungen)  
**Zielbilder:** [`image.png`](image.png) (Beach) · [`image copy.png`](image%20copy.png) (Alpine) · [`image copy 2.png`](image%20copy%202.png) (Canyon) · [`image copy 3.png`](image%20copy%203.png) (Coastal City)

---

## 1. Vision, Design-Säulen & Spielmodi

* **Sub-Genre:** High-Speed **3D Drift-Arcade-Racer** (*Ridge Racer* × *OutRun*) — Fokus auf **Flow**, weite kontrollierte Drifts, spürbare Boost-Kicks, sonnige Postkarten-Strecken und **`0 ms` Instant-Restart**.
* **Drei Design-Säulen:**
  1. **Sofort zugänglich, tief zu meistern:** Nach 10 Sekunden fährt jeder saubere Drifts; Bestzeiten verlangen optimales Boost-Management, **Drift-Switch-Ketten (`×2`–`×5`)**, knappe **`CLOSE!`**-Linien an der Bande und **`CURB!`**-Scheitelpunkte.
  2. **Maximale Lesbarkeit bei `235–295 km/h`:** Breite Fahrbahn (`14 m`), kontrastreiche Linien/Curbs/türkis-weiße Betonbanden, auto-platzierte **Chevron-Schilder** nach Kurvenkrümmung, dunkle Gummi-Ideallinie und weite Streckensicht.
  3. **Belohnendes Risiko-Reward:** Tiefer (`18°–40°`) und näher an der Bande driften lädt **`DRIFT +PTS`** und den cyanfarbenen **`BOOST`**-Balken schneller auf.
* **Spielmodi:**
  * **v0.1 Prototyp — Time Trial (3 fliegende Runden):** 1 Fahrzeug (*Azure GT Coupe*), *Coral Coast Loop*, 3 Sektor-Checkpoints, Live-Split-Deltas, Drift-Punkte, Bestzeit-Speicherung (`records.json`) & Instant-Restart (`R`).
  * **v0.2–v0.4 Ausbau:** **Ghost Car** (Bestzeit-Hologramm), **Drift Attack**, **Arcade Race** (3–7 KI-Gegner + Slipstream), **4-Biom-Grand-Prix** + Sunset-/Night-Neon-Varianten.

---

## 2. Core Game Loop & Rennablauf

```text
[Spielstart → direkt auf Startgerade (s = 2.0 m), Auto in Startposition]
        │
        ▼
[3 – 2 – 1 – GO! Countdown (2,7 s)]
   • Start-Boost-Mechanik: Gas im Fenster [-0.25 s .. +0.08 s] um "GO!"
     → Start-Boost (+22 km/h Impuls + orange Backfire-Flamme + Haptik + Turbo-Knall!)
        │
        ▼
[Runde 1/3 → Runde 2/3 → Runde 3/3]
   ├── Gerade / S-Kurve: Speed bis 235 km/h aufbauen, Ideallinie anvisieren
   ├── Kurven-Eingang: Brake-Tap / Lift-Off / Drift-Taste → Heck schwingt weich ein
   ├── Active Drift: 18°–40° Winkel halten, gegenlenken zum Öffnen, Qualm + Funken + DRIFT +PTS ↑ + BOOST ↑
   ├── Kurven-Ausgang:
   │     ├── Sauberer Exit → Punkte banken + Exit-Boost (Mini / Super / Ultra)
   │     └── Gegenkurve binnen 0.85 s → Drift-Switch! Multiplikator steigt (×1 → ×2 → ... → ×5)
   ├── Gerade / Boost-Pad: Cyan-BOOST zünden (Shift / Cross / R1) → 295 km/h + FOV 78° + Nitro-Flamme
   └── Sektor 1 (33 %) / Sektor 2 (66 %) / Ziel (100 %): Split-Delta (-0.42s grün / +0.18s rot)
        │
        ▼
[Zieleinlauf (nach Runde 3)]
   • Ziel-Banner: Gesamtzeit, Rundenzeiten 1–3, Bestzeit-Badge (NEW RECORD!), Gesamt-Drift-Score
   • Kamera schwenkt sanft in den Chase-Orbit um das ausrollende Coupé
        │
        └──► Instant-Restart [R / Start] (0 ms Reset zurück auf Countdown!)
```

---

## 3. Fahrgefühl, Drift-Mechanik & Ökonomie

* **Geschwindigkeiten & 6-Gang-Automatik:** Normal `235 km/h` (`0→100` in `~2,6 s`), Nitro-Boost `295 km/h`; 6-Gang-Schwellen `[55, 98, 142, 188, 232, 295] km/h` (`-8 km/h` Hysterese).
* **Drift-Auslöser (`>= 90 km/h` & `|steer| >= 0.35`):** **Brake-Tap** (`S`/`L2`), **Gas-Lift** oder **Drift-Taste** (`Space`/`L1`/`Square`).
* **Im `ActiveDrift`:** Einlenken zieht Winkel bis `40°` nach innen; Gegenlenken öffnet weich auf `15°–20°` ohne Abbruch (Countersteer-Assist verhindert Spin-Out); `~92 %` Speed-Erhalt.
* **Drift-Switch:** Neue Initiation in Gegenrichtung binnen `0.85 s` erhöht Combo (`×1 → ×5`).
* **Exit-Boost-Tiers:** **Mini** (`0.6–1.49 s`: `+12 km/h`, `0.40 s`, `+4 %` Boost), **Super** (`1.5–2.79 s`: `+22 km/h`, `0.70 s`, `+8 %`), **Ultra** (`>= 2.80 s`: `+32 km/h`, `1.00 s`, `+14 %`).
* **Banden-Kollision (`WallSlide`):** Weicher Streifer (`<= 25°`, `6 %/s` Speedverlust, Combo bleibt, `< 1.4 m` = **`CLOSE! +350`**) vs. harter Einschlag (`> 25°`, `× 0.65` Speed, **`COMBO LOST`**).
* **Cyan-Boost-Tank (`3 Segmente = 100 %`):** Lädt durch Driften (`16 %/s` Basis), **`CLOSE!` (`+50 %` Laderate)**, **`CURB!` (`+25 %` Laderate, `+150 PTS`)**, Exit-Boosts und **Boost-Pads (`+20 %` + `0.8 s` Schub)**. Zündbar ab `33.3 %`, Verbrauch `18.5 %/s`.

---

## 4. Steuerung & Kamera-Erlebnis

| Aktion | Gamepad (DualSense / Xbox, `0.12` Deadzone) | Tastatur |
| :--- | :--- | :--- |
| **Lenken** | Linker Analog-Stick (`X`) | `A` / `D` oder `←` / `→` *(Ramp-Shaping)* |
| **Gas / Bremse** | `R2` / `L2` (analog, `0.05` Trigger-DZ) | `W`/`↑` / `S`/`↓` |
| **Drift (direkt) / Nitro** | `L1` oder `Square` / `R1` oder `Cross` | `Leertaste` / `Shift` |
| **Blick zurück / Cam-Mode (v0.2+)** | `Triangle` / `Y` | `C` / `V` (`H` Photo-Mode) |
| **Auto-Reset / Instant-Restart** | `Circle` / `Options` (`L3+R3`) | `Backspace` / `R` |
| **Pause / Dev-Overlays** | `Options` | `Esc` · `F3` (Telemetrie) · `F4` (Tuning) · `F5` (Reload) |

* **Chase-Cam:** Folgt geglättet dem Geschwindigkeitsvektor (`70 %` $\theta$ + `30 %` Spline-Tangente), `FOV` `60° → 68° → 78°` im Boost, Roll `±2.5°`, Screen-Shake & DualSense-Rumble (`Curb`, `Drift`, `Boost`, `WallImpact`).
* **Anti-Shortcut & Splits:** 3 Pflicht-Tore (`33 %`, `66 %`, `100 %`), `WRONG WAY!` ab `> 0.6 s` Falschfahrt, Sektor-Deltas für `2.5 s`.

---

## 5. Strecken-Design *Coral Coast Loop* (v0.1) & `tracks/*.json` Schema

### 5.1 Layout *Coral Coast Loop* (`~2,15 km`, Rundenzeit `~48–55 s`)

| Abschnitt | Bogenlänge `s` | Breite / Banking | Curbs / Banden | Fahrgefühl & Zweck |
| :--- | :---: | :---: | :--- | :--- |
| **1. Beach Promenade Straight** | `0 – 340 m` | `15 m` / `0°` | Keine Curbs / `ConcreteCyanWhite` | Start/Ziel-Portal, Palmenallee, Start-Boost & High-Speed bis `235 km/h` |
| **2. Lighthouse Sweeper (R → L)** | `340 – 880 m` | `14 m` / `+6° → -5°` | Innen-Curbs + Chevrons | Lange Küstenkurve mit Blick auf Strand, Schirme, Brandung & Leuchtturm — erster `2,8 s` **Ultra-Drift** |
| **3. Cliffside Ascent & S-Switch** | `880 – 1420 m` | `12.5 m` / `±4°`, `+18 m` Anstieg | Curbs beidseitig, Chevrons | Rechts-Links-Rechts-Kombi entlang Ocker-Klippen → **Drift-Switch-Combo (`×3–×4`)** + `CLOSE!` |
| **4. Sunset Drop & Bay Chicane** | `1420 – 2150 m` | `14.5 m` / `-18 m` Gefälle | Innen-Curbs + **Boost-Pad `1680 m`** | Abfahrt auf Meereshöhe → Boost-Pad + Nitro mit `295 km/h` über Ziel! |

### 5.2 Verbindliches JSON-Schema `data/tracks/coral_coast.json` (für `S1` / `R1–R6`)

```json
{
  "id": "coral_coast",
  "name": "Coral Coast Loop",
  "biome": "beach",
  "theme": {
    "skyZenith": [0.10, 0.40, 0.88],
    "skyHorizon": [0.58, 0.83, 0.96],
    "cloudCoverage": 0.48,
    "fogColor": [0.72, 0.87, 0.95],
    "fogStartM": 140.0,
    "fogDensity": 0.0011,
    "fogMaxBlend": 0.88,
    "sunAzimuthDeg": 38.0,
    "sunElevationDeg": 42.0,
    "hasOcean": true,
    "oceanLevelY": 0.0
  },
  "controlPoints": [
    {
      "pos": [0.0, 2.2, 0.0],
      "width": 15.0,
      "bankDeg": 0.0,
      "curbLeft": false,
      "curbRight": false,
      "barrierLeft": "ConcreteCyanWhite",
      "barrierRight": "ConcreteCyanWhite",
      "isElevatedBridge": false
    }
  ],
  "boostPads": [
    { "sStart": 1672.0, "sEnd": 1684.0, "dCenter": 0.0, "halfWidth": 1.6 }
  ],
  "sectors": [0.33, 0.66],
  "landmarks": [
    { "prefab": "lighthouse.glb", "pos": [280.0, 14.0, -420.0], "yawDeg": 25.0, "scale": 1.0 },
    { "prefab": "start_arch.glb", "s": 0.0, "d": 0.0, "alignToTrack": true }
  ],
  "propZones": [
    { "sMin": 320.0, "sMax": 900.0, "side": "right", "dOffsetMin": 12.0, "dOffsetMax": 45.0, "prefabs": ["umbrella_a.glb", "umbrella_b.glb", "lounger.glb"], "spacingM": 24.0 },
    { "sMin": 0.0, "sMax": 2150.0, "side": "both", "dOffsetMin": 9.5, "dOffsetMax": 22.0, "prefabs": ["palm_a.glb", "palm_b.glb"], "spacingM": 28.0 },
    { "sMin": 340.0, "sMax": 1420.0, "side": "outerCurve", "curvatureThreshold": 0.012, "dOffsetMin": 8.2, "prefabs": ["chevron_sign.glb"], "spacingM": 18.0 }
  ],
  "minimapContextRoads": [
    [[-120.0, -180.0], [-40.0, -210.0], [60.0, -240.0]]
  ]
}
```
*(Hinweis für `S1`/`R1`: `coral_coast.json` bekommt 18–24 ausgearbeitete Kontrollpunkte mit Gesamt-Bogenlänge `~2150 m`, Steigung bis `+20 m` auf der Klippenseite und offener Ost-/Südküste bei `Y = 0` für Strand & Ozean.)*

---

## 6. Alle 4 Biome & Ausbau-Roadmap (v0.2–v0.4)

| # | Streckenname | Zielbild | Länge / Rundenzeit | Gameplay-Besonderheit |
| :-: | :--- | :--- | :---: | :--- |
| **1** | **Coral Coast Loop** *(v0.1)* | [`image.png`](image.png) | ~2,15 km / 48–55 s | Weite Küsten-Drifts, leichter Höhenzug |
| **2** | **Alpine Ridge Pass** | [`image copy.png`](image%20copy.png) | ~2,4 km / 55–65 s | Steigungen/Gefälle, Haarnadeln, `Airborne`-Kuppen |
| **3** | **Red Rock Archway** | [`image copy 2.png`](image%20copy%202.png) | ~2,3 km / 50–60 s | Schmale Canyon-Passagen (`CLOSE!`), Felsbogen-Unterfahrt |
| **4** | **Bay Bridge Metro** | [`image copy 3.png`](image%20copy%203.png) | ~2,6 km / 58–68 s | High-Speed-Viadukt (`isElevatedBridge`), 90°-Hafenkurven |

* **v0.2–v0.4 Features:** 3 Fahrzeugklassen (*Azure GT*, *Apex S*, *Phantom R*), Multi-Cam (`ChaseClose/Far`, `BumperCam`, `PhotoMode`), Ghost Car, Spline-KI + Arcade-Bump + Windschatten (`< 28 m` → `+15 km/h`), `Airborne`-Sprünge, Sunset & Night-Neon, Auswahl-/Pause-Menü (`Esc`).

---

## 7. Meilensteine (`M0 → M6`) & Architektur-Entscheidungen

| Meilenstein | Inhalt | Done-Kriterium |
| :--- | :--- | :--- |
| **M0: Engine-Vorbereitung** | `E1–E5`, `E7`, `UI-1..3`, `WGPU-1a..c`, `3d-racer` CMake + `racer_sim_tests` | Alle Engine-Checks (`compile_shaders_spirv.mjs`, `check_layering.py`, `check_shader_sync.py`, `ctest`) grün |
| **M1: Fahrbare 3D-Teststrecke** | `TrackSpline`, `TrackMeshBuilder`, `TrackPass`, Blockout-Coupé (4 animierte Räder + Cyan-LEDs), `NormalGrip` + `WallSlide`, `ChaseCam`, `R`-Restart, `--headless` | Fehlerfreie 3D-Fahrt inkl. Steigung & Banking; `racer_sim_tests` grün |
| **M2: Drift & Boost** | Drift-FSM, Countersteer-Assist, Exit-Boosts, 3-Segment-Boost, `DRIFT +PTS` + Switch-Combos, Boost-Pads, FOV/Roll, Rumble | Kontrollierbare Drifts; S-Kurven-Switches erhöhen Multiplikator |
| **M3: *Coral Coast Loop*-Look** | `BeachTerrainPass`, `OceanPass` (2–3 Brandungswellen), Blender-Generatoren (`gen_car.py`, `gen_beach_props.py`), Instancing + Wind, `OnRenderShadow` Banden-Schatten, Beach-Preset | Küsten-Panorama nah an [`image.png`](image.png); **60 FPS** (Vulkan & WebGPU) |
| **M4: Loop, HUD, VFX & Audio** | Countdown + Start-Boost, 3 Runden + Sektor-Deltas + `records.json`, `RacerHud` (skewed Boost-Bar) + runde `MinimapPass`, `SkidmarkPass`, `RacerVfx`, `RacerAudio` (`gen_racer_audio.py`) | Vollständiger Time-Trial-Loop mit vollem audiovisuellen Feedback |
| **M5: Tooling, Ghost & Polish (v0.2)** | `F4` Live-Tuning, `F5` Track-Reload, Ghost Car, Multi-Cam (`V`/`H`), 2-Kaskaden-CSM, `WGPU-1d/2`, Soft-Particle-Depth-Fade | Bestzeit-Hologramm jagbar; schnelles Iterieren |
| **M6: 4-Biom-Tour & KI (v0.3–v0.4)** | Biome #2–#4, `Airborne`, Arch-Clamp, Spline-KI + Slipstream, 3 Klassen, Sunset/Night-Neon, Pause-Menü, optional WASM | Alle 4 Welten inkl. KI & Tageszeiten spielbar |

**Festgelegte Baseline (`F1–F9`):** Native Desktop (Vulkan 1.3 & `wgpu-native`) zuerst, WASM später (`F1`); `3d-racer/` via `BUILD_RACER` in Root-`CMakeLists.txt` (`F2`); prozedurale Runtime-Strecken aus JSON (`F3`); natives `bgl::ui` + `MinimapPass` (`F4`); eigener `TrackPass` statt `COLOR_0` in `core::Vertex` (`F5`); Soft Comic-PBR ohne Ink-Outlines (`F6`); Blender 5.0.1 Generatoren ab M3 (`F7`); genau 3 konsolidierte Markdowns (`F8`); Biom-Reihenfolge Beach → Alpine → Canyon → City (`F9`).
