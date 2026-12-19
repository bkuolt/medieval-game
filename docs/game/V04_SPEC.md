# 13 – Prototyp v0.4 (Ausführliche Implementierungs-Spezifikation für Schritt-für-Schritt-Umsetzung)

> **Navigation:** [← 12 – Prototyp v0.3 (`0.3`)](./12_prototyp_v03_grafik_natur_npcs_performance.md) · [11 – Landschafts-Konzept](./11_landschafts_konzept.md) · [Master-Übersicht](../Plan.md) · [06 – UI, HUD & Audio](./06_ui_hud_und_audio.md)

Dieses Dokument ist eine **exakt spezifizierte Bauanleitung** auf Basis des getaggten Stands **`0.3`** (`6f1f433`). Jedes Arbeitspaket (`V4-01` bis `V4-09`) enthält **exakte Dateipfade, Shader-Bindings, Struct-Layouts, bekannte Fallstricke (inkl. Unit-Test- und Layering-Constraints) sowie direkte Verifikationskommandos**, sodass die Umsetzung Schritt für Schritt ohne Raten erfolgen kann.

---

## 0. Unverrückbare Engine- & Test-Invarianten (vor jedem Schritt prüfen)

1. **Layering (`python3 engine/scripts/check_layering.py`):**
   - `game/src/sim/` darf **niemals** SDL2, `rhi/`, `gpu/`, `ui/`, `audio/` oder `render/` inkludieren.
   - `engine/src/ui/` (`"src/ui": {"core", "rhi", "ui"}`) darf **niemals** `scene/TextureDecoder.hpp` oder `gpu/` inkludieren! PNG-Dekodierung gehört nach `game/src/render/` (`GameHud.cpp`), Upload der RGBA8-Bytes über neue `UiContext`-Methoden.
2. **Eingebettete UI-Shader (`node engine/scripts/compile_shaders_spirv.mjs`):**
   - `engine/src/ui/UiGpu.cpp` bettet **sowohl `ui.wgsl` als auch `ui.spv` per `#embed`** ein. Nach **jeder** Änderung an `engine/src/ui/shaders/ui.wgsl` zwingend `node engine/scripts/compile_shaders_spirv.mjs` ausführen und per `--check` prüfen!
3. **UBO & Web-Shader-Sync (`python3 engine/scripts/check_shader_sync.py`):**
   - `sizeof(PerDrawUniforms) == 256` (`engine/src/gpu/Uniforms.hpp`), `MaterialUniforms` und `pbr.wgsl` `@group(0)`/`@group(2)`-Bindings müssen synchron mit `engine/web/` bleiben (`check_shader_sync.py` prüft dies).
4. **Terrain- & Sim-Unit-Tests (`game/tests/test_terrain.cpp`, `test_sim.cpp`):**
   - `TerrainWorldTest.VillagePlazaIsFlatAndDry` verlangt `HeightAt(0,0) == 0.0f ± 0.05f`, `HeightAt(-10,-10) == 0.0f ± 0.05f`, `HeightAt(0,0) > kWaterLevel + 0.5f`.
   - `TerrainWorldTest.QuarryPlateauRisesInNorthwest` verlangt `HeightAt(-56,-46) > 5.0f` und `NormalAt(-56,-46).y > 0.5f`.
   - `SettlementWorldTest` platziert ein Haus an Weltposition `(28, 10)` (braucht `normal.y >= 0.88f`) und prüft, dass `Bread` nach 20 s `>= initialBread` bleibt!
5. **Blender-Asset-Exports:**
   - Blender beendet Python-Exceptions ohne Flag oft mit Exit-Code `0`! Immer **`blender -b --python-exit-code 1 --python <script.py>`** nutzen und direkt danach `node game/tools/validate_glb.mjs <pfad/*.glb>` prüfen (`errors: []`).

---

## 1. Übersicht der Arbeitspakete (`V4-01` – `V4-09`)

| Schritt | Paket | Ziel | Primäre Dateien |
|---|---|---|---|
| **1** | `V4-01` + `E-Perf` | **Flüssige flimmerfreie Schatten, Engine-Shadow-Fast-Path & Auswahl-Clean-Up** | `ShadowPass.hpp/.cpp`, `shadow.wgsl`, `terrain.wgsl`, `pbr.wgsl`, `PipelineHelpers.hpp`, `EngineCore.hpp/.cpp`, `MedievalApp.cpp` |
| **2** | `V4-02` + `E-Eng` | **HDR-Bloom, `AgX`, Abend-Glühwürmchen, `lights[32]` & Post-Pass-Hygiene** | `PostProcessPass*.cpp`, `bloom.wgsl`, `tonemap.wgsl`, `gtao_blur.wgsl`, `Uniforms.hpp`, `PipelineRender.cpp`, `pbr.wgsl`, `FloraSystem.cpp`, `medieval_kit.py` |
| **3** | `V4-03` + `E-Eng` | **Realistisches Wasser mit echter Tiefen- & Screen-Refraktion (`OpaqueSnapshot`)** | `Context.cpp`, `Pipeline.hpp`, `EngineCore.cpp`, `WaterPass.hpp/.cpp`, `water.wgsl`, `MedievalApp.cpp` |
| **4** | `V4-04` + `G-Perf` | **Terrain-Höhen, Triplanar-Fels, Rampen, Desire-Paths, `NavGrid` `0 B`-A\* & `TerrainPass`-IB** | `TerrainWorld.hpp/.cpp`, `NavGrid.hpp/.cpp`, `TerrainPass.cpp`, `Logistics.cpp`, `terrain.wgsl`, `medieval_kit.py` |
| **5** | `V4-05` + `E/G-Perf` | **Crossfade-Anims, wachsende Baustellen, Per-Instance-Tint (`64B`), `UpdateTransforms` & `Zero-Scale`** | `VillagerAnim.hpp/.cpp`, `gen_villager.py`, `Scene.hpp/.cpp`, `DrawHelpers.hpp`, `Quadtree.cpp`, `FloraSystem.cpp`, `pbr.wgsl`, `MedievalApp.cpp` |
| **6** | `V4-06` + `G-UI-FPS` | **Stale-Text-Fix in `UiLayout`, `bgl::ui` Icon-Quads, Pergament-HUD & Live-FPS-Zähler** | `UiLayout.cpp`, `UiTypes.hpp`, `UiContext.hpp`, `UiGpu.cpp`, `UiBuilder*.cpp`, `ui.wgsl/.spv`, `gen_ui_icons.py`, `GameHud.hpp/.cpp` |
| **7** | `V4-07` + `G-Perf` | **5 Speisen (`Brot`, `Äpfel`, `Gemüse`, `Käse`, `Fisch`), Dorf-Festmahl, `Logistics`-Cache & Diorama-Level** | `GameTypes.hpp/.cpp`, `Economy.cpp`, `Logistics.cpp`, `SettlementWorld.cpp`, `gen_audio.py`, `AudioAdapter.cpp`, `buildings.json`, `world_01.json` |
| **8** | `V4-08` | **PS5 DualSense Controller, Nahzoom (`4.2 m`) & Schulter-Verfolgerkamera** | `Gamepad.hpp/.cpp`, `EngineCore.cpp`, `MedievalApp.cpp`, `GameHud.cpp` |
| **9** | `V4-09` | **Gesamt-Verifikation, Benchmarks, Vulkan/WebGPU RHI-Check & Multi-Angle Screenshots** | `test_rendering_features.cpp`, `test_terrain.cpp`, `test_sim.cpp`, `ctest`, `--screenshot` |

---

## 2. Exakte Technische Spezifikation pro Paket

### Schritt 1 (`V4-01`) – Flimmerfreie Schatten, Baumstamm-Wind-Fix & Auswahl ohne Debug-AABBs

