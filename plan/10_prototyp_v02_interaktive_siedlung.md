# 10 – Prototyp v0.2 („Dorf & Stein: Lebendige Siedlung“): Komplexer & Interaktiver Blueprint

> **Navigation:** [← 09 – Prototyp v0.1 (`0.1-p01`)](./09_erster_prototyp.md) · [Master-Übersicht](../Plan.md) · [04 – Gameplay & Logistik](./04_gameplay_ecs_und_systeme.md) · [06 – UI & Audio](./06_ui_hud_und_audio.md) · [Asset-Status (`assets.md`)](./assets.md)

Dieser Blueprint erweitert die getaggte Basis **`0.1-p01`** (`EngineCore`-Hooks, `PrefabRegistry`, RTS-Kamera) zu einem **tief interaktiven Mittelalter-Aufbauspiel** mit **52 validierten `.glb`-Assets** (`18` vorhanden + **`34` neue**), **5 verknüpften Produktionsketten**, **physischen Baustellen mit Gerüsten**, **spezialisierten Siedler-Rollen & Dorftieren**, **autonomer A\*-Logistik (`crate_goods`, `wheelbarrow`, `flour_sack`, `log_bundle`)**, **3D-Versorgungslinien**, **projizierten Warn-Badges**, **Save/Load** und **3D-Spatial-Audio**.

---

## 1. Sprung von v0.1 (`09`) auf v0.2 (`10`)

| Bereich | v0.1 (`09_erster_prototyp.md`) | **v0.2 (Dieser Blueprint)** |
|---|---|---|
| **Asset-Bibliothek** | 20 `.glb`s (`18` fertig + `2` neu) | **52 `.glb`-Modelle** (`18` fertig + **`34` neue**: `14` Gebäude, `5` Charaktere/Tiere, `5` Natur, `10` Props) + `11` PNGs + `10` `.wav`-SFX |
| **Welt & Grafik** | Tal + Bach + Rauch + Auswahlring | + GPU-instanzierte Wiesen/Wälder/Hecken/Felsen (automatisches Roden beim Bauen + temporäre `tree_stump`), 3D-Versorgungslinien, A\*-Straßenvorschau, Tag/Nacht-Laternenlichter, Bau-Staub & Scale-Bounce |
| **Wirtschaft & Bau** | Instant-Platzierung von `cottage_thatch` | **Baustellen-Gerüst (`construction_site`) + Materialanlieferung**, **5 Produktionsketten** (`Holz`, `Stein`, `Nahrung`, `Kohle/Schmiede`, `Taverne`), **Wohnhaus-Versorgung & Zufriedenheit**, **Upgrades** (`cottage_thatch -> cottage_tile -> manor_house`, `wooden_bridge -> stone_bridge`), **Lagerhaus**, **Abriss mit Rückerstattung** |
| **Siedler & Wuselfaktor** | 1 Siedler-Typ läuft feste Route | **4 Siedler-Rollen** (`villager`, `villager_builder`, `villager_baker`, `villager_farmer`), **4 Transport-Props** an `socket_carry` + `hammer_tool` an `socket_hand_r`, **2 frei laufende Dorftier-Arten** (`chicken`, `sheep`), **anklickbare Siedler mit Pfad-Linie & Kamera-Follow** |
| **Interaktion & UI** | Wetter/Zeit-Toggle + 3 Buttons | **4-Tab-Bau-Dock (18 baubare Objekte + Deko)**, **A\*-Straßenpinsel (Erde & Kopfstein)**, **Zaun-/Mauer-Ziehmodus**, **Abriss-Modus (`[X]`)**, **Gebäude-/Siedler-Inspektor**, **projizierte Welt-Warn-Badges**, **4 Meilenstein-Aufträge**, **Save/Load (`world_save.json`)**, **Foto-Modus (`[H]`)** |
| **Audio & Qualität** | Kein Audio, keine Gameplay-Tests | **3D-Spatial-Audio (`miniaudio`)**, **`medieval_sim_tests`-GTest-Suite**, Vulkan- & WebGPU-Verifikation |

---

