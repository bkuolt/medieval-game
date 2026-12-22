# AI-Instructions: Grafik, Shader, Assets, HUD & Sound (`bgl v1.6.0`)

**Rolle des Dokuments:** Technische **AI-Implementierungsanleitung** (für Gemini Neon / Coding-Agenten)  
**Status:** Neon-optimierte Render-, Asset- & Audio-Bauanleitung (alle Pipeline-States, Bindings, Struct-Größen und Shader-Verträge direkt gegen `bgl v1.6.0` und `game/src/render/WaterPass.cpp` verifiziert)  
**Ziel für Prototyp v0.1:** Visuell & akustisch **möglichst exakt am Strand-Zielbild [`image.png`](image.png) (*Coral Coast Loop*)**.  
**Verwandte Dokumente:** [`ai-instructions-game-engine.md`](ai-instructions-game-engine.md) (AI-Instructions: Engine-Patches, Sim, Runtime, UI/WGPU-Optimierungen) · [`uebersicht-gameplay.md`](uebersicht-gameplay.md) (Übersicht: Gameplay, Track-JSON-Schema, Meilensteine)

---

## 1. Foto-am-Strand-Abgleich ([`image.png`](image.png)): Visuelle Pflicht-Checkliste (v0.1)

* **Hero-Coupé (`coupe.glb`):** Glossy-White Clearcoat (`clearcoat=1.0`, `roughness=0.22`) GT-Coupé mit **Widebody-Kotflügelverbreiterungen**, weißer **Kennzeichen-Mulde**, **Heckdiffusor mit Finnen**, **doppelten Cyan-Rennstreifen** über Dach, Heck **und Heckflügel**, **durchgehender Cyan-LED-Leiste + C-Rückleuchten** (`emissiveStrength=2.4` + `daytimeEmissiveScale=1.0`), **Doppelauspuff** mit orange glühendem Backfire-Kegel, 6-Speichen-Alufelgen mit **sichtbaren Bremsscheiben/-sätteln**, getönten Scheiben + dunkler Cockpit-Silhouette, **sichtbarem Gegenlenken (`±26°`)** und sattem Kontaktschatten.
* **Strecke & Strand:** Kühlgrauer Asphalt mit Längskörnung, **subtiler Gummi-Ideallinie** in Kurven, gestrichelter Mittellinie + weißen Randlinien (`fwidth()`), leicht erhöhten **3D-Curbs** (rot-weiß, nur Kurven-Scheitel), **türkis-weißen NJ-Betonbanden** (`ConcreteCyanWhite`, **schattenwerfend via `OnRenderShadow`!**), schmalem Sand-/Gras-Randstreifen am Klippenfuß mit Agaven/Küstenbüschen, orange gerahmten **`>`-Chevron-Schildern**, gebogenen grauen Straßenlaternen, facettierten Ocker-Klippen, Palmen (verstärktes Wind-Wiegen `4.5×`), Sandstrand mit bunten Schirmen/Liegen/Pavillons, Küstendorf in der Bucht, **Leuchtturm auf Landzunge** + Fels-Inselchen und **Ozean mit 2–3 weißen Brandungswellen-Kämmen**.
* **Einheitliche Licht-/Schatten-Harmonie:** `pbr.wgsl`, `track.wgsl` und `beach_terrain.wgsl` verwenden exakt dieselbe **`skyFill`**- (kühle blaue Schatten) und **`horizonFog`**-Formel.
* **VFX & HUD:** Dichter weiß-grauer Drift-Qualm (mit Boden-Proximity-Fade gegen harte Asphalt-Schnittkanten), **geschwindigkeits-gestreckte orange HDR-Funken**, Backfire/Nitro-Flammen, `SkidmarkPass`, `Exo2-ExtraBoldItalic.ttf` (`tabularDigits`) für `LAP 1/3`, `TIME 0:42.18`, `DRIFT +1,250 PTS` (gold-oranger Verlauf), `182 KM/H`, `GEAR 4`, **`-12°` schräger Cyan-`BOOST`-Balken** (`UI-3`) und **runde rotierende 2D-Minimap mit Küsten-/Nebenstraßen-Silhouette**.

---

## 2. Grafik-Feature-Matrix & Risikofallen