#### 1A. Warum Schatten aktuell flimmern & genaue Behebung
1. **`engine/src/gpu/ShadowPass.cpp`:**
   - **Problem 1 (`ShadowLod`-Popping):** Zeilen `328-338` schalten `shadowLod` bei `distFocus > focusRadius_ * 0.52f` von `1` auf `2`. Beim Kamera-Pan springt jeder Baum/Hausdach hart zwischen LOD1 und LOD2.
     - **Fix:** Innerhalb des Fokus-Frustums **immer konstant `lodLevel = 1u`** verwenden (Distanz-Cull `distFocus > focusRadius_ + rad + 10.0f` bleibt).
   - **Problem 2 (`zNear`/`zFar`-Fluktuation):** Zeilen `236-256` berechnen `minZ/maxZ` in `ComputeFocusedLightMatrix` über die 8 Ecken von `sceneBounds` (`scene.sceneAABB`), das sich bewegt sobald NPCs laufen!
     - **Fix:** Quantisiere oder fixiere die Tiefenspanne relativ zu einem stabilen Tal-Referenzpunkt: `const glm::vec3 snappedFocusLight{snapX, snapY, std::round(focusLight.z / 0.5f) * 0.5f};` und feste orthografische Z-Spanne `zNear = std::max(-focusLight.z - 65.0f, 0.5f)`, `zFar = zNear + 140.0f` (oder statische Tal-Konstante `[-140..+140, -30..+50]` für die Depth-Ecken).
   - **Problem 3 (`WindSync` + Early-Out):** `ShadowPass::PipelineLayout` besitzt **nur 3 Bind-Groups (`perDrawBgl`, `materialBgl`, `skinBgl`)**, KEIN `sceneGlobals`!
     - **Fix (ohne BGL-Umbau):** `PerDrawUniforms::drawParams` (`engine/src/gpu/Uniforms.hpp:64`, Byte-Offset `240..255`) belegt `.x = lodTransition` und `.y = parallaxScale`, während **`.z` und `.w` ungenutzt** sind!
     - Signaturen erweitern: `ShadowPass::Render(encoder, scene, lightDir, spatialIndex = nullptr, skinFrameId = 0, float windStrength = 0.0f, float windTimeSec = 0.0f)`.
     - Im `ShadowPass::Render`: `prepared.uniforms.drawParams.z = windStrength; prepared.uniforms.drawParams.w = windTimeSec;`.
     - Bei aktivem Wind (`std::abs(windStrength) > 1e-4f && std::abs(windTimeSec - lastWindTime_) > 0.016f`) Cache-Early-Out (`277-281`) umgehen, damit Baumschatten flüssig mitwehen statt einzufrieren (`lastWindTime_` als `float` Member ergänzen).
     - In `PipelineRender.cpp` (`RenderShadowPass`): `shadowPass_.Render(..., windStrength_, weatherTimeSec_);` übergeben.
   - **Problem 4 (Verschwendete Textur-Samplings, verworfenes Quadtree & `CullMode::None` in `ShadowPass.cpp` / `shadow.wgsl`):**
     - `shadow.wgsl:58-63` ruft aktuell für **jedes** opake Fragment mit BaseColor-Textur `textureSample(...)` auf, nur um den Wert wegzuwerfen! -> Mit `if (matUbo.alphaMode != 0u)` kapseln (spart ~90 % aller Shadow-Textur-Fetches!).
     - `ShadowPass.cpp:369` (`&& !isAnimating`) wirft bei jeder glTF-Animation den kompletten `Quadtree` weg und fällt auf volle `TraverseSceneTransforms` zurück -> `&& !isAnimating` entfernen, sodass auch animierte Szenen den Quadtree nutzen.
     - Optional `ShadowPass.cpp:512`: Per-Material-Culling (`doubleSided ? None : Back`) / Front-Cull für Opaque-Geometrie sowie Fokus-Hysterese (`4.0 m` World-Snap + `+4 m` Padding) zur Vermeidung ständiger 2048²-Neuzeichnungen beim langsamen Panning.
2. **`engine/src/gpu/PipelineHelpers.hpp` (Zeile `154-169`, `FillMaterialUniforms`):**
   - **Bugfix:** `name.find("pine") != npos || name.find("birch") != npos` markiert aktuell auch **`mat_pine_bark_tex`** und **`mat_birch_bark_tex`** mit `IsFoliage` (`1 << 26`), wodurch Baumstämme im Wind wackeln!
   - **Fix:** Explizit ausschließen: `const bool isBark{lowerName.find("bark") != std::string::npos || lowerName.find("trunk") != std::string::npos};` und nur `!isBark` als `IsFoliage` markieren.
3. **`engine/src/gpu/shaders/shadow.wgsl` (Zeile `49-51`):**
   - Nach `let modelMat = resolveWorldModel(in, drawUbo.model); var worldPos = modelMat * vec4<f32>(localPos, 1.0);` exakt die gleiche Wind-Verschiebung wie in `pbr.wgsl` anwenden:
     - Wenn `(matUbo.materialFlags & 67108864u) != 0u && localPos.y > 0.18`: nutze `drawUbo.drawParams.w` (`windTime`) und `drawUbo.drawParams.z` (`windStrength`) identisch zur 3-Stufen-Wind-Funktion (in `V4-05` als identische Inline-Funktion in `pbr.wgsl` & `shadow.wgsl` halten!).
4. **`engine/src/gpu/shaders/terrain.wgsl` (Zeile `100-107`):**
   - Ersatz des einzelnen `textureSampleCompareLevel`-Taps durch einen **9-Tap Tent/Poisson PCF** (wie `pbr.wgsl` mit `texelSize = 1.0 / 2048.0`), slope-abhängigen Normal-Offset (`let slopeBias = 0.035 + 0.085 * (1.0 - ndotl);`, `in.worldPos + in.worldNormal * slopeBias`), UV-Rand-Fade (`smoothstep` an `sUv` innerhalb `0.02..0.0` statt hartem `step`) sowie Guard `abs(sClip.w) > 1e-6 && sNdc.z >= 0.0 && sNdc.z <= 1.0`.
5. **`engine/src/gpu/shaders/pbr.wgsl` (Zeile `197-244`):**
   - Sicherstellen, dass im Außenbereich des Shadow-Frustums (`sUv` nahe `0..1`) ein weicher `edgeFade` zu `1.0` überblendet, statt am Frustum-Rand abzuschneiden.
6. **Gelbe Debug-AABB um Bäckerei abschalten (`engine/src/engine/EngineCore.hpp/.cpp` + `MedievalApp.cpp`):**
   - **Hinweis:** `showBoundingBoxes_` ist bereits `false` — die gelbe AABB-Box um das ausgewählte Gebäude wird **unbedingt** in `EngineCore.cpp:287-292` gezeichnet (`if (selectedNode_ && ...)`).
   - **Fix:** Neues Flag `bool showSelectionBoundingBox_{true};` in `EngineCore.hpp` (`protected` + Setter `SetShowSelectionBoundingBox(bool)`). `EngineCore.cpp:287` mit `if (showSelectionBoundingBox_ && selectedNode_ && ...)` schützen (Default `true` lässt `asset_inspector` unverändert). In `MedievalApp::Initialize`: `showSelectionBoundingBox_ = false;` setzen → sichtbar bleibt nur der goldene Boden-Auswahlring (`Overlay3D::RenderSelectionRing`) + subtiler Outline wie in [`game/pics/image copy.png`](../game/pics/image%20copy.png).

**Verifikation Schritt 1:** `cmake --build build/Release -j$(nproc) && ctest --test-dir build/Release -R "Shader|Render|Pipeline"` + `--screenshot` prüfen (keine gelbe Box um Bäckerei, weiche Terrain-Schattenränder).

---

### Schritt 2 (`V4-02`) – Echter HDR-Blooming-Shader & `game/pics/`-Farbstimmung

1. **`engine/src/gpu/PostProcessPass.hpp`, `PostProcessPassRender.cpp`, `Pipeline.hpp`:**
   - Aktuell sind `softKnee` (`activeThresh * 0.5f`) und `filterRadius` (`1.0f`) in `PostProcessPassRender.cpp:200-222` fest einprogrammiert!
   - Ergänze in `PostProcessPass`:
     - Member `float bloomSoftKnee_{0.55f};`, `float bloomScatter_{1.25f};`
     - Setter/Getter `SetBloomSoftKnee(float)` (`[0.05f, 1.0f]`), `SetBloomScatter(float)` (`[0.4f, 2.5f]`).
     - In `PostProcessPassRender.cpp`: `params0.w = bloomSoftKnee_;`, `params1.y = bloomScatter_;` (Downsample Mip 0 und alle Upsample-Passes), und `TonemapUniforms::bloomParams.z = bloomScatter_;`.
2. **`engine/src/gpu/shaders/bloom.wgsl` & `tonemap.wgsl`:**
   - In `tonemap.wgsl` (`280-285`): sicherstellen, dass Bloom sauber per `(bloomColor * ubo.bloomParams.x)` mit sanftem warm-goldenem Glanz vor dem Filmic Tonemapper (`AgX` / `KhronosPbrNeutral`) addiert wird und nicht durch harte Clamps abgeschnitten wird.
3. **`game/src/MedievalApp.cpp` (`Initialize`):**
   - `pipelineManager_.SetToneMapOperator(bgl::gpu::ToneMapOperator::AgX);`
   - `pipelineManager_.GetPostProcessPass().SetColorGradingPreset(bgl::gpu::ColorGradingPreset::WarmCinema);` *(prüfen ob `ColorGradingPreset` existiert, ansonsten Warm-Exposition `SetExposure(1.06f)` nutzen!)*
   - `pipelineManager_.GetPostProcessPass().SetBloomEnabled(true);`
   - `pipelineManager_.GetPostProcessPass().SetBloomThreshold(0.68f);`
   - `pipelineManager_.GetPostProcessPass().SetBloomSoftKnee(0.55f);`
   - `pipelineManager_.GetPostProcessPass().SetBloomScatter(1.25f);`
   - `pipelineManager_.GetPostProcessPass().SetBloomIntensity(0.75f);`
   - `SetSunAzimuthElevation(glm::radians(44.0f), glm::radians(34.0f));` (tiefe, warme Spätnachmittagssonne wie in `pics/`).
   - **Achtung DoF-Falle (`EngineCoreScene.cpp:178-181`):** Falls `SetDoFEnabled(true)` genutzt wird, überschreibt `EngineCore::SelectNode` beim Anklicken eines Hauses `SetDoFFocusDistance(distToNode)`! Lösung falls DoF aktiv: In `MedievalApp::UpdateRtsCamera` nach Kamera-Update `SetDoFFocusDistance(smoothDistance_)` und `SetDoFFocusRange(std::max(14.0f, smoothDistance_ * 0.9f))` synchron halten (nur dezenter Hintergrund-Blur!).
