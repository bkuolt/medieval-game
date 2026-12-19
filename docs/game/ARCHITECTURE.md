# Spiel-Architektur & Systeme („Dorf & Stein“)

> [← Dokumentations-Index](../README.md)

## 1. Layering & Zielplattformen

Das Spiel trennt strikt zwischen plattformneutraler Simulation und Engine-Adaptern (`engine/scripts/check_layering.py`):

- **`game/src/sim/` (`medieval_sim`):**
  Reines C++23 (`glm`, `nlohmann_json`) ohne SDL2-, RHI-, GPU-, UI- oder Audio-Includes. Dadurch sowohl nativ (`medieval_game`) als auch perspektivisch im Browser (`Emscripten/WASM`) lauffähig.
  - `TerrainWorld`: `256×256 m` Heightfield (`257×257`), 3-Zonen-Relief (ebener Dorfplatz, NO-Obstterrasse, Südrücken, NW-Steinbruch, Fluss, Mühlteich, Gebirgsbach), `512×512` Hi-Res-Splatmap, Kontakt-AO, `CarveRoadRamp` und Trampelpfad-Abnutzung (`desireHeat_`).
  - `NavGrid`: `256×256`-Grid, `CellKind`-Kosten, Brücken- und Wasser-Logik sowie Zero-Alloc-A\* (`AStarScratch` mit Generations-Stempel).
  - `Economy` & `Logistics`: 5 Produktions- & Nahrungsketten (Holz/Bretter, Stein/Quader, Erz/Kohle/Werkzeug, Weizen/Mehl/Brot sowie Äpfel, Gemüse, Käse, Fisch), Baustellen-Fortschritt, Nahrungsvielfalt-Moralbonus, Dorffest (`TriggerFeast`) und Siedler-Transport-FSM.
  - `SettlementWorld` & `WorldLoader`: JSON-Weltladen (`buildings.json`, `world_01.json`), Save/Load (`SerializeJson` / `DeserializeJson`), Quest-System und `UiSnapshot`-Erzeugung (`uiStateVersion_`).

- **`game/src/render/` & `game/src/MedievalApp.*` (`medieval_game`):**
  Bindet `medieval_sim` an `bgl::engine::EngineCore`:
  - `TerrainPass`: 4×4 frustum-gecullte Terrain-Chunks mit gemeinsamem Index-Buffer, `dirtyChunkMask_`, 9-Tap-Tent-PCF-Schatten und Triplanar-Klippen-Shader (`terrain.wgsl`).
  - `WaterPass`: Bach-, Teich- und Gebirgsbach-Mesh mit Dual-Normal-Fresnel, Cubemap-Reflexionen, GGX-Sonnenglanz und Beer-Lambert-Absorption (`water.wgsl`).
  - `FloraSystem`: GPU-instanzierte Biome-Wälder, Felsen und Büsche mit Per-Instance-Tint/Windphase (`64B` Row-3-Packing) sowie Billboards (Kaminrauch, Gischt, Morgennebel, Regen, HDR-Glühwürmchen).
  - `VillagerAnim`: Unabhängige Skelett-Clips pro Figur (`Idle`, `Walk`, `WalkCarry`, `WalkPush`, `Work`, `Talk`, `Sit`, `AxeChop`, `SowHarvest`) mit `0.18s` Rest-Pose-Crossfade, Animation-LOD, Socket-Props und wachsenden Baustellen (`BuildingMesh` / `ConstructionScaffold`).
  - `GameHud`: Retained-SDF-UI (`bgl::ui::UiContext`) im Pergament-&-Eiche-Stil mit `1024×1024`-Icon-Atlas, Live-FPS-Zähler, Bau-Dock, Rezept-Inspektor und `[F3]`-Telemetrie.
  - `AudioAdapter` & `Overlay3D`: 3D-Audio über `bgl::audio::SoundEngine` (`miniaudio`) sowie Selektionsringe, Versorgungslinien und Weg-Vorschau.

## 2. Kamera & Eingabe

- **RTS-Orbit-Kamera:** Logarithmisches Zoomen (`4.2 m` bis `56.0 m`) mit Terrain-Pitch-Bodenclamp, geschwenkte Übersicht bis Nahaufnahme.
- **Schulter-Kamera (`[F]` / `L3`):** Verfolgt ausgewählte Siedler aus Schulterperspektive.
- **PS5 DualSense:** Native SDL2-HIDAPI-Unterstützung inkl. Haptik-Rumble, Stick-Panning/Orbit, Triggern für Zoom, Aktionstasten und D-Pad-Tempo.