| # | Feature | Status | Lösung / Paket | Prio |
| :-: | :--- | :---: | :--- | :---: |
| 1 | WebGPU / Vulkan Dual-RHI (`RGBA16Float`, `4× MSAA`, `Depth24Plus`) | ✅ | Direkt nutzbar | MUST |
| 2 | glTF 2.0 Loader & Child-Node-Animation | ✅ | `FastGltfLoader`, `SceneNode` | MUST |
| 3 | Factor-Only PBR + Clearcoat + Transmission | ✅ | `pbr.wgsl` (+ `WGPU-1b` Early-Out) | MUST |
| 4 | HDR-Emissive bei Tag (Cyan-LEDs) | 🟡 | `styleParams.x = 1.0` (`E2-Render`) | MUST |
| 5 | Soft Comic-PBR (`skyFill` + `rimLight`, ohne Ink-Outlines) | 🟡 | `styleParams.y/w` in `pbr/track/terrain.wgsl` | SHOULD |
| 6 | Prozeduraler Asphalt, Ideallinie, 3D-Curbs, 3 Banden, Boost-Pads | ❌ | **`Pass R1` (`TrackPass` + `track.wgsl`)** | MUST |
| 7 | Schattenwurf für Banden, Brücken, Felsbogen | ❌ | **`E4-Shadow` (`OnRenderShadow`) + `vs_track_shadow`** | MUST |
| 8 | Directional Shadow Map (`2048²` PCF / v0.2 2-Kaskaden-CSM) | 🟡 | `SetFocusRegion(carPos, 85 m)` | MUST |
| 9 | Kamera-Roll (`±2.5°`), `near=0.25`, `far=2500 m` | 🟡 | **`E1` (`Camera`)** | MUST |
| 10 | GPU-Instancing + verstärkter Palmen-Wind | ✅ / 🟡 | `styleParams.z = 4.5f` (`E2-Render`) + `150 m`-Cluster | MUST |
| 11 | Küsten-Terrain (Sand + facettierte Klippen + Korridor-Aussparung) | ❌ | **`Pass R2` (`BeachTerrainPass`)** | MUST |
| 12 | Stilisierter Ozean + 2–3 Brandungswellen | 🟡 | **`Pass R3` (`OceanPass`)** nach `water.wgsl` | MUST |
| 13 | Himmel & animierte Wolken pro Biom | 🟡 | **`E3-Sky` (`Skybox`)** | SHOULD |
| 14 | Konfigurierbarer Biom-Horizont-Fog | 🟡 | **`E2-Render` (`HorizonFogConfig`)** | MUST |
| 15 | Skidmarks, Qualm (Boden-Fade), gestreckte Funken, Backfire | 🟡 / ❌ | **`Pass R4` (`SkidmarkPass`) + `Pass R5` (`RacerVfx`)** | MUST |
| 16 | Post-Processing (`ACES`, `ssr=false`, `grain=0`, `chroma=0`) | 🟡 | Preset in `RacerApp::Initialize()` (§3.7) | MUST |
| 17 | Arcade-HUD + `-12°` Boost-Bar + runde Minimap mit Küsten-Silhouette | 🟡 / ❌ | **`Pass R6` (`MinimapPass` + `RacerHud` + `UI-2`/`UI-3`)** | MUST |
| 18 | Audio: Loops + One-Shots + RPM-Pitch | ❌ | **`E5` (`SoundEngine`) + `RacerAudio` (§6)** | MUST |

---

## 3. Exakte Render-Passes & Shader-Verträge (`3d-racer/src/render/` — Pakete `R1–R6`)

> **Verbindliche RHI-Konventionen (`game/src/render/WaterPass.cpp` als Vorlage):**
> * Alle WGSL-Dateien liegen in `3d-racer/src/render/shaders/` und werden via `bgl::gpu::ShaderManager::CompileShaderModule(device_, wgslSource, {}, label)` kompiliert.
> * **Opaque/Transparent HDR-Pass:** `colorTargets = {{ .format = bgl::gpu::Context::GetHdrFormat(), ... }}`, `depthFormat = bgl::rhi::Format::Depth24Plus`, `sampleCount = std::max(1u, sampleCount)` (i.d.R. `4`).
> * **Swapchain-Overlay (`OnRenderOverlay`):** `colorTargets = {{ .format = swapchainFormat, .blend = BlendState::AlphaBlend(), .writeMask = All }}`, **`depthStencil = std::nullopt`**, **`sampleCount = 1`**.
> * **Shadow-Pass (`OnRenderShadow`):** `colorTargets = {}`, **`depthStencil = { .format = Depth32Float, .depthWriteEnabled = true, .depthCompare = LessEqual, .depthBias = 2, .depthBiasSlopeScale = 2.0f }`**, **`sampleCount = 1`**, **OHNE `SceneGlobalsBindGroup`**!