4. **`game/tools/templates/medieval_kit.py` + `gen_buildings*.py` / `gen_props.py`:**
   - Kräftigere HDR-Emissive-Werte für sichtbaren Bloom:
     - `window_glow`: `emissive_strength = 3.0` (`#FFBE5C`)
     - `oven_embers`: `emissive_strength = 5.5` (`#FF6A1A`)
     - `lantern_post` Laternen-Glas: `emissive_strength = 4.5`
   - Anschließend `gen_buildings*.py` und `gen_props.py` mit Blender (`--python-exit-code 1`) neu exportieren und mit `validate_glb.mjs` prüfen.
5. **Dynamisches Abendlicht & „HDR-Bloom-Glühwürmchen“ (`pbr.wgsl`, `MedievalApp.cpp`, `FloraSystem.cpp`):**
   - **Abend-Emissive-Skalierung (Zero-UBO-Change):** `pbr.wgsl` liest bereits `let solarElev = sceneLighting.lightDir.w;` (`+1.0` mittags, `0.0` Dämmerung, `-0.38` um `19:30h`). In `pbr.wgsl:799`: `let eveningFactor = 1.0 - smoothstep(-0.10, 0.35, solarElev);` -> `emissive *= mix(0.40, 2.05, eveningFactor);` für automatisches warmes Einschalten bei Abenddämmerung.
   - **Punktlicht-Budget (strikt `<= 16u` in `pbr.wgsl`):** `activeScene_->lights[idx].intensity` & `.color` in `MedievalApp::SyncSceneVisuals` abhängig von `eveningFactor` live skalieren (kein Scene-Rebuild nötig). **Wichtig:** Wenn tagüber `intensity <= 0.01f`, ebenfalls **`light.range = 0.001f`** setzen, damit `BuildClusteredLightGrid` alle Cluster überspringt! Gesamtlichter strikt auf `<= 16` deckeln; en passant `GameHud.cpp:211` `lantern_post` als `DecoProp` (statt `BuildToolKind::Building`) verdrahten!
   - **Bloom-Glühwürmchen (`FloraSystem.cpp`):** `SpriteRenderer::Render3D` rendert in `RGBA16F` vor Bloom ohne Clamping (`sprite.wgsl`). Bei `eveningFactor > 0.35` emittiert `FloraSystem` abends weiche HDR-Glühwürmchen (`SpriteTexture::CreateRadialGlow`, `size ~0.20 m`, HDR-Tint `{3.2f, 2.8f, 0.75f}`, `alpha ~0.65f` -> Radiance `> 1.5 HDR` triggert weichen Karis-Bloom über Schilf und Eichen).
6. **Core Engine Extensions & Post-Process-Performance (`Uniforms.hpp`, `PipelineRender.cpp`, `PostProcessPassRender.cpp`, `gtao_blur.wgsl`):**
   - **Core-Upgrade `lights[32]` + Zero-Traversal-Licht-Sammlung:** `UpdateSceneLightingUniforms` (`PipelineRender.cpp:341`) scannt direkt `scene.allNodes` (ohne per-Frame `TraverseSceneTransforms` + `unordered_set`!) und sortiert frustum-sichtbare Punkt-/Spotlichter nach Kamera-Distanz (`32` Slots in `SceneLightingUniforms`, Cluster-Bitmasken sind bereits 32-Bit! **`test_rendering_features.cpp:782-787` Byte-Assert `5424 -> 6448` mitaktualisieren!**).
   - **Unnötige Post-Process-Arbeit sparen (`PostProcessPassRender.cpp`):**
     - `Pass_AutoExposure` (`241-273`, Compute Pass mit Sync-Break) läuft aktuell **jeden Frame trotz `enableAutoExposure_ == false`** -> strikt mit `if (enableAutoExposure_)` gaten!
     - `Pass_DepthLinearize` überspringen wenn `!enableSsao_ && !enableDof_ && (!enableSsr_ || suppressSsr_) && !enableGodRays_`.
     - `gtao_blur.wgsl:40-54` von 5×5 (25 bilateral Taps = 50 `textureLoad`s/px) auf **3×3 (9 Taps)** reduzieren (-60 % AO-Blur-Bandbreite).
     - Bloom-UI-Backdrop-Downsample (3 Mips) nur ausführen, wenn tatsächlich ein UI-Backdrop genutzt wird oder `enableBloom_` an ist.

**Verifikation Schritt 2:** `--screenshot` bei `13.5h` und `19.5h` (`world_.timeOfDay`) prüfen — Laternen, Bäckerei-Ofen, Schmiede-Esse und Fenster müssen weiche goldwarme Lichthöfe erzeugen.

---

### Schritt 3 (`V4-03`) – Realistisches Wasser (`WaterPass` + `water.wgsl`)

1. **`game/src/render/WaterPass.hpp/.cpp`:**
   - `WaterUniforms` auf **`112` Bytes** erweitern (`static_assert(sizeof(WaterUniforms) == 112)`):
     - `glm::mat4 viewProj;`
     - `glm::vec4 waterParams;` (`x = timeSec`, `y = waterLevel`, `z = rainIntensity`, `w = envLodMax`)
     - `glm::vec4 sunDir;` (`xyz = normalized sunDir`, `w = 0`)
     - `glm::vec4 cameraPos;` (`xyz = frameView.cameraPos`, `w = 1.0f`)
   - `@group(0)`-BindGroupLayout & BindGroup auf **3 Bindings** erweitern:
     - `@binding(0)`: UniformBuffer `sizeof(WaterUniforms)` (`VertexFragment`)
     - `@binding(1)`: Sampler `Filtering` (`Fragment`, `envSampler`)
     - `@binding(2)`: Texture `TextureSampleType::Float`, **`rhi::TextureViewDimension::Cube`** (`Fragment`, `envCubemapView`)
   - `WaterPass::Initialize(device, sampleCount, terrain, envCubemapView, envSampler)` und `WaterPass::SetEnvironmentCubemap(TextureViewHandle view)` (baut `bindGroup_` neu falls Environment gewechselt wird).
   - In `MedievalApp.cpp`: `pipelineManager_.GetEnvironmentCubemapView()` und `pipelineManager_.GetDefaultSampler()` übergeben (bereits vor `waterPass_.Initialize` erstellt!).
   - **Vertex-Daten (`WaterPass.cpp`):** In `vert.tangent` packen: `x = bedDepth`, `y = flowDirX`, `z = flowDirZ`, `w = cascadeFactor` (beim NW-Zufluss `cascadeFactor = clamp(slope, 0, 1)`, im Hauptbach `flowDir` entlang `(1, dRiverZ/dx)` normalisiert, im Teich `(0,0)`). Wellen-Vertex-Displace in `vs_water` mit `clamp(bedDepth * 2.5, 0.0, 1.0) * (1.0 - cascadeFactor * 0.6)` multiplizieren, damit flache Uferränder nicht ins Gelände sinken.
   - **Core-Engine-Upgrade `OpaqueSnapshot + DepthReadOnly` (`Context.cpp:341`, `Pipeline.hpp`, `EngineCore.cpp:264-270`):**
     - In `Context::OpenTransparentPass()` `depthReadOnly = true;` setzen (kein Transparent-/Water-/Sprite-Pass schreibt Tiefe → macht `gpuContext_.GetDepthReadView()` auf WebGPU & Vulkan legal samplebar!).
     - `PipelineManager::SetOpaqueSnapshotEnabled(bool)` / `GetOpaqueColorCopyView()` ergänzen (`MedievalApp` aktiviert es bei sichtbarem Wasser), und in `EngineCore::Render` den HDR-Pass **nur dann** splitten (`FinishHdrPass -> SnapshotOpaqueToCopy -> OpenTransparentPass`), wenn `HasTransparentItems() || pipelineManager_.IsOpaqueSnapshotEnabled()` aktiv ist (sonst bleibt alles im Single-Pass ohne MSAA Load/Store-Split). So kann `water.wgsl` optional echte Bildschirm-Refraktion & Szenentiefe lesen, ohne Dummy-glTF-Objekte!
     - Außerdem in `WaterPass::Render`: `Frustum` vom Caller übergeben statt jeden Frame neu zu berechnen.
2. **`engine/src/gpu/shaders/water.wgsl`:**
   - **Analytische Dual-Layer-Wellen-Normalen:** Aus `flowDir` abgeleitete gegenläufige Wellen-Ableitungen `(dWaveDx, dWaveDz)` -> `let N = normalize(vec3<f32>(-gradX, 1.0, -gradZ));`.
   - **Schlick-Fresnel + Skybox-Cubemap-Reflexion:** `let V = normalize(waterUbo.cameraPos.xyz - in.worldPos);`, `let R = reflect(-V, N);`, `let envRefl = textureSampleLevel(envCubemap, envSampler, R, 0.6).rgb;`, `let fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);`.
   - **GGX-Sonnenglanzlicht:** `let H = normalize(V + sunN); let spec = pow(max(dot(N, H), 0.0), 180.0) * 1.45 * vec3<f32>(1.0, 0.94, 0.80);`.
   - **Beer-Lambert-Tiefenabsorption & Ufer-/Kaskaden-Schaum:**
     - `let absorb = exp(-max(in.bedDepth, 0.0) * vec3<f32>(1.15, 0.45, 0.30));`
     - Unterwasser-Kiesel/Caustic-Farbe `* absorb` über `fresnel` mit `envRefl` mischen + `spec` + animierte Regen-Ringe + feiner Ufer-/Felsen-/Kaskaden-Schaum (`foamMask` stärker an flachen Ufern `bedDepth < 0.22` und auf Kaskaden `cascadeFactor > 0.25`).
     - Weicher Ufer-Alpha-Fade (`smoothstep(0.005, 0.06, in.bedDepth)`).

