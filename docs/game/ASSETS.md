# Assets & Blender-Pipeline („Dorf & Stein“)

> [← Dokumentations-Index](../README.md)

## 1. Standards & Validierung

- **Format:** Binary glTF 2.0 (`.glb`), Y-Up, Meter-Skalierung, eingebettete Materialien/Texturen, Tangenten exportiert.
- **Skelett-Sockets (Charaktere):** `socket_carry`, `socket_push`, `socket_hand_r`, `socket_hand_l`.
- **Gebäude-Anker:** `SmokeAnchor` (Kaminrauch), `SailWheel` / `WaterWheel` / `CraneArm` (rotierende Teile), `DoorwayStockpile` (Lagerstapel), `BuildingMesh` & `ConstructionScaffold` (wachsende Baustellen).
- **Validator:**
  ```bash
  node game/tools/validate_glb.mjs game/assets/models/*/*.glb
  ```

## 2. Generierungs-Skripte (`game/tools/`)

- `templates/medieval_kit.py` — Gemeinsame PBR-Materialien (inkl. `window_glow` & `oven_embers` HDR-Emissives), Bevel-Boxen, Dächer, Fachwerk und Blattkarten-Geometrie.
- `assets/gen_buildings_*.py` — Gebäude-Modelle (`bakery`, `windmill`, `watermill`, `stonemason`, `cottage_thatch`, `cottage_tile`, `manor_house`, `woodcutter_shed`, `quarry`, `blacksmith`, `charcoal_kiln`, `warehouse`, `construction_site`, `tavern`, `market_stall`, `village_well`, `wooden_bridge`, `stone_bridge`, `orchard`, `sheep_pasture`, `fishery`).
- `assets/gen_villager.py` & `gen_villager_roles.py` — Dorfbewohner (`villager`, `villager_builder`, `villager_baker`, `villager_farmer`, `villager_woman`) mit 9 NLA-Clips (`Idle`, `Walk`, `WalkCarry`, `WalkPush`, `Work`, `Talk`, `Sit`, `AxeChop`, `SowHarvest`).
- `assets/gen_trees_bushes_extra.py` & Natur-Skripte — Bäume, Büsche, Felsen, Ackerflächen und Deko-Vegetation (`game/assets/models/natur/`).
- `assets/gen_props.py` & `gen_resource_props.py` — Werkzeuge, Karren, Kisten, Lebensmittel-Props (`apple_basket`, `cheese_wheel_tray`, `fish_crate`, `pumpkin_crate`, `bread_basket`, etc.).
- `assets/gen_ui_icons.py` — Erzeugt den `1024×1024` Icon-Atlas `game/assets/textures/ui_icons_atlas.png` (8×8-Raster).
- `assets/gen_audio.py` — Prozedurale 16-Bit-WAV-Soundeffekte (`game/assets/audio/`, inkl. `feast_bell.wav`).

*Hinweis:* Blender-Skripte stets mit `--python-exit-code 1` aufrufen:
```bash
blender -b --python-exit-code 1 --python game/tools/assets/gen_villager.py
```