### Pass `R1` — `TrackMeshBuilder` + `TrackPass` (`track.wgsl`) *(Neon: Medium)*
* **Dateien:** `3d-racer/src/render/TrackMeshBuilder.hpp/.cpp`, `TrackPass.hpp/.cpp`, `shaders/track.wgsl`
* **Vertex-Layout (`TrackVertex`, 48 B, `static_assert(sizeof(TrackVertex) == 48)`):**
  ```cpp
  struct TrackVertex {
      glm::vec3 position{0.0f}; // @location(0) Float32x3
      glm::vec3 normal{0.0f};   // @location(1) Float32x3
      glm::vec2 uv{0.0f};       // @location(2) Float32x2 (x = Querprofil u [0..1] auf Asphalt, y = s in m)
      glm::vec4 attrs{0.0f};    // @location(3) Float32x4 (x = surfaceId 0..5, y = kappa, z = side -1/+1, w = ao)
  };
  ```
* **Uniforms & BindGroups:**
  * `@group(0)`: `pipelineManager.GetSceneGlobalsBindGroupLayout()` (liefert `sceneLighting` + `shadowMap` + `shadowSampler` + `envCubemap`).
  * `@group(1)` (`TrackUniforms`, `144 B`, `static_assert`): `mat4 viewProj`, `mat4 lightViewProj`, `vec4 params` (`x=timeSec`, `y=trackWidthM`, `z=isNight`, `w=0`).
  * **Shadow-Pipeline (`vs_track_shadow`, kein Fragment-Shader bzw. leer):** `@group(0)` = eigenes `TrackShadowUniforms` (`mat4 lightViewProj`, `64 B`)!
* **`TrackMeshBuilder::Build(const TrackSpline&, const std::vector<BoostPadDef>&)` Querschnitte:**
  * `surfaceId = 0` (Asphalt): Quersegmente über `width(s)`; `uv.x = 0..1` über Fahrbahnbreite, `uv.y = s`.
  * `surfaceId = 1` (3D-Curb): Breite `0.85 m`, Höhe `+0.06 m` abgeschrägt, nur wo `curbLeft`/`curbRight == true`.
  * `surfaceId = 2` (Betonbande `ConcreteCyanWhite`): NJ-Profil `0.38 m` breit, `0.95 m` hoch (leicht angeschrägt) → wird in `TrackMeshBuilder` gebaut und wirft über `OnRenderShadow` echte Schatten!
  * `surfaceId = 3` (Metall-Leitplanke `MetalGuardrail`), `surfaceId = 4` (Promenade/Randstreifen `1.4 m` außen), `surfaceId = 5` (Boost-Pad-Overlay-Quad `+0.015 m` über Asphalt).
* **Fragment-Logik (`fs_track`):**
  * `surfaceId == 0`: Kühles Asphaltgrau (`vec3(0.18, 0.19, 0.21)`) + Längskörnung (`sin/hash(uv.x*160, uv.y*3.5)`), **dunkle Gummi-Ideallinie** verschoben nach `-clamp(attrs.y * 8.0, -0.32, 0.32)` (`mix` auf `0.11`), **weiße Seitenlinien** bei `uv.x < 0.035 || uv.x > 0.965` & **gestrichelte Mittellinie** (`abs(uv.x - 0.5) < 0.014 && fract(uv.y / 9.0) < 0.45`) geglättet mit `fwidth(uv.x)`.
  * `surfaceId == 1`: Rot/Weiß-Wechsel alle `1.8 m` (`step(0.5, fract(uv.y / 3.6))`).
  * `surfaceId == 2`: Türkis (`vec3(0.08, 0.72, 0.74)`) / Weiß alle `3.0 m` + dunkle Blockfuge (`fract(uv.y / 3.0) < 0.04`).
  * `surfaceId == 5`: Animierte Cyan-Pfeile (`vec3(0.2, 1.8, 2.2)` HDR → Bloom!) scrollend mit `params.x`.
  * **Einheitliches Licht:** 9-Tap-Tent-PCF (`terrain.wgsl:106–129`) + **`skyFill` (`sceneLighting.styleParams.w`)** + **`horizonFog` (`sceneLighting.horizonFogColor/Params`)** identisch zu `pbr.wgsl`!
* **Frustum-Culling:** `TrackMeshBuilder` unterteilt die Strecke optional in `~150 m`-Chunks mit je einer `core::AABB` und prüft gegen `Frustum::FromViewProjection(viewProj)`.