**Verifikation Schritt 3:** `cmake --build build/Release -j$(nproc)` (prüft WGSL-Compilation für WebGPU ohne Cube/2D-Mismatch!) + Close-Up-Screenshot am Mühlteich/Wassermühle (`v04_water.png`).

---

### Schritt 4 (`V4-04`) – Terrain-Höhenunterschiede, Triplanar-Fels, Hang-Rampen & Fundament-Sockel

1. **Test-sicheres 3-Zonen-Relief (`game/src/sim/TerrainWorld.cpp`):**
   - **Zwingende Guardrail:** Dorfmitte um `(0, 0)` und `(-10, -10)` (`r <= 14 m`) auf `y ~ 0.00 m ± 0.04 m` halten, damit `TerrainWorldTest.VillagePlazaIsFlatAndDry` bestehen bleibt! Auch Bauplatz `(28, 10)` für `test_sim.cpp` unter `normal.y >= 0.89f` halten!
   - Außerhalb des kleinen Plaza-Kerns markante Höhenunterschiede modellieren:
     - **Gewellte Dorf-Terrassen (`r in 15..36 m`):** Sanfte Hügelkuppen im Osten/Nordwesten (`Vogthaus`/`Windmühle` bei `(-12, -20)` auf **`+3.8 .. +4.8 m`**, westliche/östliche Wiesen zwischen `+1.2 m` und `+3.2 m` mit begehbarem Gefälle `normal.y >= 0.89f`).
     - **Eingeschnittene Bachschlucht (`RiverCenterZ`):** Flussbett **`-1.85 m`** mit steileren Uferböschungen (`+1.5 m -> -0.8 m` Uferkante), plus **NW-Bergbach-Kaskade (`x in [-64, -27]`)** in **2 klaren Geländestufen** ins Tal.
     - **Dreistufiges NW-Steinbruch-Amphitheater (`x in [-78, -32], z in [-68, -22]`):** Schärfere Terrassen-Stufen (`+5.8 m`, `+9.2 m`, `+12.5 m`) mit `HeightAt(-56, -46) > 5.0f` & `NormalAt(-56, -46).y > 0.5f` (Test erfüllt!).
     - **Hohe bewaldete Randberge (`r > 52 m`):** Steigen bis auf **`+18..+24 m`** mit sanften Rücken.
2. **`CarveRoadRamp` (`TerrainWorld.hpp/.cpp` + `SettlementWorld.cpp`):**
   - Beim Einlesen von `roads` aus `world_01.json` (und beim Ziehen neuer Straßen) glättet `CarveRoadRamp(from, to)` das Gelände schmal (`2.5 m` Breite) zwischen Start- und Endhöhe mit leichtem Böschungs-Blend -> Straßen bilden saubere begehbare **Hang-Rampen** statt Zickzack-Treppen!
3. **`NavGrid.cpp` (Zeile `24-28`):**
   - **Kritischer Bugfix aus Audit:** NW-Zufluss liegt über `kWaterLevel` (`-0.8 m`)! Daher in `NavGrid::InitFromTerrain` zusätzlich `if (wx >= -64.0f && wx <= -27.0f && std::abs(wz - TributaryCenterZ(wx)) < 1.8f)` als **`CellKind::Water`** blockieren, damit NPCs Brücken/Furten nutzen statt durch die Wasserstufen zu laufen!
4. **Triplanar Cliff Shading (`engine/src/gpu/shaders/terrain.wgsl`):**
   - Ohne jede UBO-/Binding-Änderung (`rockTex` liegt schon auf `@binding(5)`):
     - Gewicht `let cliffBlend = smoothstep(0.86, 0.64, in.worldNormal.y);`
     - Triplanar-Weights `let blendW = pow(abs(in.worldNormal), vec3<f32>(4.0));`
     - Sample `rockTex` über `worldPos.yz * 0.28` und `worldPos.xy * 0.28` + Schichten-Kontrast (`sin(worldPos.y * 4.5 + worldPos.x * 0.4) * 0.08`) -> steile Klippen sehen gestochen scharf geschichtet statt verzerrt aus!
5. **Gebäude-Fundament-Sockel (`game/tools/templates/medieval_kit.py`):**
   - Steinsockel-Helfer (`add_stone_plinth`) um `-0.45 m` nach unten verlängern (`z_min = -0.45` in Blender `+Z up`), bzw. in `SettlementWorld::PlaceBuilding` `FlattenFootprint` sanft mit `2 m` Übergangs-Böschung absetzen, damit Gebäude an leichten Hängen fest geerdet stehen (`validate_glb.mjs` prüfen; alternativ `FlattenFootprint` + separates `foundation_plinth.glb` unter Hanghäusern in `MedievalApp`).
6. **Organische Trampelpfade („Desire Paths“, `TerrainWorld`, `NavGrid`, `Logistics`):**
   - **Schutz-Invariante:** **`NavGrid` NIEMALS durch Trampelpfade auf `RoadDirt` mutieren**, da `NavGrid::CanPlaceFootprint` (`NavGrid.cpp:109`) `CellKind::Grass` voraussetzt! Ebenso `splatmapRgba_` (`256×256` für `test_terrain.cpp`) unverändert lassen!
   - Stattdessen in `TerrainWorld` (zurückgesetzt in `Initialize()` & `DeserializeLandscapeJson()`): `std::vector<uint8_t> desireHeat_` (`256×256`) + `float desireFlushTimer_{0.0f}`.
   - `Logistics::Step` erhält `TerrainWorld& terrain` (non-const) und zählt **nur bei bewegten Siedlern auf Zellenwechsel (`curGrid != v.lastWearGrid`)** auf `CellKind::Grass`.
   - Alle `4.0 s` einmalig auswerten: Zellen ab Schwellwert `>= 3` rufen `terrain.PaintDesireWear(wx, wz, 0.65f, 0.22f)` auf -> verändert ausschließlich `hiResSplatRgba_` (`512×512`), verschont Cobble/Rock (`> 64`), deckelt Dirt auf `<= 175` (optisch zarter als gebaute Feldwege `235`) und setzt `splatmapDirty_ = true` **nur wenn `anyWorn == true`** (vermeidet unnötige `1.25 MiB` GPU-Texture-Uploads in `TerrainPass`).

   - Alle `4.0 s` einmalig auswerten: Zellen ab Schwellwert `>= 3` rufen `terrain.PaintDesireWear(wx, wz, 0.65f, 0.22f)` auf -> verändert ausschließlich `hiResSplatRgba_` (`512×512`), verschont Cobble/Rock (`> 64`), deckelt Dirt auf `<= 175` (optisch zarter als gebaute Feldwege `235`) und setzt `splatmapDirty_ = true` **nur wenn `anyWorn == true`** (verhindert unnötige `1.25 MiB` GPU-Texture-Uploads in `TerrainPass`).
7. **Game-Layer Terrain & A\*-Performance (`NavGrid.cpp:178-281`, `TerrainPass.cpp:72-144, 343-364`, `MedievalApp.cpp:484`):**
   - **Kritischer `NavGrid`-Fix (`576 KiB/Call -> 0 B/Call`):** `NavGrid::FindPath` allokiert aktuell bei *jedem* Pfadaufruf drei `256×256` Vektoren (`gScore`, `cameFrom`, `closed`) + Priority Queue = `576 KiB` Heap & Memset! Klassen-eigenen `AStarScratch`-Buffer mit **`uint32_t searchGen_` + `stamp_`-Array** (`O(1)` Reset statt `memset`) + wiederverwendeten `openVec_` (`push_heap`/`pop_heap`) einführen. In `MedievalApp.cpp:540` `roadPreviewPath_` nur bei `hoverGrid_ != prevHoverGrid_` neu suchen; in `HandleToolInteraction` `ScreenPointToRay`/`IntersectRayTerrain` nur bei `lmbClicked` oder aktivem Bau-/Sculpt-Tool aufrufen (spart 168× `HeightAt`/Frame im Leerlauf!).
   - **`TerrainPass` Chunk-IB & Dirty-Splat-Split:** Statt 16 identischen GPU-Indexbuffern (je `96 KiB`) **1 gemeinsamen Indexbuffer** für alle 16 Chunks nutzen, beim Sculpten nur betroffene Chunks (`dirtyChunkMask_`) statt aller 16 neu laden und `splatDirty_`/`aoDirty_` trennen (`1.0 MiB` vs `256 KiB`).