## 2. Detaillierter Asset-Ausbauplan (`18` vorhanden + `34` neu = `52` `.glb`-Modelle)

Alle neuen Modelle entstehen über die vorhandene Pipeline (`game/tools/templates/medieval_kit.py` → `game/tools/assets/gen_*.py` → `blender -b -P ...`) und müssen `node game/tools/validate_glb.mjs game/assets/models/*/*.glb` mit `0` Fehlern bestehen (`min.y ≈ 0`, `NORMAL`, `TEXCOORD_0`, Triangulierung, Budget- & Node-Checks).

### 2.1 Bereits vorhanden (`18` `.glb`-Modelle + `10` PNGs)
- **Gebäude (4):** `bakery.glb`, `windmill.glb`, `watermill.glb`, `stonemason.glb`
- **Charaktere (1):** `villager.glb`
- **Natur (13):** `apple_tree.glb`, `oak_tree.glb`, `pine_tree.glb`, `birch_tree.glb`, `berry_bush.glb`, `forest_fern.glb`, `river_reeds.glb`, `sunflower_clump.glb`, `wildflower_cluster.glb`, `wheat_field.glb`, `vegetable_patch.glb`, `flower_billboard_clump.glb`, `grass_billboard_clump.glb`
- **Texturen (10):** `terrain_{grass,dirt,cobble,rock}.png`, `billboard_{grass_tuft,wildflower}.png`, `particle_{smoke,rain_drop,spark}.png`, `selection_ring.png`

### 2.2 Neue Gebäude (`game/assets/models/gebaeude/` — `14` neue `.glb`s)

| # | Asset-Datei | Footprint | Ziel-Tris | Pflicht-Nodes / Besonderheiten | Gameplay-Rolle in v0.2 | Generator-Skript |
|---|---|---|---|---|---|---|
| 1 | `cottage_thatch.glb` | `5×4 m` | `4.500–6.500` | `SmokeAnchor`, Bogen-Gaube, Holzschuppen, `flower_box`, `mat_window_glow` | Basis-Wohnhaus (`+4` Siedler), upgradebar zu `cottage_tile` | `gen_cottages.py` |
| 2 | `cottage_tile.glb` | `5×4 m` | `5.000–7.500` | `SmokeAnchor`, gestuftes `roof_tile_a/b`, Steintreppe, Vordach, 2 Fässer | Ausgebautes Wohnhaus (`+6` Siedler), upgradebar zu `manor_house` | `gen_cottages.py` |
| 3 | `manor_house.glb` | `7×6 m` | `10.000–14.500` | `SmokeAnchor`, 2-geschossiges Fachwerk, Dachreiter/Erker, Stoffbanner, Doppel-Eingang | Großes Vogthaus (`+10` Siedler, `+10%` Zufriedenheit-Aura in `24 m`) | `gen_cottages.py` |
| 4 | `woodcutter_shed.glb` | `4×4 m` | `2.800–4.200` | Offener Balken-Unterstand, gestapeltes Brennholz, Hackklotz mit Axt, 3 Stämme | Produziert `logs` (`6.0 s`), rodet markierte Bäume in Umgebung | `gen_industry.py` |
| 5 | `quarry.glb` | `7×7 m` | `9.000–13.500` | **`CraneArm`** (drehbarer Holzkran), Arbeitsgerüste, gespaltene Felswand, Loren-Schienen | Produziert `raw_stone` & `iron_ore` (nur am NW-Steinbruch-Hang) | `gen_industry.py` |
| 6 | `blacksmith.glb` | `5×5 m` | `10.000–14.000` | `SmokeAnchor`, offene Schmiede-Esse (`mat_oven_embers`), Amboss, Blasebalg, Werkzeugständer | Produziert `tools` aus `iron_ore + coal` (`8.0 s`); `+25%` Bau-/Arbeitstempo | `gen_industry.py` |
| 7 | `charcoal_kiln.glb` | `4×4 m` | `4.000–6.000` | `SmokeAnchor`, gewölbter Erd-/Ziegelmeiler (`mat_brick_oven`), Holzstapel, glühende Luke | Wandelt `2 logs → 3 coal` (`7.0 s`) als effizienter Brennstoff | `gen_industry.py` |
| 8 | `warehouse.glb` | `6×5 m` | `7.500–11.000` | Großes Scheunentor, Kranbalken am Giebel, Verladerampe, Holzkisten & Fässer | Dorf-Lagerhaus (`+60` globale Lagerkapazität, Logistik-Puffer) | `gen_industry.py` |
| 9 | `construction_site.glb` | `4×4 m` | `2.400–3.600` | Holzgerüst-Rahmen, Leiter, abgesteckte Eckpfähle mit Seil, Materialstapel | Wird während `BuildingPhase::Constructing` skaliert auf Baustelle angezeigt | `gen_industry.py` |
| 10 | `tavern.glb` | `6×5 m` | `9.500–13.500` | `SmokeAnchor`, Wirtshaus-Ausleger, Außentische/-bänke, Bierfässer, viele `mat_window_glow` | Verbraucht `bread + apples`, liefert `+25%` Zufriedenheits-Aura (`22 m`) | `gen_village_hub.py` |
| 11 | `market_stall.glb` | `3×3 m` | `3.200–4.800` | Gestreiftes Marktdach (`awning_cream/ochre`), Auslagen mit Brot, Äpfeln & Körben | Zentraler Versorgungs-Hub für Wohnhäuser (kürzere Wege) | `gen_village_hub.py` |
| 12 | `village_well.glb` | `2×2 m` | `1.800–3.000` | 16-Feldstein-Ring, Wasserfläche, Holzpfosten, Ziegeldach, Kurbel & Holzeimer | Zufriedenheits-Aura (`+15%` in `18 m` Radius) | `gen_village_hub.py` |
| 13 | `wooden_bridge.glb` | `6×2.4 m` | `1.400–2.200` | 2 gebogene Längsträger, 22 einzelne Querbohlen, 8 Geländerpfosten + Handlauf | Flussübergang (`Bridge`-Zellen im `NavGrid`), upgradebar zu `stone_bridge` | `gen_bridges.py` |
| 14 | `stone_bridge.glb` | `7×3.0 m` | `3.200–4.600` | Gemauerter Rundbogen aus Einzel-Keilsteinen, Kopfstein-Fahrbahn, Steinbrüstung | Schwere Steinbrücke (`cost = 0.7`, passend für Kopfstein-Hauptstraßen) | `gen_bridges.py` |