### Pass `R2` — `BeachTerrainPass` (`beach_terrain.wgsl`) *(Neon: Medium)*
* **Dateien:** `BeachTerrainPass.hpp/.cpp`, `shaders/beach_terrain.wgsl`
* **Mesh-Generierung:** Grid `[-1400..+1400 m]` (feiner `6 m` Schritt im Zentrum `[-450..+450 m]`, gröber im Fernring, oder `128×128` adaptives Grid). Jeder Vertex wird gegen `TrackSpline::ProjectPoint` getestet: wenn `|d| < width/2 + 1.8 m` **und `!sample.isElevatedBridge`**, wird `y = min(y, trackY - 0.35f)` abgesenkt (glatter Übergang über `4 m` Margin).
* **Vertex (`TerrainVertex`, 40 B):** `position (vec3)`, `normal (vec3)`, `zones (vec4: x=sandWeight, y=cliffWeight, z=grassWeight, w=shoreDistM)`.
* **Shader:** Layouts `[GetSceneGlobalsBindGroupLayout(), terrainBgl_]`; steile Normalen (`1.0 - N.y > 0.32`) → facettiertes Ocker-Sandstein-Shading (`vec3(0.74, 0.56, 0.38)`); flach & nah an `y = 0` → Goldsand (`vec3(0.84, 0.72, 0.50)`); höher → Küstengrün (`vec3(0.28, 0.48, 0.22)`). Gleicher 9-Tap-PCF + `skyFill` + `horizonFog` wie `TrackPass`!

### Pass `R3` — `OceanPass` (`ocean.wgsl`, direkte Vorlage: `game/src/render/WaterPass.cpp`) *(Neon: Medium)*
* **Dateien:** `OceanPass.hpp/.cpp`, `shaders/ocean.wgsl`
* **Uniforms (`OceanUniforms`, 144 B, `static_assert`):**
  ```cpp
  struct alignas(16) OceanUniforms {
      glm::mat4 viewProj{1.0f};
      glm::vec4 oceanParams{0.0f, 0.0f, 0.0f, 0.0f};      // x = timeSec, y = waterY (0.0), z/w = reserved
      glm::vec4 sunDir{0.35f, 1.0f, 0.25f, 0.0f};
      glm::vec4 cameraPos{0.0f};
      glm::vec4 horizonFogColor{0.72f, 0.87f, 0.95f, 140.0f};
      glm::vec4 horizonFogParams{0.0011f, 0.88f, 28.0f, 0.0f};
  };
  static_assert(sizeof(OceanUniforms) == 144);
  ```
* **Bindings:** `@group(0)`: `@binding(0)` `OceanUniforms`, `@binding(1)` `envCubemap`, `@binding(2)` `envSampler`. **Pflicht in `RacerApp::Initialize()`:** `oceanPass_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(), pipelineManager_.GetDefaultSampler());`.
* **Geometry & Brandung:** Grid `[-2500..+2500 m]` auf `Y = 0.0`; nutzt `bgl::core::Vertex` mit `tangent.x = shoreDepth` (`max(0.0f, -terrainHeightAt(x, z))`). Im Fragment-Shader:
  * Tiefen-Absorption (`shoreDepth < 5 m` leuchtendes Türkis `vec3(0.08, 0.72, 0.74)` → draußen tiefes Azur `vec3(0.04, 0.30, 0.56)`).
  * **2–3 gestaffelte Brandungswellen-Kämme** bei `shoreDepth ∈ (0.05 m .. 4.5 m)`:
    `let surfWave = pow(max(0.0, sin(shoreDepth * 2.4 - t * 2.2)), 6.0) * smoothstep(4.5, 0.2, shoreDepth);` + weißer Ufersaum bei `shoreDepth < 0.22 m`!
  * Fresnel + `envCubemap` + `pow(NdotH, 160.0) * 2.2` Sonnenglitzern + `horizonFog`!
* **Pipeline:** `AlphaBlend()`, `depthWriteEnabled = false`, `depthCompare = LessEqual`, `sampleCount = sampleCount`.

### Pass `R4` — `SkidmarkPass` (`skidmark.wgsl`) *(Neon: Low–Medium)*
* Vorallokierter Ring-Buffer (`2048` Quads = `8192` `SkidVertex { vec3 pos; vec2 uv; float alpha; }` = `24 B`, `12288` `uint32_t` Indices; `0` Heap-Allokationen!).
* Pro Drift-/Brems-Tick wird je 1 Segment hinter `RL` & `RR` bei `trackY + 0.025f` per `WriteBuffer` an den Ring-Cursor geschrieben. Pipeline: `AlphaBlend()`, `depthWriteEnabled = false`, `depthBias = -2`, `sampleCount = sampleCount`.