**Verifikation Schritt 4:** `ctest --test-dir build/Release -R "TerrainWorldTest|NavGridTest|SettlementWorldTest"` (MUSS 100 % bestehen!).

---

### Schritt 5 (`V4-05` + `V4-Perf`) – Flüssige Animationen (Crossfade), Vegetation v2 & Performance

1. **Zero-Alloc Pose-Crossfade in `VillagerAnim` (`game/src/render/VillagerAnim.hpp/.cpp`):**
   - **Kritische Regel aus Audit:** Blender-Clips von `gen_villager.py` keyen oft nur *Teile* des Rigs (`Idle` nur `chest`+`head`, `Work` nur Arme+Spine)! Ohne Rest-Pose-Reset frieren Beine aus `Walk` beim Wechsel nach `Work` ein!
   - **Exakte Architektur:**
     - Beim `RegisterVillager` / `RegisterAnimal` für jeden im Clip/Rig gemappten Bone einen Eintrag `{SceneNode* node; glm::vec3 restT; glm::quat restR; glm::vec3 restS;}` in `AnimatedActorVisual::rigNodes` sichern.
     - State in `AnimatedActorVisual`: `std::string prevClipName{"Idle"}`, `std::string currClipName{"Idle"}`, `float prevAnimTime{0.0f}`, `float blendTimer{1.0f}`, `float blendDuration{0.18f}`, plus **2 klassenweite Scratch-Arrays** in `VillagerAnim` (`std::vector<JointTrs> poseA_, poseB_;`) -> null Heap-Allokationen pro Frame!
     - Wenn `desiredClip != actor.currClipName`: `prevClipName = currClipName`, `prevAnimTime = animTime`, `currClipName = desiredClip`, `animTime = 0.0f`, `blendTimer = 0.0f`.
     - Bei aktivem Blend (`blendTimer < blendDuration`): **Anim-LOD-Drosselung umgehen**, `poseA_` / `poseB_` erst mit `restT/R/S` initialisieren, dann jeweilige Channels überschreiben, mit `alpha = smoothstep(0, 1, blendTimer / blendDuration)` mischen (`mix` für T/S, **shortest-arc `slerp`** `glm::dot(a, b) < 0 ? -b : b` für R), auf `rigNodes` schreiben, danach LookAt/Wheelbarrow-Rad anwenden!
2. **Mehr NPC-Clips & LookAt (`game/tools/assets/gen_villager.py` & `gen_villager_roles.py`):**
   - Neue NLA-Clips zusätzlich zu `Idle`, `Walk`, `WalkCarry`, `WalkPush`, `Work`: **`Talk`** (plaudernde Armgesten + Kopfnicken), **`Sit`** (Sitzhaltung für Bänke am Abend), **`AxeChop`** (zweihändiger Axt-/Spitzhacken-Schwung) und **`SowHarvest`** (Feld-/Obstgarten-Ernte).
   - Alle 5 Rollen-GLBs neu exportieren (`--python-exit-code 1` auf `gen_villager.py` und `gen_villager_roles.py`).
   - Im `Logistics.cpp`: Idle-Bürger nahe `bench_wood` / `tavern` / `market_stall` nutzen `Talk` / abends `Sit`, Arbeiter an `woodcutter_shed` nutzen `AxeChop`, an `wheat_field`/`orchard`/`vegetable_patch` nutzen `SowHarvest`.
3. **3-Stufen-GPU-Wind & Vegetation v2 (`pbr.wgsl`, `shadow.wgsl`, `FloraSystem.cpp`, `gen_plants.py`):**
   - In `pbr.wgsl` (und synchron in `shadow.wgsl`!) für `(matFlags & 67108864u) != 0u`:
     - **Stufe 1 (Tal-Böe):** Langsame Schwingung ab `h > 0.25` proportional zu `h * 0.018` entlang Windrichtung.
     - **Stufe 2 (Ast-Welle):** Mittelfrequente Welle mit Phasenversatz über `worldPos.xz`.
     - **Stufe 3 (Blatt-Flattern):** Hochfrequentes Mikrowippen (`sin(t * 6.5 + dot(worldPos.xyz, vec3(7.1, 3.3, 5.7))) * 0.012`) an äußeren Vertices.
   - `FloraSystem.cpp`: Ausbau der Tal-Dichte auf **~380–440 Bäume + ~320 Sträucher/Farne/Schilf + ~750 Bodenflora-Cluster** in feinen `16×16 m`-Sektoren (Mikro-Kraut weiterhin `maxRenderDistance = 52–54 m` und `castsShadow = false`). Zusätzlich Schmetterlings-/Pollen-Partikel (`SpriteRenderer`) um Obstgarten, Blumenbeete und Wiesen.
4. **Core Engine Extensions & `E/G-Perf` Beschleunigung (`Scene`, `DrawHelpers`, `Quadtree`, `VillagerAnim`, `MedievalApp`):**
   - **Core-Upgrade Per-Instance Color Tint & Wind-Phase im bestehenden 64B Slot (`Scene.hpp`, `DrawHelpers.hpp`, `common/uniforms.wgsl`, `pbr.wgsl`):**
     - `@location(6..9)` (`instCol0..instCol3`) trägt die `glm::mat4` Instanz-Matrix (Row 3 ist sonst immer `(0,0,0,1)`!).
     - Optionales `std::vector<glm::vec4> instanceCustomData` (`rgb = tintDelta`, `a = windPhaseOffset`) auf `SceneNode` anlegen; in `CollectVisibleInstanceTransforms` in Row 3 der hochgeladenen `mat4` packen (`w = 1.0f + phase`); in `common/uniforms.wgsl:60` `resolveWorldModel` Row 3 auf `(0,0,0,1)` zurückmaskieren und per `extractInstanceTint(in)`/`extractInstancePhase(in)` in `pbr.wgsl` lesen -> **0 Byte Stride-Änderung, 0 extra BGL/Shader-Bruch**, aber hunderte Bäume/Blumen mit natürlicher Laub-/Blütenvariation & asynchronem Wind!
   - **Zero-Scale Early-Out (~150–300 tote Draws pro Frame sparen!):** Versteckte Socket-Props (`scale = {0.0f}`), leere `DoorwayStockpile`s und unsichtbarer `ghostNode_` lösen aktuell noch immer Quadtree-Tests, PerDraw-UBOs und DrawCalls aus! In `QuadtreeNode::QueryFrustum`, `PipelineRender::PrepareFrameScene`, `ShadowPass::Render` sowie `CollectVisibleInstanceTransforms`: `if (maxComponent(abs(node.scale)) <= 1e-4f) skip!`.
   - **Pre-Cached Flora-Instance-AABBs (`Scene.hpp` + `DrawHelpers.hpp`):** `std::vector<core::AABB> cachedWorldInstanceAABBs;` + `bool instanceBoundsDirty{true};` auf `SceneNode` -> verhindert doppeltes `primBox.Transformed(world * instMat)` in Haupt- & Schattenpass.
   - **Heap-`unordered_set`-Killer in `SceneNode::UpdateTransforms` + `VillagerAnim` beheben (`Scene.cpp:173`, `VillagerAnim.cpp:122-298`):**
     - `UpdateTransforms` darf keinen `std::unordered_set` am Heap pro Aufruf (~41+/Frame) anlegen (Depth-Guard bzw. `thread_local` Stack/Vector nutzen).
     - In `AnimatedActorVisual` `const PrefabEntry*` + vorgemappte Clip-Channel-Ptrs cachen (eliminiert ~2.000 Map/String-Lookups/Frame & `std::string`-Allocs); bei Anim-LOD-Skip nur Root-Transform setzen (`UpdateRootOnly`) statt 30 Bones zu traversieren; Prop/Tool/Umbrella-Sichtbarkeit nur bei Zustandsänderung setzen.
     - **`struct BuildingVisual` + Smoke-Budget (`MedievalApp.cpp:382-443`, `FloraSystem.cpp:416`):** Gecachte Pointer (`buildingMesh`, `constructionScaffold`, `rotatingPart`, `doorwayStockpile`, `smokeAnchorPositions`) statt rekursivem `FindNodeByName` je Gebäude pro Frame; `FloraSystem::smokeEmitAccum_` pro Gebäude/Phase entzerren (statt geteiltem Zähler, der `~9×` schneller triggert) + `particles_.reserve(384)`. Also `prefabs_` beim `F9`-Savegame-Laden behalten statt 48 GLBs neu zu parsen!
   - **Ungenutztes `GpuCuller::Dispatch` im Frame gaten (`EngineCore.cpp:226`):** Nur ausführen, wenn explizit ein Indirect-Consumer aktiv ist (spart Compute-Pass & Barrier; `test_shaders_pipeline_safety` bleibt voll aktiv).