### 2.3 Neue Charaktere & Dorftiere (`game/assets/models/charaktere/` — `5` neue `.glb`s)
*(Alle Siedler nutzen denselben 21-Bone-Rig aus `gen_villager.py` inkl. `socket_carry`, `socket_hand_l`, `socket_hand_r` und Clips `Idle`, `Walk`, `WalkCarry`, `Work`!)*

| # | Asset-Datei | Ziel-Tris | Visuelle Unterscheidung & Rig | Rolle in v0.2 | Generator-Skript |
|---|---|---|---|---|---|
| 15 | `villager_builder.glb` | `3.200–4.200` | Braun-ochre Handwerkerschürze, Werkzeuggürtel, Lederkappe | Baustellen-Arbeiter, Steinmetz, Holzfäller, Schmied | `gen_villager_roles.py` |
| 16 | `villager_baker.glb` | `3.200–4.200` | Cremeweiße Schürze, Bäckermütze, mehlbestäubte Stiefel | Bäcker, Müller, Tavernen- & Marktträger | `gen_villager_roles.py` |
| 17 | `villager_farmer.glb` | `3.200–4.200` | Strohhut, grünbraune Tunika, Schultertuch | Bauer (Weizen/Gemüse), Köhler | `gen_villager_roles.py` |
| 18 | `chicken.glb` | `380–550` | Weiß/braun/roter Kamm, Flügel, Schwanzfedern; Clips `Idle`, `Walk`, `Peck` | Ambient-Dorftier (`3–5` m Radius um Höfe & Bäckerei, ohne A\*) | `gen_animals.py` |
| 19 | `sheep.glb` | `750–1.050` | `subdiv=2` wolliger Körper, dunkler Kopf & Beine; Clips `Idle`, `Walk`, `Graze` | Ambient-Herde auf den Talwiesen außerhalb der Straßen | `gen_animals.py` |

