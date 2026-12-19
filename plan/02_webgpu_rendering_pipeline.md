# 02 – Rendering-Pipeline (`bgl::gpu` + Terrain/Wasser/Auswahl-Erweiterungen)

> **Navigation:** [← 01 – Architektur](./01_architektur_wasm_host.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [03 – Welt & Terrain](./03_welt_terrain_und_physik.md) · [WGSL Contracts](../engine/docs/WGSL_SHADER_CONTRACTS.md)

Dieses Dokument beschreibt, wie die vorhandene **`bgl::gpu`-Rendering-Pipeline** (RHI für Vulkan 1.3, `wgpu-native` und `emdawnwebgpu`) für das Mittelalter-Aufbauspiel genutzt wird und welche **3 spielspezifischen Render-Erweiterungen** ergänzt werden.

---

## 1. Was `bgl::gpu` bereits fertig mitbringt

Die Engine stellt in `engine/src/gpu/` bereits eine vollständige HDR-PBR-Pipeline bereit:
1. **Pass 1 – Directional Shadow Pass (`ShadowPass`, `shadow.wgsl`):**
   - `2048×2048` `Depth32Float`, 12-Tap rotated Poisson PCF, unterstützt statische Meshes, Instancing und Skeletal Skinning.
2. **Pass 2 – Main HDR Scene (`PipelineManager`, `pbr.wgsl`, `skybox.wgsl`):**
   - `RGBA16Float` HDR-Target + `4× MSAA` + **`Depth24Plus`** (`ShadowPass` nutzt `Depth32Float`).
   - 4-Group RHI-Layout: `@group(0)` (`SceneLightingUniforms` mit SH-Irradiance, Forward+ Cluster, IBL-Cubemap, ShadowMap, BRDF-LUT, `weatherParams`), `@group(1)` (`PerDrawUniforms` via 256-Byte `DynamicUniformRing`), `@group(2)` (`MaterialUniforms` + 8 PBR-Texturen + `MorphDeltas`), `@group(3)` (`jointMatrices` SSBO für Skinning).
   - Unterstützt **Emissive** (Ofenglut & Fenster), **Normal/Bump Mapping**, **4-Tier LOD**, **`EXT_mesh_gpu_instancing`** (`SceneNode::instanceTransforms`), **Selection Outlines** (`outline.wgsl` / `outline_comp.wgsl`) und **Atmospheric Skybox** (`Skybox` mit Tageszeit `timeOfDay_`).
3. **Pass 3 – Transparent & Billboards (`RenderTransparentScene`, `SpriteRenderer`):**
   - Back-to-Front-Sortierung, **3D camera-facing HDR Billboards** (`SpriteRenderer::SubmitBillboard`, z. B. Kaminrauch, Staub, Warn-Icons) sowie `AabbRenderer` für Debug-Wireframes.
4. **Pass 4 – Post-Processing & UI (`PostProcessPass`, `tonemap.wgsl`, `UiGpu`):**
   - Half-Res GTAO, 5-Mip HDR Bloom, GPU Auto-Exposure, SSR, God Rays, Tonemapping (`KhronosPbrNeutral` / `AgX` / `ACES`), FXAA, integrierte Wetter-Modi (`Weather::None`, `Rain`, `Snow`, `Fog`, `Smoke`) und abschließendes `OnRenderOverlay()` für `bgl::ui::UiContext`.

> **Wichtige Shader-, CWD- & SPIR-V-Regeln (`Vulkan` vs. `WebGPU`):**
> - **WebGPU vs. Vulkan:** `WebGpuBackend::CreateShader` (`--backend webgpu` via `wgpu-native`) kompiliert WGSL (`desc.wgsl`) direkt zur Laufzeit. **`VulkanBackend::CreateShader` (`--backend vulkan`) verlangt hingegen zwingend vorkompiliertes SPIR-V (`desc.spirv`)!**
> - **Dev-Workflow mit `naga-wasm`:** Da `naga-wasm` offline oft nicht vorinstalliert ist, neue Shader (`terrain.wgsl`, `water.wgsl`, `selection_ring.wgsl`) zuerst mit `--backend webgpu` entwickeln & testen; sobald `naga-wasm` (`npm install --prefix engine -D naga-wasm`) verfügbar ist, per `node engine/scripts/compile_shaders_spirv.mjs` `.spv`-Dateien erzeugen **und** beide (`kEmbeddedShaders` + `kEmbeddedSpirvShaders`) in [`ShaderManager.cpp`](../engine/src/gpu/ShaderManager.cpp) per `#embed` registrieren!
> - **CWD für `ShaderManager`:** Da `ShaderManager::DetectDefaultShaderDirectory()` nur `"src/gpu/shaders"` relativ zur Engine sucht (nicht `"engine/src/gpu/shaders"` vom Repo-Root), in `MedievalApp::Initialize()` einmalig `gpu::ShaderManager::Instance().SetShaderDirectory(...)` auf `engine/src/gpu/shaders` setzen, damit `LoadShader()`/`PollModifiedShaders()` auch vom Repo-Root greifen!
> - **Shader-Sync-Vertrag:** Falls `engine/src/gpu/shaders/pbr.wgsl` oder `common/uniforms.wgsl` angepasst werden, müssen `engine/web/shaders/pbr.wgsl` und `engine/web/js/ubo_layout.js` synchron gehalten werden (`python3 engine/scripts/check_shader_sync.py`). Siehe [WGSL Shader Contracts](../engine/docs/WGSL_SHADER_CONTRACTS.md).

---

## 2. Standard-Vertex- & Uniform-Verträge der `bgl`-Engine

- **`bgl::core::Vertex` (`engine/src/core/Types.hpp`, 96 Bytes, 16-Byte-aligned):**
  `position` (`vec3`), `normal` (`vec3`), `tangent` (`vec4`), `uv` (`vec2`), `joints` (`uvec4`), `weights` (`vec4`).
- **`bgl::gpu::PerDrawUniforms` (`engine/src/gpu/Uniforms.hpp`, 256 Bytes):**
  `viewProj`, `model`, `lightViewProj`, `morphWeights0/1`, `jointCount`, `morphTargetCount`, `vertexCount`, `drawFlags`, `drawParams`.
- **`bgl::gpu::MaterialUniforms` (`engine/src/gpu/Uniforms.hpp`, 256 Bytes):**
  `baseColorFactor`, `emissiveFactor` (`.w = emissiveStrength`), `metallicFactor`, `roughnessFactor`, `normalScale`, `occlusionStrength`, `alphaCutoff`, `materialFlags`, UV-Transforms.

---

## 3. Die 3 spielspezifischen Render-Erweiterungen

Für das Siedlungsbau-Konzept (`pics/`) werden genau diese 3 Erweiterungen modular ergänzt (ohne bestehende `pbr.wgsl`-Verträge zu brechen):

### 3.1 Terrain-Splatmap-Pass (`terrain.wgsl` + `TerrainPass`)
- **Pipeline-Target- & Enum-Vertrag (PFLICHT für Kompilierbarkeit & `0` Validation-Errors):**
  - `ColorTargetState`: `.format = gpu::Context::GetHdrFormat()` (`RGBA16Float`), `.blend = std::nullopt`, `.writeMask = rhi::ColorWriteMask::All`
  - `DepthStencilState`: `.format = rhi::Format::Depth24Plus`, `.depthWriteEnabled = true`, `.depthCompare = rhi::CompareOp::Less` *(Achtung: Enum heißt `CompareOp`, nicht `CompareFunction`!)*
  - `sampleCount = gpuContext_.GetSampleCount()` (`4`, 4× MSAA!), `cullMode = rhi::CullMode::Back`
  - **Vertex-Layout (KRITISCH):** `bgl::core::Vertex` (`sizeof == 96`, `offsetof`: `position = 0`, `normal = 16`, `tangent = 32`, `uv = 48`). **WICHTIG:** In `terrain.wgsl` **NICHT** `VertexInput` aus `common/uniforms.wgsl` verwenden (dieses erwartet GPU-Instancing-Attribute `@location(6..9)`, was ohne Instancing-Buffer fehlschlägt!), sondern das eigene `TerrainVertexInput` (`@location(0..3)`) unten deklarieren!
- **Geometrie:** `4×4` Chunks à `64×64 m` (`65×65` Vertices je Chunk), erzeugt aus der `257×257` Heightmap (`bgl::core::Vertex`, 96 Bytes).
- **Bindungen:**
  - `@group(0)`: `pipelineManager_.GetSceneGlobalsBindGroupLayout()` (BindGroup per `GetSceneGlobalsBindGroup()`). Alle 7 Einträge liegen auf `rhi::ShaderStage::Fragment`; `terrain.wgsl` nutzt daraus `@binding(2) shadowMap` + `@binding(3) shadowSampler`.
  - `@group(1)`:
    - `@binding(0)` `UniformBuffer` (`ShaderStage::VertexFragment`, `TerrainUniforms` = `160` Bytes, `alignas(16)`, `lightViewProj` kommt direkt aus `pipelineManager_.GetShadowPass().GetLightViewProjMatrix()`)
    - `@binding(1..5)` `Texture` (`ShaderStage::Fragment`, `splatmapTex` `RGBA8Unorm`, `grass/dirt/cobble/rock` `RGBA8UnormSrgb`)
    - `@binding(6)` `Sampler` (`ShaderStage::Fragment`, `AddressMode::Repeat`, `FilterMode::Linear`)
- **WGSL-Referenz (`engine/src/gpu/shaders/terrain.wgsl`, eigenständig ohne fragilen `@group(0)`-UBO-Import):**
```wgsl
struct TerrainVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) tangent : vec4<f32>,
    @location(3) uv : vec2<f32>,
};

struct TerrainUniforms {
    viewProj : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    sunDirRain : vec4<f32>, // xyz = normalized sunDir, w = rainWetness [0..1]
    params : vec4<f32>,     // x = worldSize(256), y = uvTile(0.25), z = timeSec, w = 0
};

@group(0) @binding(2) var shadowMap : texture_depth_2d;
@group(0) @binding(3) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> terrainUbo : TerrainUniforms;
@group(1) @binding(1) var splatmapTex : texture_2d<f32>;
@group(1) @binding(2) var grassTex : texture_2d<f32>;
@group(1) @binding(3) var dirtTex : texture_2d<f32>;
@group(1) @binding(4) var cobbleTex : texture_2d<f32>;
@group(1) @binding(5) var rockTex : texture_2d<f32>;
@group(1) @binding(6) var terrainSampler : sampler;

struct TerrainVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) worldNormal : vec3<f32>,
    @location(2) splatUv : vec2<f32>,
};

@vertex
fn vs_terrain(in : TerrainVertexInput) -> TerrainVsOut {
    var out : TerrainVsOut;
    out.clipPos = terrainUbo.viewProj * vec4<f32>(in.position, 1.0);
    out.worldPos = in.position;
    out.worldNormal = normalize(in.normal);
    out.splatUv = in.uv;
    return out;
}

@fragment
fn fs_terrain(in : TerrainVsOut) -> @location(0) vec4<f32> {
    let tileUv = in.worldPos.xz * terrainUbo.params.y;
    let splat = textureSample(splatmapTex, terrainSampler, in.splatUv);
    let wSum = max(splat.r + splat.g + splat.b + splat.a, 1e-4);
    let w = splat / wSum;

    let cGrass  = textureSample(grassTex,  terrainSampler, tileUv).rgb;
    let cDirt   = textureSample(dirtTex,   terrainSampler, tileUv).rgb;
    let cCobble = textureSample(cobbleTex, terrainSampler, tileUv).rgb;
    let cRock   = textureSample(rockTex,   terrainSampler, tileUv).rgb;
    var albedo = cGrass * w.r + cDirt * w.g + cCobble * w.b + cRock * w.a;

    // Pfützen-Glanz auf Erdwegen (G-Kanal) bei Regen
    let puddleHash = fract(sin(dot(floor(in.worldPos.xz * 2.0), vec2<f32>(12.9898, 78.233))) * 43758.5453);
    let puddleMask = smoothstep(0.35, 0.75, puddleHash) * w.g * terrainUbo.sunDirRain.w;
    albedo = mix(albedo, albedo * 0.58, puddleMask);

    // Schatten + Sonnen-Beleuchtung aus sunDirRain.xyz
    let sunDir = normalize(terrainUbo.sunDirRain.xyz);
    let ndotl = max(dot(in.worldNormal, sunDir), 0.0);
    let sClip = terrainUbo.lightViewProj * vec4<f32>(in.worldPos + in.worldNormal * 0.05, 1.0);
    let sNdc = sClip.xyz / sClip.w;
    let sUv = vec2<f32>(sNdc.x * 0.5 + 0.5, 0.5 - sNdc.y * 0.5);
    let shadow = textureSampleCompareLevel(shadowMap, shadowSampler, sUv, sNdc.z - 0.001);
    let inShadowBounds = step(0.0, sUv.x) * step(sUv.x, 1.0) * step(0.0, sUv.y) * step(sUv.y, 1.0) * step(sNdc.z, 1.0);
    let litShadow = mix(1.0, shadow, inShadowBounds);

    let color = albedo * (vec3<f32>(0.34, 0.37, 0.42) + vec3<f32>(1.15, 1.06, 0.92) * ndotl * litShadow)
              + vec3<f32>(0.18, 0.22, 0.28) * puddleMask;
    return vec4<f32>(color, 1.0);
}
```

### 3.2 Flusswasser-Pass (`water.wgsl` + `WaterPass`)
- **Warum KEIN MSAA-Depth-Readback im Shader nötig ist:** Im `4× MSAA` `transparentPass` ist `mainDepth` multisampled – direktes `textureLoad(depth, ...)` würde auf manchen WebGPU/Vulkan-Treibern fehlschlagen. **Saubere Lösung:** `WaterPass` übergibt `bedDepth = max(0.0, waterLevel - terrain.HeightAt(x, z))` direkt in Vertex-`tangent.x` (`bgl::core::Vertex`, `@location(2) tangent : vec4<f32>`)!
- **Pipeline-Target:** `ColorTargetState{.format = gpu::Context::GetHdrFormat(), .blend = rhi::BlendState::AlphaBlend()}`, `DepthStencilState{.format = rhi::Format::Depth24Plus, .depthWriteEnabled = false, .depthCompare = rhi::CompareOp::LessEqual}`, `sampleCount = gpuContext_.GetSampleCount()` (`4`), `cullMode = rhi::CullMode::None`.
- **Uniforms (`@group(0) @binding(0)`):** `WaterUniforms { mat4x4<f32> viewProj; vec4<f32> waterParams; vec4<f32> sunDir; }` (`96` Bytes, `alignas(16)`, `ShaderStage::VertexFragment`).
- **Effekt:** Sanfte Wellen über `timeSec`, flache Uferfarbe (`#4FA8B8`) → tiefe Flussfarbe (`#1E5F74`) abhängig von `bedDepth`, weißer Ufer-Schaum für `bedDepth < 0.22 m` und an Brückenpfeilern.

### 3.3 Gebäude-Auswahlring & Bau-Ghost (`selection_ring.wgsl` + `Overlay3D`)
- **Gebäude-Outline:** Nutzt direkt `EngineCore::selectedNode_` (automatisch von `EngineCore::Render()` an `pipelineManager_.RenderSelectionOutline(...)` übergeben!).
- **Boden-Auswahlring (`pics/image copy.png`):**
  - Pipeline-Target: `ColorTargetState{.format = gpu::Context::GetHdrFormat(), .blend = rhi::BlendState::AlphaBlend()}`, `DepthStencilState{.format = rhi::Format::Depth24Plus, .depthWriteEnabled = false, .depthCompare = rhi::CompareOp::LessEqual}`, `sampleCount = gpuContext_.GetSampleCount()` (`4`), `cullMode = rhi::CullMode::None`.
  - `@group(0) @binding(0)` `RingUniforms { mat4x4<f32> viewProj; vec4<f32> centerRadiusTime; vec4<f32> color; }` (**`96` Bytes**, `alignas(16)`, `ShaderStage::VertexFragment`).
  - Ein einfaches `[-1..+1]` Quad in XZ auf `Y = terrainHeight + 0.06 m`, skaliert mit `radius`; `fs_ring` berechnet `r = length(localXz)` und zeichnet 4 rotierende goldene Bogen-Segmente (`#FFD05A`) bei `r ∈ [0.84, 0.96]`.
- **Bau-Ghost:** Temporäres Prefab-`SceneNode` mit `MaterialUniforms.baseColorFactor` grün (`[0.35, 1.0, 0.45, 0.65]`) bzw. rot (`[1.0, 0.30, 0.30, 0.65]`) und `alphaMode = AlphaMode::Blend`.

---

## 4. Multi-Prefab-Instancing & Per-Siedler-Skinning

1. **Multi-Asset-Instancing (`PrefabRegistry`):**
   - `FastGltfLoader` lädt jedes `.glb`-Asset einmalig als Prefab (`std::shared_ptr<scene::Scene>`).
   - **Kritischer `PipelineScene.cpp:517`-Vertrag:** `PrepareScene(scene)` überspringt Bilder mit `i >= scene.gpuTextures.size()`! Beim Registrieren eines Prefabs in `targetScene` zuerst `cpuImages` (und remapped `materials`) übertragen, danach **`targetScene.gpuTextures.resize(targetScene.cpuImages.size());`** aufrufen, und anschließend `pipelineManager_.PrepareScene(targetScene)`!
   - Beim Platzieren in der Welt wird eine neue `scene::SceneNode` angelegt, die auf die geteilte `std::shared_ptr<scene::Mesh>` des Prefabs verweist (Zero-Copy-Mesh-Sharing!).
   - Wiederkehrende Natur-Props (`grass_billboard_clump`, `flower_billboard_clump`, `oak_tree`, `pine_tree`, `rock_01`) nutzen `SceneNode::instanceTransforms` (`EXT_mesh_gpu_instancing` in `PipelineManager`), sodass hunderte Pflanzen in wenigen Draw Calls rendern.
2. **Per-Siedler-Skinning (`VillagerAnim`) & `socket_carry`:**
   - Da `Skin::ComputeJointMatrices` aus `scene.allNodes[joints[j]]->worldTransform` liest, klont `PrefabRegistry` für jeden Siedler seine Skelett-Joint-Nodes nach `targetScene.allNodes`, legt einen eigenen `Skin` mit geoffsetteten `joints[j]` an und ruft `PrepareScene(targetScene)` auf. `VillagerAnim` evaluiert pro Siedler den eigenen Clip (`Idle`, `Walk`, `WalkCarry`, `Work`) und aktualisiert vor dem Render-Pass den `socket_carry`-Child-Transform (`villagerWorld * boneGlobalTransform[socketCarryIdx]`).

---

## Verwandte Dokumente
- **Welt, Terrain & Picking:** [03 – Weltaufbau & Terrain](./03_welt_terrain_und_physik.md)
- **Rigging & Attachment-Regeln:** [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md)
- **Engine-Konventionen:** [WGSL Shader Contracts](../engine/docs/WGSL_SHADER_CONTRACTS.md) · [ADR 0002 (Color Space & Depth)](../engine/docs/ADR/0002-color-space-and-depth-conventions.md)