### Pass `R5` — `RacerVfx` (`bgl::gpu::SpriteRenderer`) *(Neon: Low–Medium)*
* **Texturen beim Init (0 Dateien nötig):** `smokeTex = SpriteTexture::CreateRadialGlow(64, ...)`, `sparkTex = SpriteTexture::FromRGBA8(64, 16, streakData)` (länglicher heller Kern + oranger Halo), `flameTex = SpriteTexture::CreateRadialGlow(64, ...)`.
* **Qualm:** `Billboard` an `Socket_Smoke_RL/RR`, `y = max(pos.y, trackY + 0.25f * size)` (verhindert harte Boden-Schnittkante in v0.1!), `SpriteBlend::Alpha`, hellgrau-weiß `{0.92, 0.94, 0.96, alpha}`, wächst von `0.45 m` auf `1.85 m`.
* **Gestreckte Funken:** Projiziere Velocity `v` in View-Space (`vCam = mat3(viewMat) * vel`), `billboard.rollRad = std::atan2(vCam.y, vCam.x)`, `BillboardMode::ScreenAligned`, `size = {0.42f, 0.045f}`, `SpriteBlend::Additive`, HDR `color = {3.2f, 1.5f, 0.35f, a}`.
* **Backfire/Nitro:** An `Socket_Exhaust_L/R` (`Additive`, orange-rot `{3.5f, 1.1f, 0.25f, a}` bzw. cyan-weiß `{0.8f, 2.4f, 3.6f, a}` bei Nitro).

### Pass `R6` — `MinimapPass` (`minimap.wgsl`) & `RacerHud` (`bgl::ui`) *(Neon: Medium)*
* **`MinimapPass` (`OnRenderOverlay`):**
  * **Pipeline:** `colorTargets = {{ .format = swapchainFormat, .blend = BlendState::AlphaBlend(), .writeMask = All }}`, `depthStencil = std::nullopt`, `sampleCount = 1`, `cullMode = CullMode::None`.
  * **Uniforms (`MinimapUniforms`, 64 B):** `vec4 centerRadiusPx` (`cx, cy, radiusPx, aspect`), `vec4 carPose` (`carX, carZ, sinHeading, cosHeading`), `vec4 mapScale` (`worldRangeM = 220.0f`, `vpW`, `vpH`, `0`).
  * **Geometrie:** (1) Kreis-Hintergrund-Quad; (2) optionale graublaue **Küsten-/Nebenstraßen-Kontext-Polygone** (aus `tracks/coral_coast.json` geladen); (3) **Strecken-Strip** (dunkle Outline-Breite + helle weiße Innenlinie); (4) **zentrierter Spieler-Pfeil**. Im Vertex-Shader werden Welt-XZ-Koordinaten durch `carPose` um den Spieler rotiert; im Fragment-Shader werden Elemente außerhalb des Kreises (`length(localPos - centerPx) > radiusPx`) verworfen und ein `2 px` weißer Ring-Rand gezeichnet!
* **`RacerHud` (`bgl::ui`, Vorlage `game/src/render/GameHud.cpp`):**
  * Font: `ui_.LoadFont("hud", "3d-racer/assets/fonts/Exo2-ExtraBoldItalic.ttf", 36.0f)`.
  * Alle Ziffern (`TIME`, `LAP`, `KM/H`, `GEAR`, `DRIFT +PTS`) mit `tabularDigits = true` (`UI-2`) + schwarzer Outline (`outlineWidth = 3.0f`, `outlineColor = {0,0,0,0.92f}`).
  * `BOOST`-Balken unten rechts nutzt `UI-3` (`extra = -0.21f` für `-12°` Parallelogramm-Skew, cyanfarbener Rahmen + weiß-cyanfarbener Gradient + Segment-Trenner bei `33.3 %` und `66.6 %`).
  * `DRIFT +1,250 PTS`: World-to-Screen neben Fahrzeug (`GameHud.cpp:549–564`) mit warm-goldener Farbe `{1.0f, 0.85f, 0.25f, 1.0f}` + PulseScale-Tween bei Banking.

### 3.7 Post-Processing & *Coral Coast Loop* Look-Preset (in `RacerApp::Initialize()`)
```cpp
skybox_.SetForceProcedural(true);
skybox_.SetProceduralStyle({0.10f, 0.40f, 0.88f}, {0.58f, 0.83f, 0.96f}, 0.48f);

pipelineManager_.SetToneMapOperator(bgl::gpu::ToneMapOperator::ACES);
pipelineManager_.SetExposure(1.05f);
pipelineManager_.SetHorizonFog({.color = {0.72f, 0.87f, 0.95f}, .startDistance = 140.0f,
                                .density = 0.0011f, .maxBlend = 0.88f, .heightFadeEnabled = false});
pipelineManager_.SetStyleConfig({.daytimeEmissiveScale = 1.0f, .rimLightStrength = 0.20f,
                                 .foliageWindScale = 4.5f, .shadowFillBoost = 0.14f});
SetShadowFocusRadius(85.0f);

auto& pp = pipelineManager_.GetPostProcessPass();
pp.SetSsrEnabled(false);             // WICHTIG: sonst Spiegelglanz auf Asphalt/Sand!
pp.SetFilmGrainIntensity(0.0f);
pp.SetChromaticAberration(0.0f);     // Bei aktivem Boost dynamisch auf 0.15f
pp.SetVignetteIntensity(0.06f);      // Bei aktivem Boost dynamisch auf 0.28f
pp.SetBloomThreshold(1.10f);
pp.SetBloomIntensity(0.45f);
pp.SetSsaoIntensity(0.45f);
pp.SetLensFlareIntensity(0.28f);
pp.SetGodRaysIntensity(0.20f);
```