### 2.4 Neue Natur- & Rohstoff-Assets (`game/assets/models/natur/` — `5` neue `.glb`s)

| # | Asset-Datei | Maße | Ziel-Tris | Details | Rolle in v0.2 | Generator-Skript |
|---|---|---|---|---|---|---|
| 20 | `rock_01.glb` | `1.6×1.4×1.0 m` | `400–700` | Facettierter Granitblock mit Mooskappe (`roof_moss`) | Tal-Deko & Geröll am Hang (instanzierbar) | `gen_nature_extra.py` |
| 21 | `rock_cluster.glb` | `2.8×2.4×1.4 m` | `900–1.400` | 3 verschachtelte Felsen + kleine Steine & Moospolster | Bachufer- & Steinbruch-Umrandung | `gen_nature_extra.py` |
| 22 | `iron_vein.glb` | `2.2×1.8×1.5 m` | `800–1.200` | Dunkler Fels mit metallischen Eisenerz-Kristallen (`metallic=0.85`) | Markiert erzhaltige Stellen am NW-Hang nahe `quarry` | `gen_nature_extra.py` |
| 23 | `tree_stump.glb` | `0.8×0.8×0.55 m` | `350–550` | Abgesägter Baumstamm mit hellem Holzquerschnitt & 4 Wurzeln | Bleibt zeitweise stehen, wenn `woodcutter_shed`/Bau Bäume rodet | `gen_nature_extra.py` |
| 24 | `hedge_row.glb` | `2.0×0.7×1.0 m` | `700–1.100` | Dichtes `subdiv=3` Laubmodul mit einzelnen weißen/roten Blüten | Dekoratives Grundstücks- & Garten-Grün | `gen_nature_extra.py` |

### 2.5 Neue Props, Transportgüter & Dorf-Deko (`game/assets/models/props/` — `10` neue `.glb`s)

| # | Asset-Datei | Maße | Ziel-Tris | Details & Sockets | Rolle in v0.2 | Generator-Skript |
|---|---|---|---|---|---|---|
| 25 | `crate_goods.glb` | `0.55×0.40×0.35 m` | `400–600` | Offene Lattenkiste mit Brotlaiben & roten Äpfeln | `socket_carry`-Prop für `Bread`, `Apples`, `Tools` | `gen_props.py` |
| 26 | `wheelbarrow.glb` | `1.25×0.65×0.65 m` | `750–1.050` | Holzwanne, Griffholme, Stützbeine, Eisenreifen-Speichenrad + Ladung | `socket_carry`-Prop für `RawStone`, `CutStone`, `Wheat`, `Coal` | `gen_props.py` |
| 27 | `flour_sack.glb` | `0.50×0.38×0.62 m` | `280–420` | Zugebundener Leinensack (`mat_sack_linen`) mit Kordel | `socket_carry`-Prop für `Flour` | `gen_props.py` |
| 28 | `log_bundle.glb` | `0.95×0.45×0.40 m` | `320–480` | 3 entrindete Stammstücke mit Eisen-/Seilband | `socket_carry`-Prop für `Logs`, `Planks` | `gen_props.py` |
| 29 | `hammer_tool.glb` | `0.38×0.14×0.08 m` | `140–240` | Holzstiel + geschmiedeter Eisenkopf | `socket_hand_r`-Prop beim `Work`-Clip auf Baustellen & in Schmiede | `gen_props.py` |
| 30 | `lantern_post.glb` | `0.6×0.6×2.5 m` | `450–650` | Holzpfosten, Querarm, Eisenhaken, sechseckige Laterne (`mat_window_glow`) | Bau-/Deko-Objekt, spawnt warmes `PunctualLight` bei Nacht/Regen | `gen_props.py` |
| 31 | `fence_segment.glb` | `2.0×0.2×0.95 m` | `180–280` | 2 Holzpfosten + 2 Querlatten (modular anreihbar) | Ziehbare Feld-/Wegebegrenzung | `gen_props.py` |
| 32 | `stone_wall_segment.glb` | `2.0×0.45×0.85 m` | `420–620` | Trockensteinmauer aus einzelnen Feldsteinen | Ziehbare Hof-/Steinbruch-Mauer | `gen_props.py` |
| 33 | `bench_wood.glb` | `1.5×0.55×0.55 m` | `240–360` | Rustikale Sitzbank mit gezapften Beinen | Deko rund um `market_stall`, `tavern` & `village_well` | `gen_props.py` |
| 34 | `notice_board.glb` | `1.3×0.5×2.0 m` | `380–550` | Überdachtes Dorf-Anschlagbrett mit 3 Pergamentzetteln | Steht am Dorfplatz (`(3, -3)`) als interaktives Info-/Quest-Wahrzeichen | `gen_props.py` |

