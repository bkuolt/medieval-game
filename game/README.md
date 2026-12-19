# `game/` – Medieval Settlement Game („Dorf & Stein“)

> **Navigation:** [← Repository-Portal](../README.md) · [Master-Übersicht](../Plan.md) · [Asset-Status (`18/29 .glb`, `10` PNGs)](../plan/assets.md) · [Arbeitspakete (`T01`–`T14`)](../plan/07_implementierungsplan_arbeitspakete.md) · [Erster Prototyp](../plan/09_erster_prototyp.md) · [Engine-Doku](../engine/README.md)

Dieser Ordner enthält **ausschließlich spielspezifische Dateien** und ist sauber von der [`engine/`](../engine/)-Basis getrennt.

## Verzeichnisstruktur

- **`CMakeLists.txt`** – Bindet die Spiel-Targets (`medieval_sim` + `medieval_game` → `bgl::engine`) ins Root-CMake ein (ab `T01`).
- **`src/sim/`** – Plattformneutrale C++23-Spielsimulation (`TerrainWorld`, `NavGrid`, `Picking`, `Economy`, `Logistics`, `WorldLoader`, `SettlementWorld`) – darf **keine** SDL2-, RHI-, GPU-, UI- oder Audio-Header einbinden (`engine/scripts/check_layering.py`).
- **`src/render/`** – Spielspezifische Engine-Adapter (`PrefabRegistry`, `TerrainPass`, `WaterPass`, `Overlay3D`, `VillagerAnim`, `AudioAdapter`, `GameHud`).
- **`assets/`** – Spiel-Assets ([Bestandsliste in `plan/assets.md`](../plan/assets.md)):
  - `models/gebaeude/` (`bakery.glb`, `windmill.glb`, `watermill.glb`, `stonemason.glb`), `models/charaktere/` (`villager.glb`), `models/natur/` (13 Pflanzen-, Baum-, Beet- & Billboard-`.glb`s), `models/props/`
  - `textures/` (10 erzeugte PNGs: `terrain_*`, `billboard_*`, `particle_*`, `selection_ring.png`), `data/`, `audio/`, `fonts/`
- **`tools/`** – Blender-`bpy`-Pipeline (`templates/medieval_kit.py`, `assets/gen_*.py`) & Validator ([`validate_glb.mjs`](tools/validate_glb.mjs)).
- **`pics/`** – Visuelle Konzeptbilder des Ziel-Looks & Ziel-Rendering (`ingame_preview.png`).

## Asset-Validator ausführen

```bash
node game/tools/validate_glb.mjs game/assets/models/*/*.glb
```