5. **Wachsende Baustellen & wuselnde Zimmerleute (`MedievalApp.cpp`, `VillagerAnim.cpp`, `SettlementWorld`):**
   - **Struktur ohne Per-Frame `PrepareScene`:** `SpawnBuildingVisual` legt für `Constructing`-Gebäude einen `wrapperRoot` (`isDynamic = true`) an, der sowohl `"BuildingMesh"` (`b.typeId`, inkl. verstecktem `"DoorwayStockpile"` at scale `0`) als auch `"ConstructionScaffold"` (`construction_site`) als Kinder hält.
   - **5 Audit-Fixes dafür:**
     1. In `MedievalApp.cpp` alle Gebäude-Prefabs (`cottage_thatch`, `bakery`, `windmill`, `watermill`, `stonemason`, `woodcutter_shed`, `village_well`, `wooden_bridge`, `wheat_field`, `vegetable_patch`, `orchard`, `sheep_pasture`, `fishery`) vorregistrieren.
     2. In `MedievalApp.cpp:387`: `buildingAnimates` um `b.phase == sim::BuildingPhase::Constructing` erweitern!
     3. In `VillagerAnim::UpdateBuildingVisual`: statt `root` ausschließlich `FindNodeByName(root, "BuildingMesh")` skalieren (`0.001f` bis `20 %` Baufortschritt -> wächst von `0.25 -> 1.0` ab `20 %..100 %`, sodass `"ConstructionScaffold"` stehen bleibt!).
     4. `++activeScene_->transformVersion_;` inkrementieren solange `Constructing` wächst, damit `Quadtree::Refit(true)` die wachsende AABB aktuell hält (verhindert Point-AABB-Culling / LOD3-Freeze).
     5. **Wichtig (`UpgradeBuilding`-Falle!):** `SettlementWorld::UpgradeBuilding` pusht ebenfalls in `completedBuildingEvents_`! Daher in `ConsumeCompletedBuildings()` prüfen `buildingVisualModel_[b.id] == b.typeId`: falls gleich, `"ConstructionScaffold"` auf `scale = 0, castsShadow = false` setzen & aus `wrapperRoot->children` austragen (verhindert Outline-Ghosting, **ohne `PrepareScene`/`RebuildSpatialIndex`**!); falls unterschiedlich (Upgrade), Mesh ersetzen, Selection (`SelectNode`) neu binden & `sceneTopologyChanged = true`. Also `buildingVisualModel_.erase(id)` bei Abriss bereinigen!

**Verifikation Schritt 5:** `300`-Frame Steady-State Benchmark (`<= 12–14 ms/Frame` bei `1280×720`), Anim-Blend visuell & Crossfade-Unit-Test.

---

### Schritt 6 (`V4-06`) – `bgl::ui` Icon-Pipeline & Pergament-HUD (~85 % weniger Text)

1. **Kritische `bgl::ui` Engine-Fixes & Icon-Textur-Pipeline (`engine/src/ui/`):**
   - **Kritischer Stale-Text-Bug (`UiLayout.cpp:999-1039`):** `SetText` setzt aktuell `Text | Geometry` *ohne* `Layout`, aber `EnsureNodeTextCaches` aktualisiert nur 5 Widget-Typen (`Slider`, `Dropdown`, `Progress`, `Sparkline`, `LoadingBanner`) — `LabelData`, `ButtonData`, `CheckboxData`, `ToggleData`, `PanelData`, `WindowData`, `SectionData`, `GroupData`, `TextInputData` und `Vec3EditData` zeigen **veralteten Text** solange kein Layout-Pass läuft! `EnsureNodeTextCaches` zwingend für alle diese Typen ergänzen (HarfBuzz bleibt trotzdem rein per-dirty-Widget!).
   - **`engine/src/ui/shaders/ui.wgsl` + `ui.spv`:**
     - Ergänze `@group(0) @binding(5) var iconSampler : sampler;` und `@group(0) @binding(6) var iconTexture : texture_2d<f32>;`.
     - **WebGPU Uniform Control Flow:** `let iconSample = textureSampleLevel(iconTexture, iconSampler, in.uv, 0.0);` direkt am Anfang von `fs_main` (neben `backdropSample`!), dann `if (mode == 6) { return iconSample * in.color; }`.
     - **Sofort danach:** `node engine/scripts/compile_shaders_spirv.mjs` ausführen -> `ui.spv` aktualisieren!
   - **`engine/src/ui/UiGpu.cpp`:**
     - `bindGroupLayout_` von `5` auf **`7` Entries** erweitern (Binding 5: `Sampler`, Binding 6: `Texture2D`).
     - `1×1` Fallback-Textur RGBA8 (`255, 255, 255, 255`) anlegen; bei `SetIconAtlasPixels(std::span<const uint8_t> rgba8, uint32_t w, uint32_t h)` als **`rhi::Format::RGBA8Unorm`** (**NICHT** `RGBA8UnormSrgb`, da die WebGPU-Surface Linear/Unorm ohne hardware-sRGB nutzt — sonst werden Icons zu dunkel!) hochladen und `RebuildAllFontBindGroups()` aufrufen!
   - **`engine/src/ui/UiTypes.hpp`, `UiContext.hpp`, `UiBuilder*.cpp`:**
     - Layering beachten (`src/ui` inkludiert kein `scene/`!): `UiContext::SetIconAtlasPixels(std::span<const uint8_t> rgba8, uint32_t w, uint32_t h);`
     - Neue Widget-/Descriptor-Felder: `ImageDesc` (`uvMin`, `uvMax`, `size`, `tint`, `tooltip`) + `UiWidget::AddImage(const ImageDesc&)`, sowie optionale `glm::vec4 iconUvRect{0.0f}` (`u0, v0, u1, v1` wenn `w > u0`) auf `ButtonDesc` und `LabelDesc` (`EmitQuad(..., isSdf = 6.0f)`). (`sizeof(UiVertex)` bleibt unverändert!)
2. **Icon-Atlas Generator (`game/tools/assets/gen_ui_icons.py`):**
   - Erzeugt `game/assets/textures/ui_icons_atlas.png` (`1024×1024`, `8×8` Grid = `64` Zellen à `128×128 px`, sauber mit Pillow/Antialiased-Vektor-Formen):
     - Zellen `0..13`: alle 14 Güter (`Holz`, `Brett`, `Rohstein`, `Quader`, `Erz`, `Kohle`, `Werkzeug`, `Weizen`, `Mehl`, **`Brot`**, **`Äpfel`**, **`Gemüse`**, **`Käse`**, **`Fisch`**).
     - Zellen `16..39`: alle Gebäudetypen + Straßen/Brücken/Abriss.
     - Zellen `40..55`: System-Icons (`Pause`, `1x`, `2x`, `3x`, `Sonne`, `Regen`, `Uhr`, `Speichern`, `Laden`, `Siedler`, `Moral-Herz`, `Nahrungs-Korb`, `Meilenstein-Stern`, `Warnung`).
3. **HUD-Redesign (`game/src/render/GameHud.hpp/.cpp`):**
   - Warmes **„Pergament & Eiche“-Theme** via `ui_.SetStyle(...)` / Panel-Styles (`bg {0.14, 0.11, 0.08, 0.90}`, `border {0.72, 0.54, 0.24, 0.85}`).
   - **Oben links:** Schmale **Icon+Zahl-Pills** (nur Icon + kurze Zahl, z. B. `[Holz-Icon] 36`, `[Brett] 24`, `[Quader] 16`, `[Werkzeug] 4`, **`[Speisen-Korb] 5/5`** mit Hover-Tooltip auf alle 5 essbaren Ressourcen, `[Siedler] 10/34`, `[Herz] 92%`). **Keine Multi-Line-Textkästen mehr!**
   - **Oben rechts:** Kompakte Symbol-Buttons (`⏸`, `1×`, `2×`, `3×`, `☀/🌧`, kompaktes Uhr-Symbol + `13:30`, `💾`, `📂`) + kleines einklappbares Meilenstein-Banner (Standard eingeklappt!).
   - **Unten zentriert:** 4 Kategorie-Icon-Tabs → **quadratische Baukarten (`56×56 px`)** mit Gebäude-Icon + kleiner Kosten-Badges; vollständiger Name/Rezept nur im Hover-Tooltip!
   - **Inspektor (unten rechts, nur bei Auswahl):** Visuelle Rezept-Pfeile (`[Mehl-Icon] + [Holz-Icon] → [Brot-Icon]`) + Fortschritts-Leiste + `[-]` / `[Arbeiter]` / `[+]` + Icon-Buttons (Upgrade/Pause/Abriss).

   - **Inspektor (unten rechts, nur bei Auswahl):** Visuelle Rezept-Pfeile (`[Mehl-Icon] + [Holz-Icon] → [Brot-Icon]`) + Fortschritts-Leiste + `[-]` / `[Arbeiter]` / `[+]` + Icon-Buttons (Upgrade/Pause/Abriss).
