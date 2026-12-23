# Game Documentation — Medieval Game ("Dorf & Stein")

> [← Documentation Index](../README.md) · [Engine Handbook](../engine/ENGINE.md) · [Audit (`flaws.md`)](../../flaws.md)

This document consolidates the game's **architecture**, **asset/Blender pipeline**, and **prototype history** (the completed `v0.4` standalone specification is archived at Git tag `0.4`).

---

## 1. Dual-Target Architecture & Subsystems

The game enforces a strict boundary between platform-neutral simulation code and engine/platform adapters (`engine/scripts/check_layering.py`):

### Simulation — `game/src/sim/` (`medieval_sim`)
Pure C++23 (`glm`, `nlohmann_json`) with zero SDL2, RHI, GPU, UI, or audio dependencies — enabling native desktop execution (`medieval_game`) as well as future browser compilation (`Emscripten/WASM`).

- **`TerrainWorld`:** `256×256 m` heightfield (`257×257` samples), 3-zone terrain relief (flat village green, northeast orchard terrace, southern ridge, northwest quarry, river, millpond, mountain stream), `512×512` hi-res splatmap, contact AO, `CarveRoadRamp`, and desire-path wear (`desireHeat_`).
- **`NavGrid`:** `256×256` navigation grid, `CellKind` traversal costs, bridge/water passability logic, and zero-allocation A\* (`AStarScratch` with generation stamping).
- **`Economy` & `Logistics`:** 5 production and food chains (logs/planks, stone/ashlar, ore/charcoal/tools, wheat/flour/bread, plus apples, vegetables, cheese, and fish), construction-site progression, food-variety morale bonus, village feast (`TriggerFeast`), and villager transport FSM.
- **`SettlementWorld` & `WorldLoader`:** JSON world loading (`buildings.json`, `world_01.json`), save/load serialization (`SerializeJson` / `DeserializeJson`), quest tracking, and `UiSnapshot` generation (`uiStateVersion_`).

### Rendering & Host — `game/src/render/` & `game/src/MedievalApp.*` (`medieval_game`)
Connects `medieval_sim` to `bgl::engine::EngineCore`:

- **`TerrainPass`:** 4×4 frustum-culled terrain chunks with a shared index buffer, `dirtyChunkMask_`, 9-tap tent PCF shadows, and triplanar cliff shading (`terrain.wgsl`).
- **`WaterPass`:** River, millpond, and mountain-stream meshes featuring dual-normal Fresnel, cubemap reflections, GGX sun specular, and Beer-Lambert depth absorption (`water.wgsl`).
- **`FloraSystem`:** GPU-instanced biome forests, rocks, and shrubs with per-instance tinting and wind phase (`64 B` row-3 matrix packing), plus billboard effects (chimney smoke, waterfall spray, morning mist, rain, HDR fireflies).
- **`VillagerAnim`:** Independent per-character skeletal clips (`Idle`, `Walk`, `WalkCarry`, `WalkPush`, `Work`, `Talk`, `Sit`, `AxeChop`, `SowHarvest`) with `0.18 s` rest-pose crossfades, animation LOD, socket-attached props, and staged construction growth (`BuildingMesh` / `ConstructionScaffold`).
- **`GameHud`:** Retained analytical SDF UI (`bgl::ui::UiContext`) styled in parchment and oak with a `1024×1024` icon atlas, live FPS counter, build dock, recipe inspector, and `[F3]` telemetry.
- **`AudioAdapter` & `Overlay3D`:** 3D spatial audio via `bgl::audio::SoundEngine` (`miniaudio`), plus selection rings, supply lines, and road previews.

### Camera & Input
- **RTS Orbit Camera:** Logarithmic zoom (`4.2 m` to `56.0 m`) with terrain-aware pitch floor clamping.
- **Over-the-Shoulder Camera (`[F]` / `L3`):** Tracks the selected villager from behind the shoulder.
- **PS5 DualSense:** Native SDL2 HIDAPI support with haptic rumble, analog stick panning/orbiting, trigger zoom, action buttons, and D-pad speed control.

---

## 2. Assets & Blender Pipeline

### Standards & Validation
- **Format:** Binary glTF 2.0 (`.glb`), Y-up, metric scale, embedded materials/textures, and exported tangents.
- **Character Skeleton Sockets:** `socket_carry`, `socket_push`, `socket_hand_r`, `socket_hand_l`.
- **Building Anchors:** `SmokeAnchor` (chimney smoke), `SailWheel` / `WaterWheel` / `CraneArm` (animated parts), `DoorwayStockpile` (storage piles), and `BuildingMesh` / `ConstructionScaffold` (staged construction).
- **Validator:**
  ```bash
  node game/tools/validate_glb.mjs game/assets/models/*/*.glb
  ```

