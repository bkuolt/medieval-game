# 3D Arcade Racer — Technischer Masterplan v0.4 (Reviewed & Erweitert)

> **Status:** Unabhängig gegen die aktuelle Codebasis geprüft und präzisiert ([`EngineCore.cpp`](../../engine/src/engine/EngineCore.cpp), [`GpuParticleSystem.hpp`](../../engine/src/gpu/GpuParticleSystem.hpp), [`GpuParticleSystem.cpp`](../../engine/src/gpu/GpuParticleSystem.cpp), [`PostProcessPass.hpp`](../../engine/src/gpu/PostProcessPass.hpp), [`PostProcessPassRender.cpp`](../../engine/src/gpu/PostProcessPassRender.cpp), [`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl), [`particles_sim.wgsl`](../../engine/src/gpu/shaders/particles_sim.wgsl), [`particles_render.wgsl`](../../engine/src/gpu/shaders/particles_render.wgsl), [`RacerApp.cpp`](src/app/RacerApp.cpp), [`RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp), [`RacerVfx.cpp`](src/render/RacerVfx.cpp), [`SkidmarkPass.hpp`](src/render/SkidmarkPass.hpp), [`BeachTerrainPass.hpp`](src/render/BeachTerrainPass.hpp), [`RacerAudio.cpp`](src/render/RacerAudio.cpp), [`ArcadeCar.cpp`](src/sim/ArcadeCar.cpp), [`RaceWorld.cpp`](src/sim/RaceWorld.cpp), [`AiRivalController.cpp`](src/sim/AiRivalController.cpp), [`normalize_glb.py`](tools/assets/normalize_glb.py), [`validate_racer_glb.mjs`](tools/validate_racer_glb.mjs)).

---

## 0. Architektur-Review: Kritische Erkenntnisse aus der Codebasis

Bevor mit dem Bau begonnen wird, hält dieses Review **5 echte technische Fallstricke** aus der aktuellen Engine fest, die bei naiver Umsetzung zu Bugs führen würden:

1. **Pass-Reihenfolge & WebGPU/Vulkan-Hazard bei Soft-Particles ([`EngineCore.cpp`](../../engine/src/engine/EngineCore.cpp#L430-L455)):**
   - `OnRenderTransparent`, `gpuParticles_.Render(...)` und `spriteRenderer_.Render3D(...)` laufen **innerhalb des aktiven 4× MSAA HDR-Passes**, **bevor** `FinishHdrPass` und `PreparePostProcessPass` (`linearDepthTex`) ausgeführt werden.
   - **Kritischer GPU-Hazard:** Während `transparentPass` aktiv ist, liegt `gpuContext_.GetDepthReadView()` noch als **aktives Depth-Attachment** auf dem Renderpass (`Depth24Plus`). WebGPU/Vulkan verbieten es, dieselbe Depth-Texture gleichzeitig im Fragment-Shader als `texture_depth_multisampled_2d` zu samplen!
   - **Saubere, validierungsfreie Lösung:** Direkt nach dem Opaque-Pass + `SnapshotOpaqueToCopy` (bzw. unmittelbar **vor** dem Öffnen von `transparentPass`) wird der vorhandene `depth_linearize.wgsl`-Resolve (`R32Float` `linearDepthTex`) ausgeführt – zu diesem Zeitpunkt ist die Tiefe aller opaken Objekte (Terrain, Strecke, Gebäude, Autos) vollständig geschrieben. Danach steht `linearDepthTex` als konfliktfreie `texture_2d<f32>` im gesamten `transparentPass` (für `particles_render.wgsl` Soft-Particles **und** `ocean.wgsl` Küsten-Tiefe) bereit, und `PostProcessPass::Prepare` überspringt die erneute Linearisierung.
2. **Ring-Buffer-Überlauf bei vielen Partikeln ([`GpuParticleSystem.cpp`](../../engine/src/gpu/GpuParticleSystem.cpp#L154-L169)):**
   - Aktuell sind `additiveGpu` auf `16.384` und `gpuSmokeParticles_` auf `6.144` Partikel begrenzt. Wenn 3D-Regen, Hintergrund-Partikel (Chalet-Rauch, Wasserfälle, Glühwürmchen) und 6 Autos (Spieler + 5 Rivalen) in denselben Ringpuffer schreiben, überschreibt Regen sofort die Drift-Funken und Rauchfahnen!
   - **Lösung:**
     - `additiveGpu` auf **`32.768`** (`2,0 MB` VRAM bei `sizeof(GpuParticle) == 64 B`) und `gpuSmokeParticles_` auf **`16.384`** (`1,0 MB` VRAM) erhöhen.
     - Für dauerhaften Raum-Regen/Schnee ein **eigenes `WeatherParticleSystem`** (4.096 Partikel mit Wrap-Around im Compute-Shader) verwenden, damit Wetter niemals Gameplay-Partikel verdrängt.
     - Alle CPU-Emits pro Frame je System in **einem einzigen** Batch (`addBatch_`, `smokeBatch_`) bündeln (nur 1× `WriteBuffer` pro Frame statt dutzender kleiner Transfers).
3. **`SkidmarkPass`-Hardcoding ([`SkidmarkPass.hpp`](src/render/SkidmarkPass.hpp#L58-L60) & [`SkidmarkPass.cpp`](src/render/SkidmarkPass.cpp#L148-L152)):**
   - `EmitWheelTrail` ist fest auf `wheelIdx ∈ {0, 1}` (`std::array<..., 2>`) begrenzt. Für alle 4 Spielerräder (z. B. Front-Blockieren beim Bremsen) + die nächsten KI-Rivalen muss `SkidmarkPass` auf **`kMaxTrails = 16`** und **`kMaxQuads = 8192`** erweitert werden.
4. **UV-Zerstörung in [`normalize_glb.py`](tools/assets/normalize_glb.py#L84-L106) & kein Draco in [`FastGltfLoader.cpp`](../../engine/src/scene/FastGltfLoader.cpp#L160-L167):**
   - `ensure_uvs_and_triangulate` überschreibt derzeit **jede** UV-Map mit einer planaren Projektion! Bei externen texturierten glTF-Modellen müssen bestehende UVs zwingend erhalten bleiben (Planar-UV nur, falls `bm.loops.layers.uv.active is None`).
   - `FastGltfLoader` aktiviert **keine** Draco-Dekompression (`KHR_draco_mesh_compression`). Jedes exportierte `.glb` muss mit `export_draco_mesh_compression_enable=False` geschrieben werden.
5. **Nacht-Bremslicht-Bug, KI-Lichtlimit & Rival-Lackierungs-Tint ([`RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L276-L326) & [`L391`](src/render/RacerPrefabManager.cpp#L391)):**
   - `rig.brakelightNode->visible = isBraking || isNight;` schaltet nachts das rote Bremslicht dauerhaft ein. Fix: `Brakelight_Red_LED` nur bei `isBraking` sichtbar machen; `Taillight_Cyan_LED` übernimmt das Nacht-Rücklicht.
   - `SpawnRivalCar(..., const glm::vec3& tint, ...)` hat aktuell `(void)tint;` – Klone desselben Prefabs (`Cobalt`/`Violet` beide `coupe.glb`, `Solaris`/`Emerald` beide `apex_s.glb`) sehen identisch aus! Fix: Pro Rival nur das Lack-Material (`CarPaint_*`) auf ein geklontes Material mit `baseColorFactor = tint` umbiegen (analog zu `SpawnGhostCar`).
   - Statische Rivalen-Spotlights (`i < 2u`) werden durch **3 gepoolte Light-Nodes** (`rivalSpotPool_[0..2]`) ersetzt, deren `translation`/`rotation` pro Frame auf die 3 nächsten Rivalen gesetzt werden (null Szenengraph-Rebuilds).
6. **Auto-Exposure überschreibt manuelles `SetExposure` ([`tonemap.wgsl:352`](../../engine/src/gpu/shaders/tonemap.wgsl#L352), [`auto_exposure.wgsl`](../../engine/src/gpu/shaders/auto_exposure.wgsl)):**
   - Wenn `enableAutoExposure_ == true`, ignoriert `tonemap.wgsl` das manuelle `ubo.exposure`. Ein Gewitterblitz-Boost über `SetExposure()` wäre daher wirkungslos! Stattdessen wird `lightningFlash01` über ein neues Uniform-Feld in `PostProcessExtraUniforms` direkt als HDR-Multiplikator auf `hdrColor` (vor Exposure/Tonemap) angewendet, und `keyValue`/`minExposure`/`maxExposure` von `AutoExposureUniformData` werden je nach `TimeOfDayMode` skaliert (z. B. `NightNeon`: `keyValue = 0.14`, `min = 0.55`, `max = 1.45`, damit die Nacht nicht grau aufgehellt wird).
7. **Lap-Cheating-Schutz bei `Reverse` & Rival-Kollisionen ([`RaceSession.cpp:104-155`](src/sim/RaceSession.cpp#L104-L155), [`AiRivalController.cpp:124-129`](src/sim/AiRivalController.cpp#L124-L129)):**
   - `AiRivalController` zählt Runden bisher naiv per `deltaS < -trackLen * 0.5f`. Wird ein KI-Auto am Start rückwärts über `s = 0` geschoben, könnte es eine Runde zu früh gutgeschrieben bekommen! Fix: Auch KI-Rivalen erhalten eine `sectorMask` (`0b01 | 0b10`) für saubere Sektor-Validierung.
   - `RaceSession`: `WrongWay` prüft nur `dot(ForwardXZ(yawRad), tangent)` – kurzes Rückwärtsfahren im Rückwärtsgang mit nach vorn zeigender Nase löst also richtigerweise *kein* False-Positive `WrongWay` aus.
8. **Shared-Mesh-Sicherheit bei Landmark-Animationen ([`RacerPrefabManager.cpp:122-145`](src/render/RacerPrefabManager.cpp#L122-L145)):**
   - `CloneSubtree` teilt `mesh` über alle Instanzen. Für `StartLamp_0..3` (Countdown Rot → Grün) dürfen niemals geteilte Materialfarben mutiert werden – stattdessen entweder getrennte Sub-Nodes (`StartLamp_Red_0..3` / `StartLamp_Green_0..3` via `node->visible`) oder Material-Klone verwenden.

---

## 1. Hochdetaillierte glTF/GLB-Modelle (Mindestens 3 Autos + Natur/Gebäude)

### 1.1 Verifizierte externe Automodelle (alle 3+ Fahrzeugklassen)

Eure Engine unterstützt in [`FastGltfLoader.cpp`](../../engine/src/scene/FastGltfLoader.cpp#L160-L167) bereits nativ PBR inkl. `KHR_materials_clearcoat`, `KHR_materials_transmission`, `KHR_materials_emissive_strength`, `KHR_materials_iridescence`, `KHR_materials_anisotropy`, `KHR_materials_specular`, `KHR_texture_transform` und `KHR_lights_punctual`.

| Fahrzeugklasse im Spiel | Modell & Artist | Konkrete Bezugsquelle | Lizenz & Pflichtangabe | Technische Passung & Anpassungsaufwand |
| :--- | :--- | :--- | :--- | :--- |
| **`coupe.glb`** (*Azure GT / Supersport*) | **Ferrari 458 Italia (`ferrari.glb`)** von *vicent091036* | **Three.js Official Repository** (`github.com/mrdoob/three.js`, Pfad: `examples/models/gltf/ferrari.glb`) | **CC BY 4.0** *(Attribution: `vicent091036`; Hinweis: inoffizielles 3D-Modell)* | Bereits fertiges `.glb` mit getrennten Rad-Nodes (`wheel_fl`, `wheel_fr`, `wheel_rl`, `wheel_rr`), Bremssätteln, Bremsscheiben, Interieur, Glas und `KHR_materials_clearcoat`. Muss nur über `rig_external_car.py` auf `Wheel_Hub_*` / `Chassis_Sprung` umgehängt und ohne Draco re-exportiert werden. |
| **`phantom_r.glb`** (*Prototype / Hypercar*) | **CarConcept** von *Eric Chadwick / DGG* (Basis: *FREE Concept Car 004* von *Unity Fan*) | **Khronos Group Official Repository** (`github.com/KhronosGroup/glTF-Sample-Assets`, Pfad: `Models/CarConcept/`) | **CC BY 4.0** *(Basis-Mesh CC0, Khronos-Version CC BY 4.0)* | Offizielles glTF-2.0-Referenzfahrzeug mit bereits bereinigter Hierarchie, getrennten **Wheels**, Chassis, Body, Glas & Interieur; nutzt `clearcoat`, `transmission`, `emissive_strength`, `iridescence` und `variants` – ideal für High-End-IBL/SSR. |
| **`apex_s.glb`** (*Drift / Widebody Spec*) | **Option A:** *Nissan GT-R R35 Aimgain x Stancenation Type 2* (`SeatedSofa12345`)<br>**Option B:** *Porsche GT3 RS* (`blenderbett`) oder *2022 Porsche 911 GT3* (`Es-star kings`)<br>**Option C:** *1997 Mazda RX-7 FD* (`007`) | **Sketchfab** (Filter: *Downloadable* + *CC Attribution* + *glTF/GLB*):<br>• `sketchfab.com/3d-models/nissan-gt-r-r35-aimgain-x-stancenation-type-2-dc1e363` | **CC Attribution (CC BY)** *(jeweils in `CREDITS.md` nennen)* | Aggressive Widebody-/Drift-Optik (4K PBR beim GT-R, bzw. klassische JDM/GT3-Karosserien). In Blender Räder separieren, Rad-Pivots zentrieren und Rückleuchten in `Brakelight_Red_LED` + `Taillight_Cyan_LED` trennen. |
| **Bonus / 100 % CC0** *(ohne Namensnennung)* | **Kenney Car Kit** & **Quaternius Sports Car** | • `kenney.nl/assets/car-kit`<br>• `poly.pizza` (*„Sports Car - Free 3D Model By Quaternius“*) | **CC0 1.0** (Public Domain) | Sofort als `.glb` mit getrennten Nodes (`body`, `wheel-front-left` etc.). Stylized/Low-Poly – ideal für extrem performante KI-Varianten oder als CC0-Basis. |

### 1.2 Hochdetaillierte Natur-, Felsen- & Gebäude-Modelle (CC0)

| Biom / Einsatzzweck | Konkrete Assets | Quelle | Lizenz | Engine-Integration |
| :--- | :--- | :--- | :--- | :--- |
| **Alpine (Tannen, Felsen, Farne)** | `pine_tree_01`, `boulder_01`, `fern` (`fern_02`), `shrub_02..04` | **Poly Haven** (`polyhaven.com/a/pine_tree_01`, `boulder_01`, `fern`) | **CC0** | 1k/2k PBR-Texturen einbetten; in Blender auf ~3k–8k Tris dezimieren; Blattmaterialien `Pine_Leaf_Foliage` / `Fern_Foliage` benennen → automatischer GPU-Wind & Backlight-SSS ([`PipelineHelpers.hpp`](../../engine/src/gpu/PipelineHelpers.hpp#L165-L177)). |
| **Beach (Küstenbäume & Steine)** | `island_tree` (`01..03`), `boulder_01`, `coast_land_rocks` (PBR-Texturen) | **Poly Haven** (`polyhaven.com/a/island_tree`) | **CC0** | Windgebeugte Küstenbäume + gescannte Uferfelsen als Ergänzung zu den prozeduralen Palmen. |
| **360°-Skyline & Architektur** | *Ultimate Buildings Pack* / *Modular MegaKits* & *Ultimate Nature Pack* | **Quaternius** (`quaternius.com` / `quaternius.itch.io`) | **CC0** | `.gltf`/`.glb` Hochhäuser, Hotels, Chalets & Bäume für die **ferne Küstenstadt-Skyline** (*Coral Coast*) und Tal-Ortschaften (*Alpine*). |

### 1.3 Automatisierte Blender-Rigging-Pipeline (`tools/assets/rig_external_car.py`)

Damit jedes externe Automodell exakt zu [`RacerPrefabManager::SyncCarPose`](src/render/RacerPrefabManager.cpp#L334-L407) und [`validate_racer_glb.mjs`](tools/validate_racer_glb.mjs) passt:

1. **Patch in [`tools/assets/normalize_glb.py`](tools/assets/normalize_glb.py):**
   - `ensure_uvs_and_triangulate(obj)`: Bestehende `uv_layer = bm.loops.layers.uv.active` **niemals** überschreiben; nur fehlende UVs planar generieren.
   - Im Export `export_draco_mesh_compression_enable=False` erzwingen.
2. **Neues Skript `tools/assets/rig_external_car.py`:**
   - Liest pro Modell eine Mapping-JSON (`tools/assets/car_mappings/<id>.json`) mit:
     - `source_path`, `target_glb`, `forward_axis` (z. B. `+Y`, `-Y`, `+Z`), `target_length_m: 4.35`,
     - `wheel_patterns` (`FL`, `FR`, `RL`, `RR`), `caliper_patterns`, `brakelight_materials`, `taillight_materials`, `headlight_materials`, `exhaust_positions_local`.
   - **Normalisierungsschritt:**
     - `Apply Scale` (löst negative `-1`-Spiegelungen bei Kenney/Sketchfab!) + `Normals Recalculate Outside`.
     - Rotation auf Blender `+Y = Vorne` (= glTF `-Z`), einheitliche Skalierung auf `target_length_m = 4.35 m`, Bodenkontakt exakt auf `min.z = 0.0`.
   - **Hierarchie-Aufbau:**
     - `Car_Root` → `Chassis_Sprung` (alle Karosserie-, Glas-, Interieur-, Spoiler-Meshes).
     - Falls Bremsleuchten Teil des Body-Meshes sind: per `bmesh` über `brakelight_materials` als separates Mesh **`Brakelight_Red_LED`** extrahieren (`Emissive = #FF1E2D`, `Strength = 2.4`).
     - Analog **`Headlight_LED`** & **`Taillight_Cyan_LED`** (bzw. rotes Standlicht) trennen.
     - **`ShadowSkirt_Dark`** automatisch unter dem Unterboden (`z = 0.14 m`) anlegen, falls nicht vorhanden.
     - Für jedes der 4 Räder: Exakten Weltmittelpunkt `(cx, cy, cz)` aus den Vertex-Bounds ermitteln → **`Wheel_Hub_FL/FR/RL/RR`** dort platzieren → Rad-Mesh als Kind **`Wheel_FL/FR/RL/RR`** auf lokalen Ursprung `(0,0,0)` zentrieren (`cz` muss zwischen `0.27 m` und `0.43 m` liegen und wird in `CarConfig::physics.wheelRadiusM` eingetragen!).
     - Bremssättel als **`Caliper_FL/FR/RL/RR`** direkt unter `Wheel_Hub_*` hängen (lenken vorn mit, drehen sich nicht!).
     - Alle 7 Sockets (`Socket_Exhaust_L/R`, `Socket_Headlight_L/R`, `Socket_Taillight_Center`, `Socket_Smoke_RL/RR`) als Blender-Emptys anlegen.
3. **Erweiterung [`tools/validate_racer_glb.mjs`](tools/validate_racer_glb.mjs):**
   - Tri-Budget-Warning für externe Hero-Cars auf `95000` anheben (Engine erstellt `LOD0..LOD3` automatisch).
   - Prüfen, dass jedes `Wheel_*`-Node lokalen Pivot bei `(0,0,0)` relativ zu seinem `Wheel_Hub_*` hat und symmetrische `min/max`-Radien um die X-Achse aufweist (verhindert „eiernde“ Räder!).

---

## 2. Partikel-Kompendium: Reifenquietschen, Abgas, Hintergrund & Soft-Particles

Alle Werte beziehen sich auf `bgl::gpu::GpuParticle` (`posSize: xyz, size`, `velLife: vx, vy, vz, life`, `color: r, g, b, a (HDR linear)`, `params: maxLife, gravityScale, drag, floorY`) in [`GpuParticleSystem.hpp`](../../engine/src/gpu/GpuParticleSystem.hpp#L18-L23).

### 2.1 System-Budget & Batching-Architektur

| System | Owner | Kapazität | Blend-Mode | Inhalt |
| :--- | :--- | :--- | :--- | :--- |
| **`additiveGpu`** (`GetGpuParticleSystem()`) | `EngineCore` / `RacerApp` | **`32.768`** (`2 MB`) | Additive | Funken, Backfire-Flammen, Nitro-Plasma, Schockwellen, Slipstream-Streaks, Boost-Konfetti/Feuerwerk, Motten/Glühwürmchen, Regen-Sparks |
| **`gpuSmokeParticles_`** | `RacerApp` | **`16.384`** (`1 MB`) | AlphaBlend | Reifenquietschen-Dampf, Drift-Qualm, Gummikörner, Abgas-Kondensat/Ruß, Off-Road-Staub, Wasserfall-/Brandungsgischt, Chalet-Rauch, Staubteufel |
| **`weatherParticles_`** *(Neu)* | `RacerApp` | **`4.096`** (`256 KB`) | AlphaBlend | Kamera-gekoppeltes 3D-Regen- & Alpine-Schnee-Volumen (wrappt endlos per Modulo im Compute-Shader!) |

### 2.2 Reifenquietschen- & Reifenkontakt-Partikel (*Tire Screech & Contact VFX*)

Bisher entsteht Qualm nur beim aktiven Drift (`|slipAngleDeg| > 13°`). Echtes Renngefühl entsteht, sobald **jeder** Reifenschlupf sichtbar wird:

1. **Micro-Slip & Kurven-Quietschen (`|slipAngleDeg| ∈ [5.5°, 13.0°]` oder `isBraking && speedKmh > 35`):**
   - **Quelle:** Alle 4 Radkontakte (`Wheel_FL`, `Wheel_FR`, `Socket_Smoke_RL`, `Socket_Smoke_RR`). Bei Front-Blockieren/ABS (`isBraking && !drifting`) emittieren primär die **Vorderräder**, beim Übersteuern die **Hinterräder**.
   - **Partikel („Screech Haze“ in `gpuSmokeParticles_`):**
     - Rate: `24–48 Partikel/s` pro schlupfendem Rad (skaliert mit `screechIntensity`).
     - Größe: `0.28..0.48 m` (kleiner und durchscheinender als Voll-Drift-Qualm), `life = 0.28..0.46 s`, `gravityScale = -0.06`, `drag = 2.1`.
     - Farbe (trocken): `vec4(0.88, 0.90, 0.94, 0.26 * screechIntensity)`.
     - Farbe (bei `isRain_`): Heißer **Reifen-Wasserdampf** `vec4(0.82, 0.90, 0.98, 0.34)` – wirbelt fein hinter den Radkästen auf!
   - **Audio-Synchronisation:** Exakt derselbe `screechIntensity`-Schwellwert steuert den `screech`-Loop in [`RacerAudio.cpp`](src/render/RacerAudio.cpp).
2. **Zweischichtiger Voll-Drift-Qualm (`ActiveDrift` / `|slipAngleDeg| > 13°`):**
   - **Schicht 1 (Dichter heißer Kern):** `size = 0.45..0.65 m`, `life = 0.35..0.55 s`, `alpha = 0.55`, schnell nach hinten geschleudert (`vel = -carFwd * 4.5 m/s`).
   - **Schicht 2 (Träge Nebelwolke):** `size = 0.95..1.45 m`, `life = 0.85..1.40 s`, `gravityScale = -0.14`, `drag = 1.7`, `alpha = 0.28` – bleibt als dicke Rauchspur in der Kurve stehen!
3. **Gummiabrieb-Flocken („Rubber Marbles“ in `gpuSmokeParticles_`):**
   - Bei starkem Quietschen/Driften (`driftInt > 0.55`) oder Vollbremsung (`speedKmh > 90 && isBraking`):
     - Rate: `35 Partikel/s` aus `RL/RR`.
     - Parameter: `size = 0.045..0.08 m`, `life = 0.45..0.75 s`, `gravityScale = 1.45`, `drag = 0.5`, `floorY = trackGroundY + 0.02`, `color = vec4(0.08, 0.08, 0.09, 0.92)`.
     - Geschwindigkeit: `-carFwd * (7..14 m/s) + up * (2.2..4.8 m/s) + lateral * ±3.5 m/s` → prallen sichtbar vom Asphalt ab!
4. **Curb-, Sand-, Gras- & Aquaplaning-Spritzer:**
   - **`car.onCurb`:** Alle `25 ms` kleine rot/weiße oder graue Beton-/Staubspritzer an der Curb-seitigen Vorder-/Hinterachse (`size = 0.09..0.16 m`, `gravityScale = 1.2`).
   - **Off-Road / Verbreiterte Schulter:** Sandfarbe (`beach`/`canyon`), Erd-/Grasbüschel (`alpine`), Schneepuder (`y > 30 m` in `alpine`).
   - **Aquaplaning (`PuddleSplash`):** Beim Durchfahren einer Regenpfütze sofortiger 28-Partikel-V-Fächer zur Seite (`±carRight * (4..8 m/s) + up * (2.5..5.5 m/s)`).
5. **Bodenkontakt-Funken bei hartem Aufsetzen & Curb-Schlag:**
   - Nicht nur bei `ActiveDrift`/`WallImpact`, sondern auch bei `AirborneLand` wenn `abs(landingVelY) > 6.5 m/s`: 24 helle Unterboden-Funken direkt entlang der Seiten-Schweller (`ShadowSkirt_Dark`).

### 2.3 Abgas- & Motor-Partikel (*Exhaust & Engine VFX*)

Alle Abgas-Effekte emittieren exakt aus den Weltpositionen von `rig.exhaustL` und `rig.exhaustR` (mit Ausrichtung entlang `-carFwd` + leichter Aufwärtsneigung `+0.15 m/s`):

1. **Leerlauf- & Kaltstart-Kondensat (`speedKmh < 45` oder `RacePhase::Countdown`):**
   - Rate: `10..18 Partikel/s` pro Endrohr (bei `isRain_`, `biome == "alpine"` oder `NightNeon` `1.6×` dichter!).
   - Parameter: `size = 0.16..0.28 m`, `life = 0.55..0.95 s`, `gravityScale = -0.18` (steigt sanft auf!), `drag = 2.8`, `vel = -carFwd * (1.2..2.6 m/s) + up * 0.35`.
   - Farbe: `vec4(0.84, 0.88, 0.94, 0.22)` – gibt im Startgitter sofort lebendige wartende Rennwagen!
   - **Start-Gasstöße (Revving im Countdown):** Wenn der Spieler im Countdown Gas gibt (`throttle > 0.3`), pulsiert die Rate auf `40/s` und das Auto vibriert minimal auf `chassisHeaveM`.
2. **Hochdrehzahl-Abgasstrom (`throttle > 0.7 && rpm01 > 0.72`):**
   - Dünner, sehr schneller graublauer Abgasstrahl (`size = 0.18..0.30 m`, `life = 0.18..0.28 s`, `vel = -carFwd * (8..13 m/s)`, `alpha = 0.16`), damit das Auto auch ohne aktiven Nitro-Boost permanent aus dem Auspuff „arbeitet“.
3. **Gangwechsel-, Runterschalt- & Gaswegnehmen-Backfire (Fehlzündung):**
   - Trigger: `GearShift`, `StartBoost`, `ExitBoost`, **oder** plötzliches Gaswegnehmen bei hoher Drehzahl (`prevThrottle > 0.7 && throttle < 0.15 && rpm01 > 0.65`).
   - **3-Komponenten-Burst (pro Endrohr):**
     1. *Heißer Flammenkern (`additiveGpu`):* 6–10 schnelle Streaks (`size = 0.18..0.26 m`, `life = 0.07..0.11 s`, `color = vec4(5.4, 1.9, 0.35, 1.0)`).
     2. *Glühende Ruß-Funken (`additiveGpu`):* 8–12 winzige Partikel (`size = 0.05..0.08 m`, `life = 0.22..0.40 s`, `gravityScale = 0.9`, `drag = 2.5`, `floorY` Bounce!).
     3. *Schwarzer Ruß-Puff (`gpuSmokeParticles_`):* 3 dunkle Wölkchen direkt nach der Flamme (`size = 0.32 m`, `life = 0.45 s`, `color = vec4(0.14, 0.14, 0.16, 0.38)`).
4. **Zweistufiger Nitro-Plasma-Nachbrenner (`boostActive || boostPadTimer > 0`):**
   - *Innerer Weiß-Cyan-Strahl:* `size = 0.20..0.28 m`, `life = 0.08..0.12 s`, `vel = -carFwd * 22 m/s`, `color = vec4(1.4, 3.8, 5.8, 1.0)`.
   - *Äußere blaue Nachbrenner-Aura:* `size = 0.34..0.46 m`, `life = 0.14..0.19 s`, `vel = -carFwd * 15 m/s`, `color = vec4(0.25, 1.35, 4.4, 0.75)`.
   - *Nitro-Zündungs-Druckwelle (`BoostIgnite` / `StartBoost`):* Einmaliger radialer Ring aus 18 Partikeln senkrecht hinter dem Auspuff (`0.22 s`).
5. **Post-Crash-Qualm (nach `WallHardImpact`):**
   - Für `1.2 s` nach einem harten Einschlag dunklerer Rauch (`vec4(0.28, 0.28, 0.30, 0.42)`) aus dem Heck/Auspuff als visuelles Treffer-Feedback.

### 2.4 Hintergrund- & Umgebungs-Partikel (*Background & World VFX*)

Alle Hintergrund-Partikel bekommen eine Distanz-Prüfung (`distToCam < 160 m`, sonst kein Emit) und laufen über feste World-Emitter in `RacerVfx::EmitBackgroundEffects(...)`:

1. **Kamera-Box 3D-Regen & Alpine-Schnee (`WeatherParticleSystem` – 4.096 Partikel):**
   - Compute-Shader `weather_sim.wgsl`: hält Partikel innerhalb einer `40 m × 22 m × 40 m` Box um `cameraPos + camFwd * 16 m` via `mod()`/`wrap`.
   - **Regen:** `size = 0.035 m` (durch Velocity-Streaking `0.9 m` lang!), `vel = (-2.2, -25.0, 0.8)`, `color = vec4(0.75, 0.86, 1.0, 0.36)`. Dazu pro Frame `40` kleine Splash-Ringe (`life = 0.14 s`) auf `trackGroundY + 0.02 m` vor dem Auto.
   - **Alpine-Schnee:** Wenn `biome == "alpine" && isRain_` (oder `car.worldPos.y > 22 m`), fliegen große weiche Schneeflocken (`size = 0.10..0.18 m`, `vel.y = -3.4 m/s`) mit starker 3D-Curl-Turbulenz um die Tannen!
2. **Beach / Ocean (*Coral Coast*):**
   - **Brandungs-Gischt-Plumes:** 6–8 feste Emitter entlang `rock_islet.glb`, `wooden_pier.glb` und Uferklippen; emittieren rhythmisch zur Sinus-Wellenphase (`sin(t * 2.05 + phase) > 0.75`) feine Gischt-Fontänen (`size = 0.35..0.70 m`, `up * 3.5 m/s`, `gravityScale = 0.65`, `color = vec4(0.92, 0.97, 1.0, 0.42)`).
   - **Boots-Kielwasser (Wake Foam):** Hinter jeder Yacht/Segelboot in `sceneryAnims_.oceanProps` eine kleine konstante Schaumspur (`6 Partikel/s`) auf `oceanLevelY + 0.08 m`.
   - **Sonnen-Salznebel / Küstenpollen:** Sehr feine goldweiße Schwebeteilchen im Gegenlicht.
3. **Alpine (*Alpine Ridge*):**
   - **Wasserfall-Gischt (`waterfall_ribbon.glb`):** Dauerhafter Doppel-Emitter am Fuß des Wasserfalls:
     - *Nebelwolke (`gpuSmokeParticles_`):* `22 Partikel/s`, `size = 1.6..2.8 m`, `life = 1.6..2.4 s`, `gravityScale = -0.05`, langsam nach oben & außen treibend (`alpha = 0.32`).
     - *Glitzer-Tröpfchen (`additiveGpu`):* `30 Partikel/s`, `size = 0.12..0.20 m`, `gravityScale = 1.1`, prallen am See-Spiegel ab!
   - **Chalet-Kaminrauch:** Über den Schornsteinen von `chalet_a.glb` sanft aufsteigende graue Rauchfähnchen (`5 Partikel/s`, `gravityScale = -0.15`, starke Curl-Turbulenz).
   - **Schnee-Spindrift & fallende Tannennadeln:** Leichte Schneefahnen von den Bergrücken + vereinzelte schwebende Tannennadeln/Blütenblätter nahe den Wäldern.
4. **Canyon (*Red Rock Canyon*):**
   - **Wüsten-Staubteufel (Dust Devils):** 3 langsam wandernde Wirbel-Emitter seitlich der Straße (zwischen Kakteen/Mesas), die eine `6 m` hohe spiralförmige Sand-Säule (`size = 0.7..1.4 m`, `color = vec4(0.84, 0.62, 0.44, 0.25)`) erzeugen.
   - **Straßen-Sandfahnen & Tumbleweed-Staub:** Wenn `tumbleweed.glb` über die Ebene rollt, wirbelt es eine kleine Staubspur auf; zusätzlich wehen feine Sand-Streifen flach über den Asphalt.
   - **Rock-Arch-Lichtstaub:** Unter den beiden `rock_arch.glb`-Felsbögen rotgoldene Schwebeteilchen in den God-Rays.
5. **Tageszeit- & Renn-Events:**
   - **NightNeon-Glühwürmchen & Straßenlaternen-Motten:**
     - Entlang des Streckenrands weich pulsierende gelbgrüne/cyan Glühwürmchen (`additiveGpu`, `size = 0.08 m`, `life = 2.4 s`, `gravityScale = -0.02`, Curl-Turbulenz).
     - Direkt um die Köpfe der nächsten `streetlamp.glb` winzige kreisende Licht-Motten (`8 Partikel` pro Laterne im Umkreis `< 60 m`).
   - **Start/Ziel-Feuerwerk & Konfetti (`RaceFinish`):**
     - An `start_arch.glb` zünden 4 schräg nach oben gerichtete Konfetti-/Funken-Fontänen (`additiveGpu` in Cyan/Gold/Magenta, `vel.y = 14..22 m/s`, `gravityScale = 0.85`).

### 2.5 Soft-Particles & Organische Rauch-Kanten in [`particles_render.wgsl`](../../engine/src/gpu/shaders/particles_render.wgsl)

- **Konfliktfreies Depth-Binding im Transparent-Pass:** Durch den in Sektion 0.1 beschriebenen Pre-Linearize-Resolve (unmittelbar nach dem Opaque-Pass, bevor `transparentPass` startet) liegt die lineare Szenentiefe bereits in `linearDepthTex` (`R32Float`, `texture_2d<f32>`) vor – ohne Depth-Attachment-Konflikt!
- **Bind-Group-Erweiterung:** `GpuParticleSystem` erhält `linearDepthView` als `@binding(2)` im `renderBgl_` (Fallback auf `1×1` Far-Depth-Textur, falls nicht gesetzt) sowie `projParams = vec4(invViewportW, invViewportH, 0.0, 0.0)` in `RenderUniforms`.
- **Linear-Tiefe & Soft-Fade:** Im Fragment-Shader:
  ```wgsl
  let screenUv = clamp(in.clipPos.xy * ubo.projParams.xy, vec2<f32>(0.0), vec2<f32>(1.0));
  let dim = vec2<i32>(textureDimensions(linearDepthTex, 0));
  let sceneZ = textureLoad(linearDepthTex, clamp(vec2<i32>(screenUv * vec2<f32>(dim)), vec2<i32>(0), dim - vec2<i32>(1)), 0).r;
  let particleZ = in.viewZ; // aus vs_particle (-viewPos.z)
  let depthFade = clamp((sceneZ - particleZ) / 0.65, 0.0, 1.0);
  ```
  → Rauch, Gischt und Tal-Nebel schneiden nie mehr hart in Asphalt, Reifen oder Leitplanken ein.
- **Organische Wolken-Maske (ohne Textur-Overhead):** Im Fragment-Shader von `fs_particle` bei nicht-gestreckten Alpha-Partikeln (`smoke`): `let n = sin(in.uv.x * 12.0 + in.seed) * cos(in.uv.y * 12.0 - in.seed) * 0.12;` auf den Radius `d` addieren → ausgefranste Rauchkanten statt perfekter Kreise.

---

## 3. Atmosphäre, Hintergründe & „Lebende Welt“

### 3.1 360°-Panorama-Skyline & Distant Vistas (mit Fog-Sichtbarkeits-Kalibrierung)

> **Wichtige Nebel-Kalibrierung:** Bei `fogStartM = 155 m` und `fogMaxBlend = 0.86` würde eine Skyline in `900 m` Entfernung vom Nebel fast komplett geschluckt – auch nächtliche Fenster-Emissives, da `horizonFog` in `pbr.wgsl` nach dem Emissive addiert/gemischt wird! Daher in `ApplyTrackLightingPreset` bei `NightNeon` `fogMaxBlend` auf `0.62` reduzieren und für Skyline-Emissives `emissiveStrength = 3.5..5.0` setzen (innerhalb der Quadtree-Bounds `[-1500, +1500]` und Far-Plane `2500 m`).

1. **Coral Coast:**
   - **Küstenstadt-Skyline** auf der Ostseite der Bucht (`x ∈ [450, 680]`, `z ∈ [-750, +320]`): 10–14 Gebäude aus Quaternius *Ultimate Buildings* + eigens generiertes animiertes **Riesenrad (`ferris_wheel.glb`)** mit beleuchteten Gondel-LEDs.
   - **Nacht-Emissive:** Ein spezielles Skyline-Material mit Fenster-Gitter (`emissiveStrength = 4.0` bei `isNight`) → spiegelt sich in den Ozeanwellen (`ocean.wgsl`) und Regenpfützen (`SSR`).
   - **Horizont-Schiff:** Ein großer Frachter / Kreuzfahrer (`cruise_ship.glb`) weit draußen auf `x = 580 m` mit roten/grünen/weißen Lichtern, der langsam entlang `z` fährt.
2. **Alpine Ridge:**
   - Geschlossener Ring aus 12× `snow_peak_distant.glb` in `700–1250 m` Abstand.
   - **Tal-Nebelbänke:** 6 großflächige weiche Nebel-Quads/Meshes (`y = -2 m .. +8 m`) zwischen den Bergflanken mit Soft-Alpha-Fade (`linearDepthTex`) und langsamem UV-Scroll.
3. **Red Rock Canyon:**
   - 6 monumentale Tafelberg-Meshes am fernen Horizont (`scale = 3.5..5.0`) + **4–5 bunte Heißluftballons (`hot_air_balloon.glb`)**, die langsam über dem Canyon treiben (bei `NightNeon`/`GoldenSunset` mit glühendem Brenner-Punktlicht/Emissive!).

### 3.2 Gewitterblitze, Kamera-Tropfen & Radial-Boost-Blur

1. **Sturm-Blitze (`WeatherMode::Rain`):**
   - `RacerApp` verwaltet `lightningCooldown_` (`6..14 s`) und `lightningFlash01_` (`0..1`, abklingend über `0.22 s` mit Doppel-Peak).
   - **Uniform-Sync (Auto-Exposure-kompatibel!):** `PostProcessExtraUniforms` ([`PostProcessPass.hpp:38-47`](../../engine/src/gpu/PostProcessPass.hpp#L38-L47)) wird sauber um `glm::vec4 extraEffects{0.0f}; // x: rainLensIntensity, y: radialBlurStrength, z: lightningFlash01, w: unused` von `208 B` auf **`224 B`** erweitert (inkl. `static_assert(sizeof(PostProcessExtraUniforms) == 224)` und synchronem Struct in [`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl)).
   - Während `lightningFlash01_ > 0.01`:
     - `skybox_.SetProceduralStyle(...)` blendet `zenith`/`horizon` kurz Richtung `{0.68, 0.80, 1.0}`.
     - In `tonemap.wgsl` multipliziert `hdrColor *= (1.0 + fxUbo.extraEffects.z * 0.85);` **vor** `activeExposure` & Tonemap (funktioniert also auch bei aktivem Auto-Exposure!).
     - Nach `0.4..1.1 s` Delay spielt `RacerAudio` den neuen Sound **`thunder_crack.wav`**.
2. **Kamera-Linsen-Regentropfen & Boost-Radial-Blur in [`tonemap.wgsl`](../../engine/src/gpu/shaders/tonemap.wgsl):**
   - **Regentropfen-Refraktion (`extraEffects.x > 0.01`):** Prozedurale Gitterzellen (`12×7` & `20×11`) nur im äußeren Bildbereich (`length(uv - 0.5) > 0.24`), die mit `timeSec` ablaufen und `hdrTex` minimal versetzt samplen.
   - **Boost-Radial-Blur (`extraEffects.y > 0.01`):** 5-Tap-Radialsample entlang `normalize(uv - 0.5)` am äußeren `35 %`-Rand des Bildes bei aktivem Boost/Nitro.

### 3.3 Tunnel-Durchfahrten & Animierte Strecken-Choreografie

1. **Tunnel-Segmente in [`TrackMeshBuilder.cpp`](src/render/TrackMeshBuilder.cpp) & [`RacerTypes.hpp`](src/sim/RacerTypes.hpp):**
   - `TrackControlPoint::isTunnel` (bool) + `TrackSample::isTunnel` (bool).
   - In Tunnel-Zonen generiert `TrackMeshBuilder` automatisch ein abgefastes Gewölbe (lichte Höhe `6.2 m`, gekachelte Wandtextur/Straten, alle `18 m` eine Deckenleuchte mit emissivem Strip).
   - `PopulateTrackScenery` platziert alle `24 m` ein Forward+ PointLight unter der Tunneldecke (max. 4–5 gleichzeitig pro kurzem Tunnel!).
   - Einbindung in je eine Sektion von *Coral Coast* (Küstenfels-Tunnel, ~`120 m` lang) und *Alpine Ridge* (Felsgalerie mit seitlichen Lichtfenstern, ~`110 m` lang!).
   - **Tunnel-Audio-Reverb:** In [`RacerAudio.cpp`](src/render/RacerAudio.cpp) bei `curSample.isTunnel` Motor-Lautstärke leicht anheben (`1.22×`) und kurzen Hall-/Echo-Layer (`tunnel_echo_loop` oder Pitch-/Filter-Modulation) dazumischen.
2. **Startampel-Synchronisation (`StartLamp_0..3`) ohne Shared-Material-Konflikt:**
   - Da `CloneSubtree` Meshes/Materialien teilt, erhält `start_arch.glb` pro Ampel zwei getrennte Sub-Meshes (`StartLamp_Red_0..3` und `StartLamp_Green_0..3`) oder eigene geklonte Ampel-Materialien bei Spawn. `RacerApp::AnimateScenery` schaltet die Sichtbarkeit synchron zu `session.countdownTimer` (`3, 2, 1 → Rot` nacheinander, `GO! → alle Grün`).
3. **Kurven-Chaser-Lights:**
   - `chevron_sign.glb` erhält ein separates Emissive-Submesh `Chevron_LED`, das per `track.wgsl`/Shader-Zeit oder Blink-Rhythmus bei `NightNeon`/`Rain` pulsiert.

---

## 4. Licht, Schatten & Beleuchtung

### 4.1 Bremslicht-Fix & Dynamischer 3-Spot-Pool für alle 5 KI-Rivalen

1. **Bremslicht-Fix in [`RacerPrefabManager.cpp`](src/render/RacerPrefabManager.cpp#L391):**
   - **Alt:** `rig.brakelightNode->visible = isBraking || isNight;`
   - **Neu:** `rig.brakelightNode->visible = isBraking;` (Bremslicht leuchtet **nur** beim Bremsen – Tag und Nacht!). Das permanente Rücklicht übernimmt `Taillight_Cyan_LED` bzw. ein separates dezentes Rücklicht-Mesh.
   - `RacerVfx` zeichnet beim Bremsen (`car.isBraking`) nicht nur beim Spieler, sondern auch bei den sichtbaren KI-Rivalen ein weiches rotes Brems-Halo (`SpriteRenderer`).
2. **Dynamischer KI-Scheinwerfer-Pool & Rival-Lackierungen (innerhalb des 32-Lichter-Forward+-Budgets):**
   - Statt beim Spawnen fest nur Rival `0` und `1` einen Front-Spot zu geben (`RacerApp.cpp:251`), allokiert `SpawnAllVehicles` **3 gepoolte Light-Nodes** (`rivalSpotPool_[0..2]`, `isDynamic = true`) in `targetScene`.
   - Pro Frame (`SyncVisualCars`) werden die **3 dem Spieler nächsten KI-Rivalen** ermittelt und die `translation`/`rotation` der 3 Pool-Nodes schlicht auf deren `headlightL`→Welttransform gesetzt (`intensity = isNight ? 42.0f : (isRain_ ? 18.0f : 0.0f)`) – null Szenengraph-Rebuilds!
   - **Rival-Lackierungen (`SpawnRivalCar`):** Da `(void)tint;` bisher ignoriert wird, klont `SpawnRivalCar` pro Rivalen nur das Karosserielack-Material (`CarPaint_*`) mit `baseColorFactor = tint` (analog zu `SpawnGhostCar`), sodass *Valkyrie* (Rot), *Solaris* (Gelb), *Cobalt* (Blau), *Emerald* (Grün) und *Violet* (Lila) auch optisch sauber unterscheidbar sind.
   - Alle 5 Rivalen haben zudem immer aktive `Headlight_LED`-Meshes und beim Bremsen leuchtende `Brakelight_Red_LED`-Meshes!

### 4.2 Sichtbare Volumenlicht-Kegel (*Volumetric Light Cones*)

- Neues prozedurales Mesh in `gen_car.py` / `rig_external_car.py` bzw. in `RacerPrefabManager` erzeugt: **`LightCone_Mesh`** (nach vorn aufgeweiteter, beidseitig offener Kegelstumpf mit UV-Gradient zum Ausblenden an Kegelspitze, Rändern und Kegelende).
- Material: leichtes Alpha-Blend / Additive mit weichem Fresnel-Edge-Falloff (`alpha ≈ 0.14` bei `NightNeon`, `0.08` bei `isRain_`, `0.0` bei klarem Tag).
- Angehängt an:
  1. `Socket_Headlight_L` & `Socket_Headlight_R` (Spieler + die 3 nächsten KI-Rivalen).
  2. `sceneryAnims_.lighthouseSpotNode` (`28 m` langer rotierender Suchstrahl über der Bucht!).
  3. Die nächsten `streetlamp.glb`-Laternen bei Nacht/Regen.

### 4.3 Terrain-CSM-Schatten & Auto-Exposure

1. **`BeachTerrainPass::RenderShadow` + `terrain_shadow.wgsl` ([`BeachTerrainPass.hpp`](src/render/BeachTerrainPass.hpp)):**
   - Beim Erzeugen des `320×320`-Terrain-Meshes einen zweiten **Shadow-Indexbuffer** im 2×-Raster (`160×160` → 4× weniger Dreiecke) anlegen.
   - Analog zu [`TrackPass.cpp`](src/render/TrackPass.cpp#L276-L280) einen eigenen Shader **`src/render/shaders/terrain_shadow.wgsl`** (`vs_terrain_shadow`) und einen **4-Slot-Ring-UBO** (`4 × 256 B`, `shadowBgSlots_[0..3]`) für `lightViewProj` anlegen, damit die 3 CSM-Kaskaden sich nicht gegenseitig überschreiben! (`compile_racer_shaders.mjs` kompiliert `terrain_shadow.wgsl` automatisch nach `spirv/terrain_shadow.spv`.)
   - In `RacerApp::OnRenderShadow` aufrufen → Berge, Schluchtwände und Klippen werfen bei tief stehender Sonne (`GoldenSunset`) echte Schatten über die Straße!
2. **Tageszeit-kalibriertes Auto-Exposure aktivieren:**
   - In `ApplyTrackLightingPreset`: `pp.SetAutoExposureEnabled(true)`, wobei [`PostProcessPassRender.cpp:277`](../../engine/src/gpu/PostProcessPassRender.cpp#L277) konfigurierbare `autoExposureKey_` / `minExposure_` / `maxExposure_` bekommt (`Day`: `key=0.24, [0.45..1.85]`; `GoldenSunset`: `key=0.22, [0.50..2.0]`; `NightNeon`: `key=0.14, [0.55..1.45]`). So wirken Tunnel-Ein-/Ausfahrten dramatisch, ohne dass `NightNeon` künstlich zu Tag aufgehellt wird.

---

## 5. Physik-Upgrade (`racer_sim`)

### 5.1 Rückwärtsgang (`Reverse`) in [`ArcadeCar.cpp`](src/sim/ArcadeCar.cpp)

- Neues Feld `bool isReversing{false}` und `float reverseHoldTimer_{0.0f}` in [`ArcadeCarState`](src/sim/RacerTypes.hpp) / `ArcadeCar`.
- **Schaltlogik & Ziel-Schutz:**
  - Ist `!isAirborne && std::abs(state_.speedKmh) < 3.5f && brake > 0.25f && throttle < 0.1f`: `reverseHoldTimer_ += safeDt`. Ab `0.18 s` → `isReversing = true`, `state_.gear = -1`.
  - Rückwärts-Beschleunigung: `12.5 m/s²` bis max. `-38.0 km/h` (`speedMs >= -10.55f`).
  - Beim Rückwärtsfahren (`state_.speedMs < -0.1f`) dreht sich die Lenkrichtung um (`targetTurnRate = -steer * ...`) und `wheelSpinRad` läuft rückwärts.
  - Sobald `throttle > 0.15f` und `state_.speedMs > -1.5f`: zurück zu `isReversing = false`, `state_.gear = 1`.
  - **Sektor-/Ziel-Schutz (`RaceSession.cpp`):** Gate-Checks (`checkGate`) prüfen zusätzlich `!carState.isReversing`, damit ein Rückwärtsrollen über die Ziellinie nach Sektor 2 niemals eine Runde gutschreibt.

### 5.2 Vollwertige Car-to-Car-Physik (`Player ↔ Rival` & `Rival ↔ Rival`) in [`RaceWorld.cpp`](src/sim/RaceWorld.cpp)

Ersetzt die vereinfachte reine Seitentrennung in [`RaceWorld.cpp:91-113`](src/sim/RaceWorld.cpp#L91-L113) durch einen gemeinsamen Resolver **`ResolveCarPairCollision(ArcadeCar& a, ArcadeCar& b, ...)`**, der auf **alle** Paare (`Player ↔ Rival` und `Rival[i] ↔ Rival[j]`) angewendet wird:

1. **Auffahrunfall / Front-Heck-Kollision (`|ds| ∈ [2.2, 4.35 m]` und `|dd| < 1.55 m`):**
   - Echte Impulsübertragung entlang `s`: Das auffahrende Auto gibt `~60 %` des Geschwindigkeitsüberschusses `dv` an das vordere Auto weiter (`v_front += 0.45 * dv`, `v_rear -= 0.55 * dv`), trennt `s` sauber auf `4.38 m` Mindestabstand und löst `pitchSpring_` (Nicken/Squat) + `SimEventType::CarBump` + Heck-Funken aus!
2. **Seiten-Rempler (`|dd| ∈ [1.45, 2.05 m]` und `|ds| < 4.1 m`):**
   - Elastisches Auseinanderdrücken in `d` proportional zur seitlichen Relativgeschwindigkeit + leichter **Yaw-Schub** (`±0.12..0.28 rad/s`, abfangbar per Gegenlenken).
3. **KI-Ausweichlogik & Sektor-Schutz ([`AiRivalController.cpp`](src/sim/AiRivalController.cpp)):**
   - Rivalen prüfen nicht mehr nur `dsToPlayer`, sondern auch den Abstand zu allen anderen Rivalen (`ds ∈ [-2 m, +16 m]`), und wechseln proaktiv die Spur (`targetLaneD`), statt sich gegenseitig im Pulk festzufahren.
   - Jeder `AiRivalState` erhält eine `uint8_t sectorMask{0}` (analog zu `RaceSession`), sodass `++r.lap` nur ausgelöst wird, wenn vorher beide Sektorgates durchfahren wurden (verhindert Runden-Fehlzählung durch Rückwärts-Bump über `s = 0`).

### 5.3 Lokales Aquaplaning, Off-Road-Auslaufzonen, Downforce & Props

1. **CPU-gespiegeltes Pfützen-Aquaplaning:**
   - Exakt dieselbe `fbm2D(worldPos.xz * 0.14)`-Maske wie in [`track.wgsl:172-179`](src/render/shaders/track.wgsl#L172-L179) als `EvaluateTrackPuddleMask(pos, rainIntensity)` in `racer_sim` implementieren.
   - Bei `isRain_` und `puddle > 0.38f` (`!isAirborne && speedKmh > 60`):
     - Lokaler Grip sinkt vorübergehend auf `0.62f` (`wetGripFactor` moduliert),
     - Wasserwiderstand `-2.4 m/s²`,
     - neues Event **`SimEventType::PuddleSplash`** → triggert Wasserfontäne (`RacerVfx`), Controller-Rumble (`HapticMixer`) und `puddle_splash.wav` (`RacerAudio`).
2. **Off-Road-Auslaufzonen (`TrackControlPoint::runoffWidthM`):**
   - Wo `runoffWidthM > 0.0f` definiert ist (z. B. Kies-/Sandstreifen außen in schnellen Kurven statt sofortiger Betonmauer): Bereich `halfRoad < |d| <= halfRoad + runoffWidthM` erhöht Rollwiderstand (`+14.0 m/s²`), reduziert Grip auf `0.58f` und triggert Sand-/Schotter-Partikel + `curb`-ähnliches Controller-Rumpeln.
3. **Geschwindigkeitsabhängige Aero-Downforce & Sprung-Physik:**
   - `CarPhysicsConfig::aeroDownforceGripBonus` (z. B. `0.12` für `coupe`, `0.18` für `phantom_r`): steigert maximale Kurven-Turnrate ab `> 150 km/h` sanft und drückt `chassisHeaveM` minimal tiefer (`-0.018 m` bei Vmax).
   - **Airborne Pitch & Lande-Impact:** In der Luft beeinflussen `throttle`/`brake` leicht die Fahrzeugnase (`airPitchRad ± 6°`); beim Aufsetzen berechnet `ArcadeCar` die vertikale Aufprallenergie (`abs(verticalVel)`): weiche Landung `0 %` Speed-Verlust, harte Flat-Landung (`> 8 m/s`) bis zu `7 %` Speed-Verlust + starker Unterboden-Funken-Burst!
4. **Umfahrbare Rand-Props (`isDestructible`):**
   - Pylonen, Tumbleweeds (`tumbleweed.glb`) und leichte Holzzäune (`wooden_fence.glb`) erhalten leichte Hit-Sphären; bei Kontakt fliegt das Node physikalisch zur Seite (Ballistik in `AnimateScenery`) und emittiert Splitter-/Staubpartikel (`1.5 %` Speed-Verlust).

---

## 6. Detaillierter Phasen- & Verifikationsplan

### Umsetzungsreihenfolge
1. **Phase A (glTF-Modelle & Rigging):**
   - `normalize_glb.py` UV-Schutz-Fix + `export_draco_mesh_compression_enable=False`.
   - `rig_external_car.py` + Import & Rigging von **Ferrari 458 (`coupe.glb`)**, **Khronos CarConcept (`phantom_r.glb`)**, **GT-R / GT3 RS / RX-7 (`apex_s.glb`)** (und optional Poly Haven/Quaternius Natur & Skyline).
   - `RacerPrefabManager.cpp`: Bremslicht-Fix (`isBraking` statt `isBraking || isNight`) + `SpawnRivalCar` Lackierungs-Material-Klon (`tint`) + `CREDITS.md` für CC-BY-Attribution anlegen.
2. **Phase B (Partikel-Kompendium):**
   - Puffer-Upgrade (`32768u` / `16384u`), `WeatherParticleSystem` (4096 Kamera-Regen/Schnee), Pre-Linearize-Depth-Resolve nach `SnapshotOpaqueToCopy` für konfliktfreie Soft-Particles (`linearDepthTex`) + FBM-Rauch in `particles_render.wgsl`.
   - `SkidmarkPass` auf `kMaxTrails = 16`, `kMaxQuads = 8192`.
   - `RacerVfx`: Reifenquietschen-Dampf/Marbles, Abgas-Kondensat/Backfire/2-Stufen-Nitro/Crash-Qualm, KI-Rivalen-VFX, Wasserfall/Brandung/Chalet-Rauch/Staubteufel/Glühwürmchen/Finish-Feuerwerk.
3. **Phase C (Atmosphäre, Hintergründe, Tunnel & Licht):**
   - 360°-Panorama-Skyline (mit Nacht-Fog-Kalibrierung `fogMaxBlend = 0.62`) + Riesenrad/Schiff/Heißluftballons + Tal-Nebelbänke.
   - Gewitterblitze (`lightningFlash01_` über `PostProcessExtraUniforms::extraEffects`, Auto-Exposure-kompatibel!) + `tonemap.wgsl` Kamera-Tropfen & Boost-Radial-Blur.
   - `TrackMeshBuilder` Tunnel (`isTunnel`) + tageszeit-kalibriertes Auto-Exposure + Tunnel-Audio.
   - Dynamischer 3-Spot-Pool (`rivalSpotPool_[0..2]`) + Volumenlicht-Kegel + `StartLamp_Red/Green_0..3`-Sync + `BeachTerrainPass::RenderShadow` (`terrain_shadow.wgsl`).
4. **Phase D (Physik & Audio):**
   - Rückwärtsgang (`gear = -1`) + Zielgate-Schutz, Full Car↔Car (`Player↔Rival` & `Rival↔Rival`), AI↔AI-Ausweichen & `sectorMask`-Rundenschutz, CPU-Aquaplaning (`PuddleSplash`), Off-Road-Auslaufzonen, Downforce, Lande-Impact & zerstörbare Rand-Props.
   - Neue Audio-Assets in [`gen_racer_audio.py`](tools/assets/gen_racer_audio.py): `thunder_crack.wav`, `puddle_splash.wav`, `rubber_debris.wav`, `tunnel_ambience_loop.wav` (Voice-Budget von `SoundEngine` beim Hinzufügen des Tunnel-Loops mitprüfen).

### Verbindliche End-to-End-Abnahme
```bash
# 1. Alle Car- & Scenery-GLBs validieren (inkl. neuer externer glTFs)
node games/3d-racer/tools/validate_racer_glb.mjs \
  games/3d-racer/assets/models/car/*.glb \
  games/3d-racer/assets/models/beach/*.glb \
  games/3d-racer/assets/models/alpine/*.glb \
  games/3d-racer/assets/models/canyon/*.glb && \
# 2. Audio & Shader kompilieren (erst Engine-SPIR-V, dann Racer-SPIR-V, dann Checks)
python3 games/3d-racer/tools/assets/gen_racer_audio.py && \
node engine/scripts/compile_shaders_spirv.mjs && \
node games/3d-racer/tools/compile_racer_shaders.mjs && \
node engine/scripts/compile_shaders_spirv.mjs --check && \
python3 engine/scripts/check_layering.py && \
python3 engine/scripts/check_shader_sync.py && \
# 3. CMake Build & Unit-Tests (inkl. Reverse, Rival-Rival-Kollision, Puddle-Aquaplaning)
cmake --build build/Release --target 3d_racer racer_sim_tests bgl_unit_tests -j && \
ctest --test-dir build/Release --output-on-failure -R "racer|Rendering|Smoke" && \
# 4. Visuelle Headless-Abnahme (alle Biome, neue Autos, Regen, Nacht, Tunnel)
./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/coupe.json --headless --frames 30 --screenshot /tmp/v04_beach_ferrari.png && \
./build/Release/3d_racer --track data/tracks/coral_coast.json --car data/cars/apex_s.json --weather rain --time night --headless --frames 30 --screenshot /tmp/v04_night_rain.png && \
./build/Release/3d_racer --track data/tracks/alpine_ridge.json --car data/cars/phantom_r.json --weather rain --headless --frames 30 --screenshot /tmp/v04_alpine_snow.png && \
./build/Release/3d_racer --track data/tracks/red_rock_arch.json --car data/cars/apex_s.json --time sunset --headless --frames 30 --screenshot /tmp/v04_canyon_sunset.png
```