### 2.6 Zusätzliche Textur & 3D-Audio-Assets
- **Textur (`game/assets/textures/particle_dust.png`, `256×256` RGBA):** Weiche helle Staubwolke für Baustellen-Fertigstellung und Holzfäller-Einschlag (in `gen_textures.py` ergänzen).
- **Audio (`game/assets/audio/*.wav`, `10` prozedurale/lizenzfreie Dateien via `gen_audio.py`):**
  `build_place.wav`, `build_complete.wav`, `road_paint.wav`, `select.wav`, `upgrade.wav`, `bakery_oven.wav`, `watermill_stream.wav`, `stonemason_hammer.wav`, `blacksmith_anvil.wav`, `rain_loop.wav`.

---

## 3. Erweiterte Gameplay-Architektur (`game/src/sim/`)

### 3.1 Alle 11 Waren (`ItemKind`) & 5 Produktionsketten
```cpp
enum class ItemKind : uint8_t {
    Logs = 0, Planks, RawStone, CutStone, IronOre, Coal, Tools,
    Wheat, Flour, Bread, Apples, Count
};
```
1. **Holzkette:** `woodcutter_shed` (`() -> 1 logs`, `6.0 s`) → `watermill` (`1 logs -> 2 planks`, `5.0 s`, nur am Bach).
2. **Steinkette:** `quarry` (`() -> 1 raw_stone` + jeder 3. Zyklus `1 iron_ore`, `7.0 s`, nur NW-Hang) → `stonemason` (`1 raw_stone -> 1 cut_stone`, `6.5 s`).
3. **Kohle- & Schmiedekette:** `charcoal_kiln` (`2 logs -> 3 coal`, `7.0 s`) + `blacksmith` (`1 iron_ore + 1 coal -> 1 tools`, `8.0 s`, gibt `+25%` Tempo-Bonus bei vorhandenem `tools`-Vorrat).
4. **Nahrungskette:** `wheat_field` (`() -> 2 wheat`, `9.0 s`, skaliert Halme `0.25..1.0`) → `windmill` (`2 wheat -> 2 flour`, `6.0 s`) → `bakery` (`1 flour + 1 logs/coal -> 2 bread`, `8.0 s`); plus `vegetable_patch` (`() -> 2 apples`, `8.0 s`).
5. **Versorgung & Moral:** Wohnhäuser (`cottage_thatch`, `cottage_tile`, `manor_house`) und `tavern` konsumieren `bread` + `apples`; `market_stall` zieht Überschüsse zentral an, sodass Träger kürzere Lieferwege zu Häusern haben!

### 3.2 Baustellen-System (`BuildingPhase::Constructing` → `Active`)
- Jedes neu gebaute Gebäude spawnt mit `construction_site.glb` (skaliert auf den Footprint) sowie einem halbtransparenten Ziel-Umriss.
- Die `Logistics`-FSM priorisiert Baustellen-Materialien (`Priority::BuildSite > Priority::Food > Priority::Industry`).
- Sobald alle Baukosten im Baustellen-Lager liegen, laufen zugewiesene `villager_builder` hin, rüsten `hammer_tool.glb` in `socket_hand_r` aus, spielen `Work` und zählen `buildProgressSec` hoch.
- Bei Abschluss ersetzt `MedievalApp` das Gerüst durch das echte Gebäude-Prefab mit `0.35 s` Scale-Bounce (`ease_out_back`), `particle_dust.png`-Ring und `build_complete.wav`.
- *(CLI/HUD-Option `--instant-build` bzw. Sandbox-Schalter für schnelles Bauen bleibt verfügbar.)*