### Generator Scripts (`game/tools/`)
- `templates/medieval_kit.py` — Shared PBR materials (including HDR emissive `window_glow` and `oven_embers`), beveled boxes, roofs, half-timbering, and leaf-card geometry helpers.
- `assets/gen_buildings_*.py` — Building models (`bakery`, `windmill`, `watermill`, `stonemason`, `cottage_thatch`, `cottage_tile`, `manor_house`, `woodcutter_shed`, `quarry`, `blacksmith`, `charcoal_kiln`, `warehouse`, `construction_site`, `tavern`, `market_stall`, `village_well`, `wooden_bridge`, `stone_bridge`, `orchard`, `sheep_pasture`, `fishery`).
- `assets/gen_villager.py` & `gen_villager_roles.py` — Villagers (`villager`, `villager_builder`, `villager_baker`, `villager_farmer`, `villager_woman`) with 9 NLA clips.
- `assets/gen_trees_bushes_extra.py` & nature scripts — Trees, shrubs, rocks, crop fields, and decorative flora (`game/assets/models/natur/`).
- `assets/gen_props.py` & `gen_resource_props.py` — Tools, carts, crates, and food props (`apple_basket`, `cheese_wheel_tray`, `fish_crate`, `pumpkin_crate`, `bread_basket`, etc.).
- `assets/gen_ui_icons.py` — `1024×1024` UI icon atlas `game/assets/textures/ui_icons_atlas.png` (8×8 grid).
- `assets/gen_audio.py` — Procedural 16-bit WAV sound effects (`game/assets/audio/`, including `feast_bell.wav`).

*Note:* Always invoke Blender generator scripts with `--python-exit-code 1`:
```bash
blender -b --python-exit-code 1 --python game/tools/assets/gen_villager.py
```

---

## 3. Prototype History (Git Tags)

- **`0.1-p01` / `0.1` — Foundation & Village Diorama:** `medieval_sim` / `medieval_game` split, `256×256` terrain, initial village layout, bakery/mill chains, baseline camera, and shader pipeline.
- **`0.2` — Interactive Settlement:** 52 `.glb` assets, construction sites, 5 production chains, 4 villager roles, village livestock (`chicken`, `sheep`, `pig`), A\* logistics, building upgrades, warning badges, save/load (`world_save.json`), and 3D audio.
- **`0.3` — Visuals, NPCs & Performance:** Camera-focused shadows, `512×512` splatmap + contact AO, leaf-card trees, reworked NPC meshes + `WalkPush` wheelbarrow, static/dynamic `Quadtree`, animation LOD, `LOD 0..3`, and GPU-instanced sectors.
- **`0.4` — Rendering Quality, Core Engine Upgrades, Icon UI, 5 Foods & DualSense:**
  - *Core Engine & Performance:* Flicker-free `LOD1` shadows with wind sync and alpha fast path, 3×3 GTAO blur, `lights[32]` frustum culling, `depthReadOnly` transparent pass, conditional `OpaqueSnapshot`, `64 B` per-instance tint/wind phase, `IsZeroScale()` early-outs, allocation-free `SceneNode::UpdateTransforms`, and `0 B` A\* scratch buffer.
  - *Visuals & Animation:* HDR bloom + `AgX`, evening fireflies, Beer-Lambert/Fresnel/cubemap water, 3-zone terrain + triplanar cliffs + desire paths, `0.18 s` animation crossfade + 4 new clips + staged construction growth.
  - *Gameplay & Controls:* Parchment-and-oak icon HUD (`ui_icons_atlas.png`) with live FPS counter, 5 foods (`Bread`, `Apples`, `Vegetables`, `Cheese`, `Fish`) + village feast (`TriggerFeast`), close zoom (`4.2 m`), shoulder camera (`[F]` / `L3`), and PS5 DualSense with haptics.

Open graphics/engine bugs and upcoming improvements are tracked in [`flaws.md`](../../flaws.md).

## Shared Engine Runtime & Shader Layout

- Game-specific WGSL shaders live under `games/<game>/src/render/shaders/` (e.g. `games/medieval/src/render/shaders/{terrain,water}.wgsl` and `games/3d-racer/src/render/shaders/*.wgsl`) and are compiled/validated via `node engine/scripts/compile_shaders_spirv.mjs` (`task compile-shaders`).
- Both `medieval_game` and `3d_racer` mount their project VFS root via `Vfs::MountProjectDefaults`, register their shader directory via `ShaderManager::AddShaderDirectory`, parse standard flags via `ParseCommonCliArgs`, pump SDL events/gamepad via `EngineCore::PumpPlatformEvents` + `bgl::Input`, export PNG screenshots via `EngineCore::SaveScreenshot` (no direct `libpng` linkage or `<png.h>`), and reuse `PrefabLibrary`, `SubtreeAnimator`, `GraphicsPipelineBuilder`, `GpuTextureUtils`, `SelectionRingPass`, `RibbonTrailPass`, `UiThemePreset`, and `UiLoadingOverlay`.
