# High-Poly Asset-Katalog & Produktionsstatus (`assets.md`)

> **Navigation:** [Master-Übersicht](../Plan.md) · [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md) · [Detail-Baupläne (`asset_beschreibung.md`)](./asset_beschreibung.md) · [09 – Erster Prototyp](./09_erster_prototyp.md) · [Game-Ordner](../game/README.md)  
> **Speicherort aller `.glb`:** `game/assets/models/` · **Generator-Skripte:** `game/tools/assets/` · **Validator:** `game/tools/validate_glb.mjs`

Dieses Dokument listet alle **bereits erzeugten, validierten High-Poly-Assets** sowie die noch ausstehenden Ziel-Assets aus [`game/pics/`](../game/pics/).

---

## 1. High-Poly Qualitätsstandard

- **Geometrie:** Abgeschrägte Fachwerkbalken (`bevel`), einzeln ausmodellierte Feldstein-Sockel/Mauern, abgeschrägte mehrreihige Dachziegel bzw. gespaltene Holzschindeln, `subdivisions=4` geformte Baumkronen (`1.280` Tris/Cluster) mit glatten Normalen (`smooth=True`), 24-Segment-Stämme/Fässer, 392 einzeln gebogene Weizenhalme mit Ähren, gerippte Kürbisse (`8` Loben, `subdiv=3`), mehrschichtige Kohlköpfe, gefiederte Farnwedel und mehrblättrige Blüten.
- **Validierung:** Alle erzeugten `.glb` Dateien werden mit `node game/tools/validate_glb.mjs game/assets/models/*/*.glb` gegen `NORMAL`, `TEXCOORD_0`, Triangulierung, `min.y ≈ 0`, Rigging-Sockets und Pflicht-Nodes geprüft (`0 errors`).

---

## 2. Bereits erzeugte & validierte High-Poly `.glb` Assets (`18 / 29`, plus `10 / 10` Texturen)

### 2.1 Gebäude (`game/assets/models/gebaeude/`) — 4 High-Poly Gebäude

| Asset | Pfad | Tris | Größe | Materialien | Besondere Nodes & Details | Generator-Skript |
|---|---|---|---|---|---|---|
| **Dorf-Bäckerei** | `gebaeude/bakery.glb` | `28.338` | `2912.7 KB` | `22` | `SmokeAnchor`, Kuppel-Backofen (`subdiv=3`, `mat_oven_embers`), abgeschrägte Dachziegel, gestreifte Markise, 24-Seg.-Fässer, 2 Brotregale, `subdiv=3` Mehlsäcke, Dachgaube | `gen_bakery.py` |
| **Windmühle** | `gebaeude/windmill.glb` | `18.332` | `2022.2 KB` | `15` | **`SailWheel`** (animierbar, 4 Gitterflügel mit Leinenbespannung), achteckiger Steinsockel aus Einzelsteinen, Fachwerkturm, einzelgeschindeltes Kegeldach, Holzschuppen, Säcke | `gen_windmill.py` |
| **Wassermühle / Sägewerk** | `gebaeude/watermill.glb` | `18.028` | `1728.4 KB` | `8` | **`WaterWheel`** (animierbar, 32-Seg.-Radkränze, 16 Schaufeln + Eisenreifen), offene Balken-Sägehalle, Sägebank + Stamm + Sägeblatt, Bretterstapel, Axtklotz, Holzstamm-Pyramiden | `gen_watermill.py` |
| **Steinmetz-Werkstatt** | `gebaeude/stonemason.glb` | `28.362` | `3174.4 KB` | `14` | `SmokeAnchor`, Fachwerk-Werkstatt + abgeschrägtes Ziegeldach + Seiten-Schmiedeesse & Amboss, umlaufende Trockensteinmauer mit Holztor, 3 Werkbänke mit Quadern/Werkzeug, Werkzeugregal, Steinpaletten | `gen_stonemason.py` |

### 2.2 Pflanzen & Felder (`game/assets/models/natur/`) — 11 High-Poly Pflanzen