### 3.3 Autonome Logistik, A\*, Upgrades & Dorftiere
- **Straßen-Klassen im `256×256` `NavGrid`:**
  - `RoadCobble` (`0.7`, `3.8 m/s`, kostet `1 cut_stone` je 4 Zellen) · `RoadDirt` / `Bridge` (`1.0`, `3.3 m/s`, kostenlos) · `Grass` (`3.0`, `2.5 m/s`) · `Water`/`Cliff`/`BuildingFootprint` (`Blocked`).
- **`socket_carry`-Mapping pro Ware:**
  - `RawStone`, `CutStone`, `IronOre`, `Coal`, `Wheat` → `wheelbarrow.glb`
  - `Flour` → `flour_sack.glb`
  - `Logs`, `Planks` → `log_bundle.glb`
  - `Bread`, `Apples`, `Tools` → `crate_goods.glb`
- **Gebäude- & Brücken-Upgrades:**
  - `cottage_thatch` → `cottage_tile` (`4 planks + 4 cut_stone`) → `manor_house` (`8 planks + 8 cut_stone + 2 tools`)
  - `wooden_bridge` → `stone_bridge` (`6 cut_stone`)
- **Ambient-Dorftiere (`chicken`, `sheep`):**
  - Rein lokales Wandern/Picken/Grasen (`radius 3–6 m`) um Startanker; zero A\*-Kosten, maximal `8` Hühner + `6` Schafe für hohen Wuselfaktor.

### 3.4 Persistenz (`SaveLoad`) & 4 Meilenstein-Aufträge
- **Save/Load (`world_save.json` via `nlohmann_json`):** Komplette Serialisierung von Terrain-Seed, Straßen-Grid/Splatmap, Deko-Props, Gebäuden (inkl. Baustellenphase & Lagern), Siedlern, Tieren, Ressourcen, Tageszeit, Wetter & Quests (`F5` / `F9`).
- **4 Meilensteine:**
  1. *Brückenschlag & Steinbruch:* `wooden_bridge` (oder `stone_bridge`) über Bach bauen + `quarry` & `stonemason` anbinden.
  2. *Täglich Brot:* Kreislauf `wheat_field -> windmill -> bakery` schließen (`>= 10` Brote).
  3. *Eisen & Glut:* `charcoal_kiln` + `blacksmith` errichten (`>= 4` Werkzeuge).
  4. *Aufstrebende Stadt:* `manor_house` (oder `2× cottage_tile`), `tavern` + `village_well` betreiben (`>= 20` Siedler, `>= 85%` Zufriedenheit).

---

## 4. Render- & UI-Architektur (`game/src/render/`)

- **3D-Linien über `AabbRenderer::AppendLineSegment`:**
  - Funktioniert sofort unter `--backend webgpu` **und** `--backend vulkan` (nutzt `aabb.wgsl`).
  - Zeigt **Versorgungslinien** bei selektiertem Gebäude (grün: Zulieferer, gold: Abnehmer), **aktuellen A\*-Pfad** bei selektiertem Siedler und **Live-A\*-Straßenvorschau** beim Ziehen.
- **GPU-Instancing & Rodung (`FloraSystem`):**
  - Instanziert `grass_billboard_clump` (`36` Tris), `flower_billboard_clump` (`36` Tris), Bäume, Büsche, `rock_01`, `rock_cluster` und `iron_vein` über `SceneNode::instanceTransforms`.
  - Entfernt beim Bauen/Straßenmalen betroffene Flora-Instanzen automatisch und platziert kurzzeitig `tree_stump.glb` bei gerodeten Bäumen.