---

## 4. Alle 4 Biome, Tageszeiten & Grafik-Budgets

| Biom | Himmel / Fog-Palette | Terrain & Material-Besonderheit | Props / Landmarken |
| :--- | :--- | :--- | :--- |
| **#1 Beach Promenade** *(v0.1)* | Azur, Türkis-Weiß-Fog (`140 → 2200 m`) | Sandstrand, facettierte Ocker-Klippen, `OceanPass` (2–3 Brandungswellen) | Palmen, Schirme, Liegen, Pavillons, **Leuchtturm**, Küstenhäuser, Felsinsel, Laternen, Chevrons |
| **#2 Alpine Pass** | Tief-Azur, Weiß-Blau-Fog (`180 → 2800 m`) | Almwiesen, Granit, **Schnee-Höhen-Tint**, `MetalGuardrail` | Fichten, Lawinenzäune, Chalets, sichtbare Tal-Serpentinen |
| **#3 Red Rock Canyon** | Warm-Azur, Gold-Sand-Fog (`150 → 2400 m`) | Oranger Wüstenboden, **Schicht-Rock-Shading** | **Überkopf-Sandsteinbogen** (`OnRenderShadow`), Mesas, Saguaros, Feigenkakteen |
| **#4 Coastal City** | Klarer Küsten-Himmel, Silber-Blau-Fog (`160 → 2400 m`) | Viadukt (`isElevatedBridge`), `OceanPass`, **Hochhaus-Fensterraster** | **Hängebrücke**, **Überkopf-Gantries**, Glas-Hochhäuser, Segelboote, Stadtbäume |

* **v0.2–v0.4:** Ghost Car (`alpha=0.38`, Cyan-Emissive `1.2`, `castsShadow=false`), Sunset/Night-Neon (`SetTimeOfDay` + 2 `Spot`-Scheinwerfer `Headlight_L/R` an `Car_Root`), animierte Start-Ampel an `start_arch.glb`, rotierender Leuchtturm-Kegel.
* **Performance-Zielwerte (Native Vulkan & WebGPU):** **60 FPS** @ 1080p, **< 150 Draw Calls/Frame** (Props in `~150 m`-GPU-Instancing-Clustern), **0** Heap-Allokationen im Render-Loop.

---

## 5. 3D-Assets, Blender 5.0.1 Generatoren & Fonts (`3d-racer/tools/assets/`)

### 5.1 Blender 5.0.1 Pipeline & `validate_glb.mjs`-Regeln
Analog zu `game/tools/assets/` (`bpy` headless mit `/usr/bin/blender` 5.0.1):
```bash
blender --background --python 3d-racer/tools/assets/gen_car.py
blender --background --python 3d-racer/tools/assets/gen_beach_props.py
node game/tools/validate_glb.mjs 3d-racer/assets/models/*/*.glb
```
**Pflichtregeln für alle `.glb`:**
1. Alle Primitives trianguliert (`mode = 4`), `NORMAL` **und** `TEXCOORD_0` vorhanden (auch bei Factor-Only-PBR — in Blender `uv_layer` anlegen / Smart UV Project!).
2. Y-Up, Auto-Vorwärts **`-Z`**, Bodenkontakt **`min.y ∈ [-0.08, +0.08]`** (Ziel: `0.000`).
3. **Factor-Only PBR** (`baseColorFactor`, `metallicFactor`, `roughnessFactor`, `KHR_materials_clearcoat`, `KHR_materials_emissive_strength`) — keine großen Bitmaps.
4. **Font (`3d-racer/assets/fonts/`):** `Exo2-ExtraBoldItalic.ttf` *(SIL OFL, Google Fonts)*.

### 5.2 Stückliste & Exakte Rig-Specs (v0.1 *Coral Coast Loop*)