| Asset | Pfad | Tris | Größe | Materialien | Details | Generator-Skript |
|---|---|---|---|---|---|---|
| **Dorfeiche** | `natur/oak_tree.glb` | `15.120` | `972.1 KB` | `4` | 24-Seg.-Stamm, 6 Wurzelansätze, 6 Hauptäste + Zweige, 11 `subdiv=4` Laubpolster | `gen_plants.py` |
| **Tanne / Fichte** | `natur/pine_tree.glb` | `40.824` | `2253.9 KB` | `3` | Rindenstamm + 5 Wurzeln + 7 Zweig-Etagen mit je 6–12 `subdiv=3` Nadelbüscheln | `gen_plants.py` |
| **Birke** | `natur/birch_tree.glb` | `9.684` | `688.0 KB` | `4` | 20-Seg. weißer Stamm mit dunklen Rindenbändern, 4 Äste, 7 `subdiv=4` Laub-Cluster | `gen_plants.py` |
| **Apfelbaum** | `natur/apple_tree.glb` | `17.052` | `943.7 KB` | `6` | 24-Seg.-Stamm, 4 Wurzeln, 7 `subdiv=4` Kronenpolster, 21 `subdiv=3` Äpfel mit Stielen | `gen_plants.py` |
| **Weizenfeld (4×4 m)** | `natur/wheat_field.glb` | `21.680` | `1654.7 KB` | `5` | Holzzaun-Beet, Ackerfurchen, 392 gebogene Halme (`14×14` Raster) mit vollen goldenen Ähren | `gen_plants.py` |
| **Gemüsebeet (4×4 m)** | `natur/vegetable_patch.glb` | `32.000` | `1384.8 KB` | `7` | Holzzaun-Beet, 8 mehrblättrige `subdiv=3`-Kohlköpfe, 5 gerippte 8-Loben-Kürbisse (`subdiv=3`) mit Stiel | `gen_plants.py` |
| **Beerenstrauch** | `natur/berry_bush.glb` | `21.904` | `1107.1 KB` | `6` | Holzige Äste, 6 `subdiv=4` Laubhügel, 44 `subdiv=3` rote Beeren & weiße Blüten | `gen_plants.py` |
| **Wildblumen-Horst** | `natur/wildflower_cluster.glb` | `13.808` | `716.9 KB` | `6` | 28 Grashalme + 20 7-blättrige `subdiv=2` Blüten (Mohn, Kornblume, Margerite) | `gen_plants.py` |
| **Waldfarn** | `natur/forest_fern.glb` | `20.688` | `1198.6 KB` | `3` | 14 bogenförmig geschwungene Wedel (`8` Segmente) mit gepaarten `subdiv=2` Fiederblättchen | `gen_plants.py` |
| **Ufer-Schilf & Rohrkolben** | `natur/river_reeds.glb` | `5.524` | `334.4 KB` | `4` | 8 `subdiv=3` Flusskiesel, 32 gebogene Schilfhalme (`10` Seg.), 11 `16`-Seg.-Rohrkolben | `gen_plants.py` |
| **Sonnenblumen-Gruppe** | `natur/sunflower_clump.glb` | `18.336` | `824.5 KB` | `4` | 8 hohe `14`-Seg.-Stängel mit `subdiv=3` Blättern & Samenscheiben sowie je 16 `subdiv=2` Blütenblättern | `gen_plants.py` |

### 2.3 Billboard-Gras & -Blumen (`game/assets/models/natur/`) — 2 GPU-Instancing-Billboards

| Asset | Pfad | Tris | Größe | Details | Generator-Skript |
|---|---|---|---|---|---|
| **Gras-Billboard-Büschel** | `natur/grass_billboard_clump.glb` | `36` | `13.4 KB` | 3 gekreuzte, leicht gewölbte Alpha-Clip-Flächen (`billboard_grass_tuft.png`, Double-Sided) für tausendfaches GPU-Instancing | `gen_billboards.py` |
| **Wildblumen-Billboard** | `natur/flower_billboard_clump.glb` | `36` | `13.8 KB` | 3 gekreuzte Alpha-Clip-Flächen (`billboard_wildflower.png`) mit Mohn, Kornblume & Margerite | `gen_billboards.py` |

### 2.4 Charaktere (`game/assets/models/charaktere/`)

| Asset | Pfad | Tris | Größe | Materialien | Rig & Clips | Generator-Skript |
|---|---|---|---|---|---|---|
| **Dorfbewohner** | `charaktere/villager.glb` | `3.716` | `277.9 KB` | `7` | 24-Seg.-Torso, 20-Seg.-Arme/Beine, `subdiv=3` Kopf/Kapuze/Hände, Stiefelsohlen & Bündchen; 21 Bones inkl. `socket_carry`, `socket_hand_l/r`; Clips: `Idle`, `Walk`, `WalkCarry`, `Work` | `gen_villager.py` |