- **Erweitertes `UiContext`-HUD (`GameHud`):**
  - **Top-Leiste:** Alle 11 Ressourcen (kompakt gruppiert), Bevölkerung nach Rollen (`frei / gesamt`), Zufriedenheit `%`, 4 Meilensteine, Speed (`0x/1x/2x/3x`), Wetter, Tageszeit-Slider, Save/Load, `F3`-Sparkline.
  - **4-Tab-Bau-Dock:** `Wohnen & Dorf` (`cottage_thatch`, `village_well`, `market_stall`, `tavern`, `wooden_bridge`), `Nahrung` (`wheat_field`, `vegetable_patch`, `windmill`, `bakery`), `Rohstoffe & Handwerk` (`woodcutter_shed`, `watermill`, `quarry`, `stonemason`, `charcoal_kiln`, `blacksmith`, `warehouse`), `Wege & Deko` (`Erdweg`, `Kopfstein`, `fence_segment`, `stone_wall_segment`, `lantern_post`, `bench_wood`, `hedge_row`, `Abriss [X]`).
  - **Kontext-Inspektor & projizierte Welt-Warn-Badges:** Gebäude-Inspektor inkl. Arbeiter-`+/-`, Pause, Upgrade, Abriss; Siedler-Inspektor inkl. Kamera-Follow; bis zu 6 klickbare `CreateBadge`-Warnungen über Problemgebäuden; Foto-Modus `[H]`.

---

## 5. Atomarer Umsetzungsplan (`V2-01` bis `V2-10`)

1. **`V2-01` – `256×256` Terrain, Splatmap-Shader, Wasser & Auswahlring**
   - `sim/TerrainWorld`, `terrain.wgsl` + `TerrainPass` (`4×4` Chunks), `water.wgsl` + `WaterPass`, `selection_ring.wgsl` + `Overlay3D`.
   - *Verify:* `medieval_game --backend webgpu --headless --frames 5` + Terrain-Unit-Tests.
2. **`V2-02` – Vollständige `34` neuen `.glb`-Assets, `particle_dust.png` & `10` `.wav`-SFX**
   - `gen_cottages.py`, `gen_industry.py`, `gen_village_hub.py`, `gen_bridges.py`, `gen_villager_roles.py`, `gen_animals.py`, `gen_nature_extra.py`, `gen_props.py`, `gen_textures.py` (`particle_dust.png`), `gen_audio.py`.
   - *Verify:* `node game/tools/validate_glb.mjs game/assets/models/*/*.glb` (`52/52` `.glb`s mit `0` Fehlern!).
3. **`V2-03` – JSON-Datenlayer (`nlohmann_json`), `NavGrid` & Ray-Picking + `medieval_sim_tests`**
   - `nlohmann_json/3.11.3` in `conanfile.py`, `items.json`, `buildings.json`, `world_01.json`, `sim/WorldLoader`, `sim/NavGrid` (`RoadCobble`/`RoadDirt`/`Bridge`/`Grass`/`Blocked`), `sim/Picking` (Terrain, Gebäude & Siedler).
   - *Verify:* GTest `medieval_sim_tests` für JSON-Load, A\* (Kopfstein > Erde > Gras, Brücke Pflicht, kein Corner-Cutting) & Ray-Picking.
4. **`V2-04` – `Economy` (5 Ketten, Baustellen, Upgrades, Zufriedenheit) & `Quests`**
   - `sim/Economy`, `sim/SettlementWorld`: Baustellen-Materialbedarf + Baufortschritt, alle 5 Produktionsketten, Wohnhaus-Verbrauch, Brunnen-/Tavernen-/Schmiede-Auren, Upgrades & 4 Meilensteine.
   - *Verify:* GTest für Baustellen-Abschluss, Weizen→Mehl→Brot, Kohle→Werkzeuge, Upgrades und Abriss-Failsafe.
5. **`V2-05` – `Logistics`-FSM (4 Transport-Props + Bauhammer), `VillagerAnim` & Dorftiere**
   - `sim/Logistics` (Prioritäten + Reservierung), `render/VillagerAnim` (4 Siedler-Rollen, `socket_carry` mit `crate_goods`/`wheelbarrow`/`flour_sack`/`log_bundle`, `socket_hand_r` mit `hammer_tool`), `CraneArm`/`SailWheel`/`WaterWheel`, Feld-Reife-Skalierung, `chicken`/`sheep` Ambient-AI & Bau-Bounce.
   - *Verify:* GTest für Doppelreservierungs-Schutz + laufende spezialisierte Siedler, Tiere & drehende Kräne/Räder im Fenster.