4. **Immer sichtbarer Live-FPS-Zähler & UI-Performance-Hygiene (`GameHud.hpp/.cpp`, `SettlementWorld.cpp`):**
   - **Live-FPS-Zähler (`G-UI-FPS`):** Kompaktes `fpsPanel_` (**`118×26 px`**, `Anchor::Custom`, kollisionsfrei im 258-px-Freiraum links neben `ctrlPanel_` bei `x = width - ctrlW - 16 - 8 - 118, y = 16`, nur bei `[H]`-Fotomodus ausgeblendet). Zeigt **`60 FPS · 11 ms`** (farbcodiert: Salbeigrün `>= 55`, Warm-Amber `30..54`, Koralle `< 30`; Klick darauf schaltet `[F3]` um!).
   - **`[F3]`-Overlap-Bug fixen (`GameHud.cpp:110`):** `ComputeAnchorRect` ignoriert `p.y` auf `Anchor::TopRight` (`debugPanel_` überdeckt aktuell `ctrlPanel_`!) -> `debugPanel_` auf `Anchor::Custom` direkt unter `ctrlPanel_` positionieren.
   - **Kein 60-Hz-UI-Rebuild / HarfBuzz-Cache-Thrash (`GameHud.cpp:322-443`, `SettlementWorld.cpp:499`):**
     - FPS- und `[F3]`-Telemetrie-Labels mit **`4 Hz`-Takt (`0.25 s` Accum)** + Ganzzahl-Rundung + Stack-`std::snprintf` (0 Heap-Allocs) aktualisieren → `shaperCache_` bleibt unter `1024` (kein `O(1024)`-Scan!).
     - `SettlementWorld` bekommt `uint64_t uiStateVersion_` (wird nur bei echter Wirtschaft-/Gebäude-/Quest-Änderung erhöht); `GameHud::Sync` baut Resource-/Quest-Widgets **nur** bei Änderung, `inspProgress_` nur bei `>= 0.5 %` Delta, und Welt-Warnbadges nur bei `>= 0.5 px` Positionsänderung!

**Verifikation Schritt 6:** `node engine/scripts/compile_shaders_spirv.mjs --check && python3 engine/scripts/check_layering.py && ctest -R "Ui|EngineApi"` + `--screenshot` visuelle UI-Inspektion.

---

### Schritt 7 (`V4-07`) – 5 Essbare Ressourcen, Gameplay-Systeme & Handkomponiertes Diorama-Level

1. **Simulation & Save-Kompatibilität (`game/src/sim/`):**
   - **`GameTypes.hpp/.cpp`:** `enum class ItemKind` auf **`14` Einträge** erweitern: bestehende `11` behalten exakte Reihenfolge `0..10`, neu am Ende vor `Count`: **`Vegetables = 11`**, **`Cheese = 12`**, **`Fish = 13`** (`kItemCount = 14`).
   - `CarryPropForItem`: `Bread -> "bread_basket"`, `Apples -> "apple_basket"`, `Vegetables -> "pumpkin_crate"`, `Cheese -> "cheese_wheel_tray"`, `Fish -> "fish_crate"`.
   - **Savegame-Trap beheben (`SettlementWorld.cpp:702-706`):** Beim Laden von `inputs`/`outputs` in `DeserializeJson` auf `size() <= kItemCount` prüfen (nicht `== kItemCount`) und `std::min(arr.size(), kItemCount)` kopieren -> `0.2`/`0.3` Saves bleiben ladbar!
   - **Nahrungsvielfalt & Verbrauch (`Economy.cpp`, `SettlementWorld.cpp`):**
     - Helfer `CountAvailableFoodVarieties(const ResourceCounts&)`: zählt wie viele der 5 Speisen (`Bread`, `Apples`, `Vegetables`, `Cheese`, `Fish`) `> 0` sind (`0..5`).
     - **Sim-Skalierungs-Performance (`Logistics.cpp`, `Economy.cpp`):** `const BuildingDef* def` direkt auf `BuildingEntity` cachen (`defs.find(typeId)`-Scans entfernen); in `Logistics::Step` 1× je Tick `availableSendersByItem` sammeln (statt `O(V·B²·I)`), fehlgeschlagene A\*-Paare `2.5 s` abkühlen (`cooldown`/Pair-Cache), und `UpdateQuests()`/`ComputeHappiness()` auf `dirty`/Zustandsänderung drosseln.
     - Jede verfügbare Speisesorte erhöht die Basis-Zufriedenheit um `+0.04f` (bis `+0.20f` zusätzlich bei 5/5!).
     - `UpdatePopulationAndConsumption` verbraucht reihum verfügbare Speisen (`consumptionTimer_ >= 25.0f`; `Bread` zuerst oder im Wechsel so verteilt, dass `test_sim.cpp` `Bread >= initialBread` nach 20 s weiterhin erfüllt!).
     - Neues `ProductionPopupEvent` (`pos`, `ItemKind`, `amount`) im `SettlementWorld` -> `MedievalApp` zeigt sanft aufsteigende `+1`/`+2`-Welt-Feedback-Icons über produzierenden Betrieben!
   - **Dorf-Festmahl (`5 / 5 Speisen`, `SettlementWorld`, `AudioAdapter`, `gen_audio.py`, `GameHud`, `Logistics`):**
     - **Audio-Realität:** `AudioAdapter` spielt nur existierende `.wav` aus `game/assets/audio/`! Daher in `game/tools/assets/gen_audio.py` einen prozeduralen **Bronze-Glockenklang (`feast_bell.wav`)** hinzufügen + generieren (`AudioAdapter` fällt defensiv auf `build_complete.wav` zurück, falls Datei fehlt).
     - Player-getriggertes `SettlementWorld::TriggerFeast()` (verlangt `foodVarieties >= 5 && feastTimerSec_ <= 0.0f` -> **`test_sim.cpp` bleibt 100 % unberührt!**): zieht je `1` der 5 Speisen ab, setzt `feastTimerSec_ = 20.0f`, sendet `"feast_bell"` + DualSense-Doppel-Rumble.
     - Während `feastTimerSec_ > 0`: `+0.15f` Moral-Boost, `+15 %` Tempo; idle Siedler (`v.celebrating = true`) sammeln sich am Markt/Taverne (`Talk`-Clip + leichter vertikal-fröhlicher Hüpfer in `VillagerAnim` + goldene HDR-Funken aus `game/assets/textures/particle_spark.png` in `FloraSystem`).
     - In `GameHud`: kompakter Glocke-/Festmahl-Icon-Button (`UiSnapshot::foodVarieties`, `feastTimerSec`, `HudCallbacks::onTriggerFeast`), aktivierbar ab `5 / 5`. (Serialize/Deserialize nutzt `root.value("feast_timer", 0.0f)`).
2. **Neue Assets (`gen_buildings_food_craft.py` + `gen_props.py`):**
   - `orchard.glb` (4 fruchtbeladene Apfelbäume + Zaun + Apfelkörbe, `footprint [5,5]`)
   - `sheep_pasture.glb` (Unterstand + Koppel + Melkeimer + Käselaib-Regal, `footprint [5,5]`)
   - `fishery.glb` (Fischerhütte auf Holzpfählen am Flusssteg + Ruderboot + Fischnetz, `footprint [5,4]`, `water_adjacent: true`)
   - 4 neue Props in `gen_props.py`: `apple_basket.glb`, `pumpkin_crate.glb`, `cheese_wheel_tray.glb`, `fish_crate.glb` (plus `PreloadAllPrefabs()` & Pre-Register in `MedievalApp.cpp`).
3. **JSON-Daten (`buildings.json`, `world_01.json`):**
   - `buildings.json`: neue Einträge `orchard` (`-> apples`), `sheep_pasture` (`-> cheese`), `fishery` (`-> fish`); `vegetable_patch` auf `outputs: { "vegetables": 2 }` umstellen; `tavern` nutzt gemischte Nahrung (`bread` + `cheese`/`fish`/`apples`).
   - `world_01.json`: Handkomponierte Diorama-Anordnung über das **neue 3-Zonen-Höhenrelief**:
     - Startkamera schaut genau auf den gepflasterten Dorfplatz (`bakery`, `market_stall`, `village_well`, `manor_house`, `laundry_line`, `flower_bed_box`),
     - Südlicher Mühlteich mit **`fishery`** auf Steg + `watermill` + Brücken,
     - Sanfte Hügel im Westen/Osten mit **`windmill` (+4.8 m)**, **`orchard`**, `vegetable_patch` (`Kürbisse`), **`sheep_pasture`** + Tieren (`sheep`, `pig`, `chicken`),
     - Serpentinen-Bergpfad in den dreistufigen NW-Steinbruch (`quarry`, `stonemason`).

**Verifikation Schritt 7:** `blender -b --python-exit-code 1 ...` + `validate_glb.mjs` + `test_sim` (`FoodVariety` & `5 Foods` Unit Tests ergänzen!).

---

### Schritt 8 (`V4-08`) – PS5 DualSense Controller & tiefer Nahzoom (`4.2 m`)

1. **`engine/src/core/Gamepad.hpp/.cpp`:**
   - `GamepadState` erweitern (mit Default `false` für Abwärtskompatibilität): `buttonL1`, `buttonR1`, `buttonStart`, `dpadUp`, `dpadDown`, `dpadLeft`, `dpadRight`, `leftStickPress`, `rightStickPress`.
   - In `Gamepad::Update`: diese SDL2 `SDL_CONTROLLER_BUTTON_LEFTSHOULDER`, `RIGHTSHOULDER`, `START`, `DPAD_*`, `LEFTSTICK`, `RIGHTSTICK` auslesen.
2. **`engine/src/engine/EngineCore.cpp` (`Initialize`):**
   - **Vor** `SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)` zwingend setzen:
     ```cpp
     SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
     SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
     ```
   - **Wichtige Audit-Regel (kein Double-Polling):** `asset_inspector/Application.cpp` ruft bereits selbst `gamepad_.Update()` auf! Daher **`gamepad_.Update(dt)` in `MedievalApp::PollInput(sim::RtsInputState&)` aufrufen** (NICHT doppelt in `EngineCore::UpdateSimulation`).