### 2.5 Texturen, Partikel & Effekt-Maps (`game/assets/textures/`) — 10 PNGs

| Datei | Auflösung | Typ | Verwendung | Generator |
|---|---|---|---|---|
| `terrain_grass.png` | `512×512` | Seamless RGB | Wiesen-Layer (`terrain.wgsl` Kanal `R`) | `gen_textures.py` |
| `terrain_dirt.png` | `512×512` | Seamless RGB | Dorfwege & Pfade (Kanal `G`, nass/glänzend bei Regen) | `gen_textures.py` |
| `terrain_cobble.png` | `512×512` | Seamless RGB | Kopfsteinpflaster vor Bäckerei & Steinmetz (Kanal `B`) | `gen_textures.py` |
| `terrain_rock.png` | `512×512` | Seamless RGB | Steinbruch-Felsen & Bachufer (Kanal `A`) | `gen_textures.py` |
| `billboard_grass_tuft.png` | `512×512` | RGBA (Alpha) | Gras-Billboard (`grass_billboard_clump.glb`) | `gen_textures.py` |
| `billboard_wildflower.png` | `512×512` | RGBA (Alpha) | Wildblumen-Billboard (`flower_billboard_clump.glb`) | `gen_textures.py` |
| `particle_smoke.png` | `256×256` | RGBA (Alpha) | Weicher Kamin- & Ofenrauch | `gen_textures.py` |
| `particle_rain_drop.png` | `64×256` | RGBA (Alpha) | Angeschrägter Regen-Streifen | `gen_textures.py` |
| `particle_spark.png` | `128×128` | RGBA (Alpha) | Warme Backofen- & Schmiede-Funken | `gen_textures.py` |
| `selection_ring.png` | `512×512` | RGBA (Alpha) | Leuchtender goldener Gebäude-Auswahlring mit 4 Richtungsmarkern | `gen_textures.py` |

**In-Game-Zielvorschau aus allen echten Assets & Texturen:** [`game/pics/ingame_preview.png`](../game/pics/ingame_preview.png)

---

## 3. Geplante nächste Assets (`34` fehlende `.glb`-Dateien für Prototyp v0.2 → `52` gesamt)

Siehe Detail-Katalog und Pflicht-Nodes in [10 – Prototyp v0.2 (`V2-02`)](./10_prototyp_v02_interaktive_siedlung.md#2-detaillierter-asset-ausbauplan-18-vorhanden--34-neu--52-glb-modelle):

- **Gebäude (`14` Dateien):** `cottage_thatch.glb`, `cottage_tile.glb`, `manor_house.glb`, `woodcutter_shed.glb`, `quarry.glb` (`CraneArm`), `blacksmith.glb` (`SmokeAnchor`), `charcoal_kiln.glb` (`SmokeAnchor`), `warehouse.glb`, `construction_site.glb`, `tavern.glb` (`SmokeAnchor`), `market_stall.glb`, `village_well.glb`, `wooden_bridge.glb`, `stone_bridge.glb`
- **Charaktere & Dorftiere (`5` Dateien):** `villager_builder.glb`, `villager_baker.glb`, `villager_farmer.glb` (gleicher 21-Bone-Rig + `socket_carry`/`socket_hand_r`), `chicken.glb` (`Idle`/`Walk`/`Peck`), `sheep.glb` (`Idle`/`Walk`/`Graze`)
- **Natur & Rohstoffknoten (`5` Dateien):** `rock_01.glb`, `rock_cluster.glb`, `iron_vein.glb`, `tree_stump.glb`, `hedge_row.glb`
- **Props & Dorf-Deko (`10` Dateien):** `crate_goods.glb`, `wheelbarrow.glb`, `flour_sack.glb`, `log_bundle.glb`, `hammer_tool.glb`, `lantern_post.glb`, `fence_segment.glb`, `stone_wall_segment.glb`, `bench_wood.glb`, `notice_board.glb`
- **Zusätzliche Textur & Audio (`V2-02`):** `game/assets/textures/particle_dust.png` (`gen_textures.py`) + `10` Basis-SFX `.wav` (`gen_audio.py`)