#### `3d-racer/assets/models/car/coupe.glb` (`3.500 – 6.500` Tris)
* **Maße (abgestimmt auf `coupe.json`):** Länge `4.35 m` (`Z ∈ [-2.175, +2.175]`), Breite `1.92 m` (`X ∈ [-0.96, +0.96]`), Höhe `1.28 m` (`Y ∈ [0.0, 1.28]`), Radstand `2.62 m` (`Z_front = -1.31 m`, `Z_rear = +1.31 m`), Spurweite `1.66 m` (`X = ±0.83 m`), Radradius `0.34 m` (Radmittelpunkt bei `Y = 0.34 m`!).
* **Pflicht-Nodes (exakte Schreibweise für `SceneNode`-Lookup!):**
  * `Car_Root` → `Body_Mesh` (Karosserie inkl. Widebody-Radläufe, Frontsplitter, Seitenschweller, Heckflügel mit Twin-Stripes, Diffusor-Finnen, Kennzeichen-Mulde), `Glass_Mesh` (`Glass_Tinted`, `transmission=0.65`), `Interior_Silhouette` (Sitze/Käfig), `Taillight_Cyan_LED` (`LED_Taillight_Cyan`: `emissive={0.10, 0.92, 1.0}`, `emissiveStrength=2.4`), `Wheel_FL`, `Wheel_FR`, `Wheel_RL`, `Wheel_RR` (jeweils Pivot im Radzentrum + `Brake_Caliper` im Radhaus), `Socket_Exhaust_L`, `Socket_Exhaust_R` (bei `X=±0.46, Y=0.24, Z=+2.12`), `Socket_Smoke_RL`, `Socket_Smoke_RR` (bei `X=±0.83, Y=0.08, Z=+1.42`).

#### Küsten-Props (`3d-racer/assets/models/beach/`)

| Datei | Tri-Budget | Maße (`min.y = 0`) | Besonderheiten |
| :--- | :---: | :--- | :--- |
| `palm_a.glb`, `palm_b.glb` | `400 – 700` | `8–10 m` / `6–8 m` | Gekrümmter segmentierter Stamm + 8–10 Wedel; `IsFoliage` (Wind nutzt `localPos.y`!) |
| `cliff_a.glb`, `cliff_b.glb` | `250 – 500` | `12×8×10 m` / `18×10×14 m` | Facettierte Ocker-Sandstein-Klippen (Flat Shading) |
| `lighthouse.glb` | `600 – 1.000` | `24 m` hoch | Weißer Turm, rote/dunkle Kuppel + Wärterhaus |
| `umbrella_a/b.glb` | `150 – 250` | `2.4 m` | Streifen-Schirme (Rot/Gelb, Cyan/Weiß) |
| `lounger.glb` / `pavilion.glb` | `120–350` | `2.0×0.7 m` / `4×4×3 m` | Holz-Liege / weißes Zelt-Pavillon |
| `coastal_house_a/b.glb` | `250 – 500` | `8–12 m` | Weiße/Terracotta-Küstenhäuser |
| `chevron_sign.glb` | `60 – 120` | `2.1 m` | Pfosten + orange gerahmtes `>`-Schild (3 Materialien, 0 Textur!) |
| `streetlamp.glb` / `start_arch.glb` | `150 – 700` | `6.5 m` / `16 m` Spanne | Gebogener Lichtmast / Start-Ziel-Portal mit Cyan-Akzenten |
| `shrub_flower.glb` / `rock_islet.glb` | `120 – 250` | `1.2 m` / `5×4×4 m` | Klippenfuß-Agave/Busch mit Blüten / Meeresfelsen |

---

## 6. Audio- & Sound-Spezifikation (`3d-racer/assets/audio/` & `RacerAudio`)

### 6.1 Prozeduraler Generator `gen_racer_audio.py` (Vorlage: `game/tools/assets/gen_audio.py`)
* **Format:** 16-bit PCM Mono `.wav` (`44100 Hz` für Loops & Abschluss-Akkorde, `22050 Hz` für kurze UI-/SFX-One-Shots).
* **Loop-Pflicht:** Alle Loop-Dateien per periodischer Phasen-Ausrichtung (ganzzahlige Perioden im Buffer) oder `40 ms` Crossfade-Loop **knackfrei** erzeugen!
* **Master-Normalisierung:** Peak aller Dateien auf **`-3 dBFS` (`0.707`)** normalisieren (kein Clipping bei 4+ gleichzeitigen Sounds).
* **v0.2+ Upgrade:** Austausch der `.wav`s gegen echte CC0-Aufnahmen (*Freesound.org CC0*, *Kenney.nl*, *Sonniss GDC*).

### 6.2 Komplette Sound-Stückliste & Echtzeit-Formeln (`RacerAudio`)