6. **`V2-06` – GPU-instanzierte Flora (`FloraSystem`) mit Rodung, Partikeln & Laternenlichtern**
   - `render/FloraSystem` (`grass_billboard_clump`, `flower_billboard_clump`, Bäume, Büsche, `rock_01`, `rock_cluster`, `iron_vein`, `hedge_row`, temporäre `tree_stump` bei Rodung), `SmokeAnchor`-Rauch, Baustellen-Staub (`particle_dust.png`), Regen-Pfützen & `lantern_post`-`PunctualLight`s.
   - *Verify:* `F3`-Budget (`<= 160` Draw Calls, `<= 380.000` Tris, `60 FPS` im voll ausgestatteten Dorf).
7. **`V2-07` – Interaktive Werkzeuge (`AppendLineSegment`), Straßen-/Zaun-Ziehen & Siedler-Follow**
   - `AppendLineSegment` in `AabbRenderer`/`PipelineManager`, Live-A\*-Straßenvorschau (Erde & Kopfstein), ziehbare Zäune/Steinmauern, Kontext-Bau-Regeln, Abriss `[X]`, 3D-Versorgungslinien, Siedler-Pfad & Kamera-Follow.
   - *Verify:* Alle Bau-, Upgrade-, Zieh-, Abriss- und Inspektionsmodi interaktiv verifiziert.
8. **`V2-08` – Komplettes `UiContext`-HUD (4-Tab-Dock, Welt-Warn-Badges, Quests, Foto-Modus)**
   - `render/GameHud`: 11 Ressourcen, Rollen-Pop, Zufriedenheit, 4-Tab-Bau-Dock, Kontext-Inspektor, bis zu 6 projizierte Welt-Warn-Badges, `F3`-Sparkline, `[H]` Foto-Modus.
   - *Verify:* `hudUi_.WantsMouse()` verhindert Durchklicken; alle 18+ platzierbaren Typen sauber bedienbar.
9. **`V2-09` – Save/Load (`world_save.json`) & 3D Spatial Audio (`AudioAdapter`)**
   - `SettlementWorld::SerializeJson` / `DeserializeJson` (`F5`/`F9`/HUD), `render/AudioAdapter` (`10` `.wav`-SFX via `bgl::audio::SoundEngine`).
   - *Verify:* GTest Round-Trip für Save/Load + hörbares 3D-Panning.
10. **`V2-10` – SPIR-V-Sync (falls `naga-wasm`), Sanitizer & Gesamt-Audit**
    - `check_layering.py`, `check_shader_sync.py`, `ctest`, `sanitizers` Preset, Headless-Smoke-Tests (`--backend webgpu` & `--backend vulkan --validation`), Budget-Audit.

---

## 6. Empfohlenes Modell & Effort für v0.2 (`52` Assets + komplettes Gameplay)

- **Geschätzter Umfang:** **~4 – 5 Tage** (`V2-01` bis `V2-10`; `V2-02` lässt sich sauber in 3–4 kleine Generator-Sub-Schritte teilen).
- **Empfehlung:**
  - **Code-Pakete (`V2-01`, `V2-03`–`V2-09`):** **Gemini Hydrogen (`Medium` bei klaren Daten-/UI-Schritten, `High` bei `V2-04`, `V2-05`, `V2-07`, `V2-08`)** oder **`Orchestrator (Neon)`**, wenn mehrere Pakete am Stück durchlaufen sollen.
  - **Asset-Generatoren (`V2-02`):** **Gemini Hydrogen (`Low`)** oder **Gemini Helium (`Low`)** – hier gibt es viele strukturierte `bpy`/`medieval_kit.py`-Skripte, die schnell und günstig generiert & per `validate_glb.mjs` verifiziert werden können.
