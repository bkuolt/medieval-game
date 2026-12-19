# Spiel-Dokumentation („Dorf & Stein“)

> [← Dokumentations-Index](../README.md) · [Engine-Handbuch](../engine/ENGINE.md) · [Aktuelles Audit (`flaws.md`)](../../flaws.md)

Diese Datei bündelt **Architektur**, **Asset-Pipeline** und **Prototypen-Historie** des Spiels (die abgeschlossene `v0.4`-Einzelspezifikation ist im Git-Tag `0.4` archiviert).

---

## 1. Dual-Target-Architektur & Systeme

Das Spiel trennt strikt zwischen plattformneutraler Simulation und Engine-Adaptern (`engine/scripts/check_layering.py`):

### Simulation — `game/src/sim/` (`medieval_sim`)
Reines C++23 (`glm`, `nlohmann_json`) ohne SDL2-, RHI-, GPU-, UI- oder Audio-Includes — dadurch nativ (`medieval_game`) und perspektivisch im Browser (`Emscripten/WASM`) lauffähig.

- **`TerrainWorld`:** `256×256 m` Heightfield (`257×257`), 3-Zonen-Relief (ebener Dorfplatz, NO-Obstterrasse, Südrücken, NW-Steinbruch, Fluss, Mühlteich, Gebirgsbach), `512×512` Hi-Res-Splatmap, Kontakt-AO, `CarveRoadRamp` und Trampelpfad-Abnutzung (`desireHeat_`).
- **`NavGrid`:** `256×256`-Grid, `CellKind`-Kosten, Brücken- und Wasser-Logik sowie Zero-Alloc-A\* (`AStarScratch` mit Generations-Stempel).
- **`Economy` & `Logistics`:** 5 Produktions- & Nahrungsketten (Holz/Bretter, Stein/Quader, Erz/Kohle/Werkzeug, Weizen/Mehl/Brot sowie Äpfel, Gemüse, Käse, Fisch), Baustellen-Fortschritt, Nahrungsvielfalt-Moralbonus, Dorffest (`TriggerFeast`) und Siedler-Transport-FSM.
- **`SettlementWorld` & `WorldLoader`:** JSON-Weltladen (`buildings.json`, `world_01.json`), Save/Load (`SerializeJson` / `DeserializeJson`), Quest-System und `UiSnapshot`-Erzeugung (`uiStateVersion_`).

### Rendering & Host — `game/src/render/` & `game/src/MedievalApp.*` (`medieval_game`)
Bindet `medieval_sim` an `bgl::engine::EngineCore`:

- **`TerrainPass`:** 4×4 frustum-gecullte Terrain-Chunks mit gemeinsamem Index-Buffer, `dirtyChunkMask_`, 9-Tap-Tent-PCF-Schatten und Triplanar-Klippen-Shader (`terrain.wgsl`).
- **`WaterPass`:** Bach-, Teich- und Gebirgsbach-Mesh mit Dual-Normal-Fresnel, Cubemap-Reflexionen, GGX-Sonnenglanz und Beer-Lambert-Absorption (`water.wgsl`).
- **`FloraSystem`:** GPU-instanzierte Biome-Wälder, Felsen und Büsche mit Per-Instance-Tint/Windphase (`64B` Row-3-Packing) sowie Billboards (Kaminrauch, Gischt, Morgennebel, Regen, HDR-Glühwürmchen).
- **`VillagerAnim`:** Unabhängige Skelett-Clips pro Figur (`Idle`, `Walk`, `WalkCarry`, `WalkPush`, `Work`, `Talk`, `Sit`, `AxeChop`, `SowHarvest`) mit `0.18s` Rest-Pose-Crossfade, Animation-LOD, Socket-Props und wachsenden Baustellen (`BuildingMesh` / `ConstructionScaffold`).
- **`GameHud`:** Retained-SDF-UI (`bgl::ui::UiContext`) im Pergament-&-Eiche-Stil mit `1024×1024`-Icon-Atlas, Live-FPS-Zähler, Bau-Dock, Rezept-Inspektor und `[F3]`-Telemetrie.
- **`AudioAdapter` & `Overlay3D`:** 3D-Audio über `bgl::audio::SoundEngine` (`miniaudio`) sowie Selektionsringe, Versorgungslinien und Weg-Vorschau.

### Kamera & Eingabe
- **RTS-Orbit-Kamera:** Logarithmisches Zoomen (`4.2 m` bis `56.0 m`) mit Terrain-Pitch-Bodenclamp.
- **Schulter-Kamera (`[F]` / `L3`):** Verfolgt ausgewählte Siedler aus Schulterperspektive.
- **PS5 DualSense:** Native SDL2-HIDAPI-Unterstützung inkl. Haptik-Rumble, Stick-Panning/Orbit, Triggern für Zoom, Aktionstasten und D-Pad-Tempo.

---

## 2. Assets & Blender-Pipeline