#### Kontinuierliche 2D-Loops (`PlaySound2D(..., loop = true)`)
| Dateiname | Sound-ID | Dauer | Modulation in `RacerAudio::Update` (`EMA tau = 0.04 s`) |
| :--- | :--- | :---: | :--- |
| **`engine_loop.wav`** | `"engine"` | `2.0 s` | `pitch = 0.70f + 1.18f * rpm01 + (boost ? 0.14f : 0.0f)`, `vol = 0.38f + 0.34f * throttle + 0.12f * boost` (Sägezahn + 2./3./6. Harmonische + Tiefpass) |
| **`tire_screech_loop.wav`** | `"screech"` | `1.5 s` | Aktiv `|beta| > 12°`; `vol = smoothstep(12°,28°,|beta|) * clamp(speedKmh/140,0,1) * 0.62f`, `pitch = 0.92f + 0.20f * (|beta|/40°)` (`950 + 1850 Hz` Bandpass-Rauschen) |
| **`wall_scrape_loop.wav`** | `"scrape"` | `1.0 s` | Aktiv in `WallSlide`; `vol = clamp(speedKmh/180, 0.15f, 0.65f)` else `0.0f`, `pitch = 0.85f + 0.35f * (speedKmh/240)` |
| **`boost_loop.wav`** | `"boost_loop"` | `1.5 s` | Aktiv solange Nitro brennt (`vol = 0.55f`, Fade-out in `0.15 s`) |
| **`curb_rumble_loop.wav`** | `"curb"` | `0.8 s` | Aktiv bei `onCurb`; `vol = clamp(speedKmh/160, 0.10f, 0.45f)`, `pitch = 0.75f + 0.55f * clamp(speedKmh/240, 0, 1)` (`45–90 Hz` Pulse) |
| **`wind_rush_loop.wav`** | `"wind"` | `2.0 s` | Aktiv `speedKmh > 140`; `vol = smoothstep(140, 295, speedKmh) * 0.32f` |
| **`ocean_surf_loop.wav`** | `"ocean"` | `4.0 s` | Leise Küsten-Atmosphäre (`vol = 0.14f`, gedämpft in Klippen-Passagen) |

#### 2D-One-Shots (`PlaySound2D(..., loop = false)`)
| Dateiname | Trigger | Dauer | Cooldown / Besonderheit |
| :--- | :--- | :---: | :--- |
| **`countdown_beep.wav`** / **`countdown_go.wav`** | `3, 2, 1` / `GO!` | `0.18 / 0.45 s` | `523 Hz` / `1046+784 Hz` |
| **`start_boost.wav`** | Start-Boost Timing-Fenster | `0.55 s` | Turboknall + Sweep |
| **`gear_shift.wav`** | Gangwechsel | `0.14 s` | `0.25 s` Cooldown, subtiler Pop (`vol 0.30`) |
| **`boost_ignite.wav`** | Nitro-Zündung | `0.45 s` | `0.25 s` Cooldown; duckt `"engine"` für `0.25 s` um `-15 %` |
| **`exit_boost_mini/super/ultra.wav`** | Exit-Boost Tier 1 / 2 / 3 | `0.30–0.60 s` | `0.20 s` Cooldown, 1→2→3-Ton-Chime + Zischen |
| **`drift_bank.wav`** / **`combo_lost.wav`** | Exit (`>= +150 PTS`) / harter Crash | `0.28 / 0.35 s` | `E6→B6` Chime / Dumpfer Thud + Buzz (`0.50 s` Cooldown) |
| **`wall_impact.wav`** / **`boost_pad.wav`** | Einschlag (`> 25°`) / Boost-Pad | `0.25 / 0.40 s` | `0.35 s` / `0.50 s` Cooldown |
| **`checkpoint_split.wav`** / **`wrong_way_beep.wav`** | Sektor-Split / `WRONG WAY!` | `0.25 / 0.20 s` | Split bei grünem Delta Pitch `1.12f`; Wrong-Way `0.80 s` Intervall |
| **`lap_complete.wav`** / **`new_record.wav`** | Runde 1–2 / Runde 3 / Rekord | `0.65 / 1.10 s` | Aufsteigende 3- bzw. 5-Ton-Fanfare |
| **`ui_hover/confirm/back.wav`** | Menü-/Pause-Navigation | `0.08–0.18 s` | Saubere UI-Klicks |

### 6.3 `RacerAudio`-C++-Vertrag (`3d-racer/src/render/RacerAudio.hpp`)
```cpp
class RacerAudio {
public:
    bgl::core::Result<void> Initialize(bgl::audio::SoundEngine& engine, std::string_view audioDir);
    void Update(const sim::ArcadeCarState& car, std::span<const sim::SimEvent> events, float dt);
    void SetVolumes(float master, float engine, float sfx, float ui) noexcept;
    void StopAllLoops() noexcept;
    void Shutdown();
};
```