3. **`game/src/MedievalApp.cpp` (`PollInput` + `UpdateRtsCamera`):**
   - DualSense-Mapping mit Edge-Detection (`prevPadState_` für Klicks statt Dauerfeuer):
     - `leftStick` / `smoothedMove` -> `outInput.moveAxes` (`x`, `-y`) zum sanften Kamera-Pan.
     - `rightStick` (`curvedLook`) -> Orbit `targetYaw_` & `pitchOffsetDeg_`.
     - `rightTrigger` / `leftTrigger` (`R2` / `L2`) -> stufenlos rein-/rauszoomen (`wheelDelta += (rt - lt) * dt * 12.0f`).
     - **`×` (`buttonA`)**: Klick/Select/Place an Bildschirmmitte (`width * 0.5f, height * 0.5f`) + kurzes Haptic Feedback `gamepad_.Rumble(0.25f, 0.45f, 65)`.
     - **`○` (`buttonB`)**: Abbruch (`rmbClicked = true`).
     - **`□` (`buttonX`)**: Gebäude drehen (`rotateBuildingPressed = true`).
     - **`△` (`buttonY`)**: Bau-Dock öffnen/schließen (`buildMenuPressed = true`).
     - **`L1`/`R1` + `D-Pad`**: Tabs/Gebäudetyp wechseln; **`Options` (`buttonStart`)**: Spieltempo/Pause umschalten.
   - **Tiefer Nahzoom (`4.2 m` .. `56.0 m`) + sichere Terrain-Kollision:**
     - Logarithmischer Zoom-Schritt: `targetDistance_ = std::clamp(targetDistance_ * std::pow(0.88f, in.wheelDelta), 4.2f, 56.0f);`
     - Weicher Winkel von **`16°` (`4.2 m` Nahblick)** bis **`56°` (`56 m` Übersicht)**.
     - **Camera::Update Überschreibungs-Schutz:** Da `EngineCore::SyncCameraAndListener()` `camera_.position_` anhand von `(target_, distance_, yaw_, pitch_)` neu berechnet, **vor** `camera_.SetYawPitch` prüfen:
       ```cpp
       const float camX{target3D.x + std::sin(smoothYaw_) * std::cos(pitchRad) * smoothDistance_};
       const float camZ{target3D.z + std::cos(smoothYaw_) * std::cos(pitchRad) * smoothDistance_};
       const float minCamY{world_.GetTerrain().HeightAt(camX, camZ) + 1.15f};
       const float curCamY{target3D.y + std::sin(pitchRad) * smoothDistance_};
       if (curCamY < minCamY) {
           const float minSin{std::clamp((minCamY - target3D.y) / std::max(smoothDistance_, 0.5f), -0.94f, 0.94f)};
           pitchRad = std::max(pitchRad, std::asin(minSin));
       }
       ```
4. **„Spaziergang-Kamera“ (Schulter-Verfolgerkamera auf Bewohnern, `MedievalApp.cpp`, `GameTypes.hpp`, `GameHud.cpp`):**
   - **Aktivierung:** `bool followTogglePressed{false};` in `RtsInputState` (auf `[F]` bei `!hud_.WantsKeyboard()` sowie Rising-Edge `L3` = `pad.leftStickPress && !prevPadState_.leftStickPress`) + Button im Siedler-Inspektor. Falls beim Aktivieren kein Siedler gewählt ist, automatisch den nächsten zu `targetXZ_` wählen!
   - **180°-Yaw-Regel (gegen Blickrichtung-Verwechslung!):** `Logistics.cpp` berechnet `v.yawRad = atan2(dir.x, dir.y)` (+Z Blickrichtung bei `0`). `Camera::Update` setzt die Kamera hinter `+vec3(sin(yaw), ..., cos(yaw))` mit Blick auf `-vec3(sin, ..., cos)`! Für den Schulterblick **hinter** dem Bewohner gilt also **`desiredYaw = v.yawRad + glm::pi<float>()`**, geglättet per Shortest-Angle `std::remainder(desiredYaw - targetYaw_, glm::two_pi<float>())` (ohne 360°-Sprung über `±pi`).
   - **Komposition & Beenden:** `followYOffset` sanft auf `+1.35 m` (Schulter-/Kopfhöhe) + `cameraRight * 0.42f` Versatz, `targetDistance_ = 4.6f` (vorherigen RTS-Abstand in `savedRtsDistance_` merken!), flacher Winkel `12–16°` mit Terrain-Kollisions-Clamp. Bei manuellem Pan (`length(moveAxes) > 0.25f`) oder Deselektieren sauber `world_.followVillager = false` setzen und `savedRtsDistance_` wiederherstellen.

**Verifikation Schritt 8:** `cmake --build build/Release -j$(nproc)` + Unit-Test/Mock auf `Gamepad::SetRawState` & DualSense-Kamera-Bewegung + Screenshot bei `distance = 4.5f` (prüfen, dass Kamera sauber auf Augenhöhe im Dorfplatz steht!).

---

### Schritt 9 (`V4-09`) – Finale Verifikation, Multi-Angle `--screenshot` Audit & Performance-Check

1. **Pflicht-Checks (nach dem letzten Edit!):**
   - `clang-format --dry-run -Werror` auf alle modifizierten Engine-/Game-C++-Dateien.
   - `node engine/scripts/compile_shaders_spirv.mjs --check`
   - `python3 engine/scripts/check_shader_sync.py`
   - `python3 engine/scripts/check_layering.py`
   - `node game/tools/validate_glb.mjs game/assets/models/*/*.glb`
   - `ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest` (inkl. neuer Terrain-/Sim-Tests).
2. **Performance-Messung:**
   - Headless `60` vs `300` Frames (`1280×720`) messen -> Delta `240 Frames` sollte stabil bei **`<= 12–14 ms/Frame`** (`70–80 FPS`) bleiben.
3. **Visueller Screenshot-Vergleich gegen [`game/pics/`](../game/pics/):**
   - `--screenshot` Übersicht (neues Icon-UI + 5 Speisen + Diorama-Höhen), Nahzoom (`4.5 m`) auf Bäcker/Markt + Bewohner, Wasser-Nahaufnahme an Fischerhütte & Kaskade sowie Abend-Bloom (`19.5h`).

---

## 3. Moderne Rendering-, Core-Engine- & Performance-Checkliste (Zusammenfassung)

| Hebel | Wirkung | Wo implementiert |
|---|---|---|
| **Core Engine: `OpaqueSnapshot + DepthReadOnly`** | Ermöglicht reale Wasser-Refraktion & Tiefeneffekte ohne Pass-Split bei reiner Opaque-Szene | `Context.cpp`, `Pipeline.hpp`, `EngineCore.cpp`, `WaterPass` |
| **Core Engine: `lights[32]` + Direct `allNodes`-Scan** | Verdoppelt Punktlicht-Limit auf 32 (frustum-gecullt & distanzsortiert), spart `TraverseSceneTransforms` | `Uniforms.hpp`, `PipelineRender.cpp`, `pbr.wgsl`, `test_rendering_features.cpp` |
| **Core Engine: Per-Instance Tint & Phase (`64B` Slot)** | Laub-/Blüten-Varianz & asynchroner Wind in 1 DrawCall ohne Extra-Buffer | `Scene.hpp`, `DrawHelpers.hpp`, `uniforms.wgsl`, `pbr.wgsl` |
| **Engine Perf: `EnsureNodeTextCaches` & UI `4 Hz` + FPS-Pill** | Behebt Stale-Text-Bug, stoppt 60-Hz-UI-Full-Rebuilds & zeigt ruhiges **`60 FPS · 11 ms`**-Pill + fixes `[F3]` | `UiLayout.cpp`, `GameHud.cpp`, `SettlementWorld.cpp` |
| **Engine Perf: Shadow-Depth-Only, `AutoExposure`-Gate & 3×3 GTAO** | Spart ~90 % Shadow-Texturzugriffe, vermeidet Sync-Compute-Stall & halbiert AO-Blur-Bandbreite | `shadow.wgsl`, `ShadowPass.cpp`, `PostProcessPassRender.cpp`, `gtao_blur.wgsl` |
| **Engine/Game Perf: `NavGrid` `0 B` A\* + No-Heap `UpdateTransforms` + Zero-Scale** | Eliminiert 576 KiB/Call A\*, 41 Heap-`unordered_set`s/Frame, 150+ versteckte Prop-Draws & 168 Idle-Raymarches | `NavGrid.cpp`, `Scene.cpp`, `VillagerAnim.cpp`, `Quadtree.cpp`, `MedievalApp.cpp` |
| **Zukünftige RHI-Skalierung (Vulkan Native Frame Overlap)** | Hinweis aus Audit: `VulkanBackend::EndAndSubmitOneTimeCommands` & `PresentSurface` warten aktuell je 2× synchron per `waitForFences` und nutzen `eAllCommands`-Barrieren → nach v0.4 über Per-Frame Command Pools entkoppelbar | `VulkanCommand.cpp`, `VulkanSwapchain.cpp` (Post-v0.4 Roadmap) |