### Standards & Validierung
- **Format:** Binary glTF 2.0 (`.glb`), Y-Up, Meter-Skalierung, eingebettete Materialien/Texturen, Tangenten exportiert.
- **Skelett-Sockets (Charaktere):** `socket_carry`, `socket_push`, `socket_hand_r`, `socket_hand_l`.
- **Gebäude-Anker:** `SmokeAnchor` (Kaminrauch), `SailWheel` / `WaterWheel` / `CraneArm` (rotierende Teile), `DoorwayStockpile` (Lagerstapel), `BuildingMesh` & `ConstructionScaffold` (wachsende Baustellen).
- **Validator:**
  ```bash
  node game/tools/validate_glb.mjs game/assets/models/*/*.glb
  ```

### Generierungs-Skripte (`game/tools/`)
- `templates/medieval_kit.py` — Gemeinsame PBR-Materialien (inkl. `window_glow` & `oven_embers` HDR-Emissives), Bevel-Boxen, Dächer, Fachwerk und Blattkarten-Geometrie.
- `assets/gen_buildings_*.py` — Gebäude-Modelle (`bakery`, `windmill`, `watermill`, `stonemason`, `cottage_thatch`, `cottage_tile`, `manor_house`, `woodcutter_shed`, `quarry`, `blacksmith`, `charcoal_kiln`, `warehouse`, `construction_site`, `tavern`, `market_stall`, `village_well`, `wooden_bridge`, `stone_bridge`, `orchard`, `sheep_pasture`, `fishery`).
- `assets/gen_villager.py` & `gen_villager_roles.py` — Dorfbewohner (`villager`, `villager_builder`, `villager_baker`, `villager_farmer`, `villager_woman`) mit 9 NLA-Clips.
- `assets/gen_trees_bushes_extra.py` & Natur-Skripte — Bäume, Büsche, Felsen, Ackerflächen und Deko-Vegetation (`game/assets/models/natur/`).
- `assets/gen_props.py` & `gen_resource_props.py` — Werkzeuge, Karren, Kisten und Lebensmittel-Props (`apple_basket`, `cheese_wheel_tray`, `fish_crate`, `pumpkin_crate`, `bread_basket`, etc.).
- `assets/gen_ui_icons.py` — `1024×1024` Icon-Atlas `game/assets/textures/ui_icons_atlas.png` (8×8-Raster).
- `assets/gen_audio.py` — Prozedurale 16-Bit-WAV-Soundeffekte (`game/assets/audio/`, inkl. `feast_bell.wav`).

*Hinweis:* Blender-Skripte stets mit `--python-exit-code 1` aufrufen:
```bash
blender -b --python-exit-code 1 --python game/tools/assets/gen_villager.py
```

---

## 3. Prototypen-Historie (Git-Tags)

- **`0.1-p01` / `0.1` — Grundgerüst & Dorf-Diorama:** Trennung `medieval_sim` / `medieval_game`, `256×256`-Terrain, erstes Dorf-Layout, Bäckerei/Mühlen-Ketten, grundlegende Kamera & Shader-Pipeline.
- **`0.2` — Interaktive Siedlung:** 52 `.glb`-Assets, Baustellen-System, 5 Produktionsketten, 4 Siedler-Rollen, Dorftiere (`chicken`, `sheep`, `pig`), A\*-Logistik, Gebäude-Upgrades, Warn-Badges, Save/Load (`world_save.json`) und 3D-Audio.
- **`0.3` — Grafik, NPCs & Performance:** Camera-Focused Shadows, `512×512` Splatmap + Kontakt-AO, Blattkarten-Bäume, überarbeitete NPC-Meshes + `WalkPush`-Schubkarre, Static/Dynamic-`Quadtree`, Animation-LOD, `LOD 0..3` und GPU-Instancing-Sektoren.
- **`0.4` — Rendering-Qualität, Core-Engine-Upgrades, Icon-UI, 5 Speisen & DualSense:**
  - *Core-Engine & Perf:* Flimmerfreie `LOD1`-Schatten mit Wind-Sync & Alpha-Fast-Path, 3×3-GTAO-Blur, `lights[32]` Frustum-Culling, `depthReadOnly`-Transparent-Pass, bedingter `OpaqueSnapshot`, `64B` Per-Instance-Tint/Windphase, `IsZeroScale()`-Early-Outs, allokationsfreies `SceneNode::UpdateTransforms` und `0 B` A\*-Scratch.
  - *Grafik & Anim:* HDR-Bloom + `AgX`, Abend-Glühwürmchen, Beer-Lambert-/Fresnel-/Cubemap-Wasser, 3-Zonen-Terrain + Triplanar-Klippen + Trampelpfade, `0.18s` Animation-Crossfade + 4 neue Clips + wachsende Baustellen.
  - *Gameplay & Steuerung:* Pergament-&-Eiche-Icon-HUD (`ui_icons_atlas.png`) mit Live-FPS-Zähler, 5 Speisen (`Bread`, `Apples`, `Vegetables`, `Cheese`, `Fish`) + Dorffest (`TriggerFeast`), Nahzoom (`4.2 m`), Schulter-Kamera (`[F]`/`L3`) und PS5 DualSense mit Haptik.

Offene Grafik-/Engine-Bugs und nächste Verbesserungen stehen gebündelt in [`flaws.md`](../../flaws.md).
