# 12 – Prototyp v0.3 („Lebendige Optik, überarbeitete NPCs & High-FPS LOD/Quadtree“)

> **Navigation:** [← 10 – Prototyp v0.2 (`0.2`)](./10_prototyp_v02_interaktive_siedlung.md) · [11 – Landschafts-Konzept](./11_landschafts_konzept.md) · [Master-Übersicht](../Plan.md) · [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md) · [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md)

Dieser Plan definiert **Prototyp v0.3** auf Basis des aktuellen Stands (`0.2` + Natur-/Performance-Hotfix). Ziel ist der sichtbare Sprung hin zur Render-Qualität der Konzeptbilder in [`game/pics/`](../game/pics/) (`image.png`, `image copy.png`, `image copy 2.png`) bei stabil **60+ FPS** auch mit **30–50 aktiven NPCs** und dichter Tal-Vegetation:

1. **Grafik & Atmosphäre näher an `game/pics/`**: Scharfe kamera-fokussierte Schatten, `512×512` Splatmap ohne `1 m`-Wegtreppchen, Gebäude-/Baum-Kontakt-AO, warmer Tal-Nebel, Foliage-Subsurface-Wrap-Shading, Regenpfützen & Regenfäden, Wasserrad-Gischt.
2. **Dichte Natur auf hohem Level (`Flüsse · Steine · Wälder`)**: Mäandernder Hauptbach + NW-Zufluss mit transparenter Grund-Refraktion & Brücken-/Fels-Schaum; geschichtete Steinbruch-Klippen, bemooste Findlinge & Flusskiesel-Biotope; **3-Schichten-Dichtwald (`260–340` Bäume + `220+` Unterholz + `500+` Bodenflora)** mit ausgefransten Blattkarten-Kronen & Tree-Impostor-LOD3 (`~12 Tris` im Fernwald).
3. **Drastisch verbesserte NPCs**: Neue stilisierte Proportionen, texturierte Gesichter/Kleidung (`villager_atlas.png`), männliche & weibliche Varianten + Handwerker-Rollen (Schürzen, Bärte, Zöpfe, Werkzeuge), **echtes Schubkarren-Schieben am Boden (`WalkPush`)**, **Außen-Arbeitsstationen** (Steinmetz-Werkbänke, Amboss, Holzklotz, Backtisch) mit Funken/Spänen sowie **`pig.glb`** + besseres Tier-Verhalten.
4. **Performance, LOD-Levels & Quadtree**: Separater Static-/Dynamic-Quadtree (kein kompletter `Refit()` pro Frame), gestaffeltes Animation-LOD, echte Mesh-LODs `0..3` + Distanz-Cutoff für Kleindeko, Camera-Focused Shadow Frustum mit Texel-Snapping und CPU/GPU-Telemetry-Budgets.

---

## 1. Ist-Zustand vs. Zielbild (`v0.2` → `v0.3`)

| Bereich | Aktueller Stand (`v0.2` + Hotfix) | **Ziel in Prototyp v0.3** |
|---|---|---|
| **Schatten & Licht** | `ShadowPass` spannt `2048×2048` über volle `256×256 m` `sceneAABB` (`~8 px/m`, weiche Treppchen) | **Camera-Focused Shadow Frustum (`72×72 m` um Fokus mit Texel-Snapping)** → `~28 px/m` gestochen scharfe Schatten an Zäunen, Dächern & NPCs |
| **Terrain & Wege** | `256×256` Splatmap (`1 m/Texel`), keine Boden-Kontakt-AO | **`512×512` Splatmap (`0.5 m/Texel`)** für runde, organische Pfade + **Gebäude-/Baum-Kontakt-AO-Abdunklung** + Uferkiesel & Pfützen-Glanz |
| **Atmosphäre & PBR** | Kein Distanz-Dunst, Standard-Lambert auf Blättern, kein Regen-Gischt/Regenfäden | **Warmer Horizont-/Tal-Dunst** (`terrain.wgsl` + `pbr.wgsl`), **Foliage Wrap/Backlight-Shading**, **Regenfäden (`particle_rain_drop.png`)** + **Mühlrad-Gischt** |
| **Flüsse & Wasser** | 1 flacher Creek-Streifen ohne Grund-Refraktion, `18` Ufer-Reeds | **Hauptbach + NW-Bergzufluss + Mühlenteich (`WaterPass`)**, Kiesel-/Grund-Caustics, Ufer-Nassglanz, Felsen-/Brücken-/Wasserrad-Schaum, **`45+` Reeds & `60+` Flusssteine** |
| **Steine & Felsen** | Wenige vereinzelte `rock_01`/`rock_cluster` | **`cliff_slab`, `mossy_boulder_large`, `river_pebbles_cluster`** als geologische Cluster entlang Steinbruch, Flussbett & Hügelkämmen (mit Farn-/Busch-Biotopen) |
| **Wälder & Bäume** | `~85` Bäume, teils rundliche Kronen-Silhouette | **`260–340` Bäume in Biome-Hainen (3-Schichten-Ökologie)** + **Alpha-Blattkarten-Ringe** + **`220+` Büsche/Farne** + **Tree-Impostor-LOD3** im Fernbereich |
| **NPCs (`villager*.glb`)** | Steife Zylinder-Körper, Kugel-Augen, schwebende `wheelbarrow` in `socket_carry`, starre Schürze | **Neues Mesh & Textur-Atlas (`villager_atlas.png`)**: ausdrucksstarke Gesichter, Haare/Zöpfe/Bärte, weite Röcke/Handwerkerschürzen, **geerdetes Schubkarren-Schieben (`WalkPush`)**, **Außen-Werkbänke** + **`pig.glb`** |
| **Quadtree & LOD** | 1 gemeinsamer `Quadtree` (Frame-`Refit()` bei jedem laufenden NPC), 1 LOD-Stufe pro Sektor ohne Crowd-Throttle | **Dirty-Subtree / Dynamic-Split im `Quadtree`** ($O(\text{dynamic})$), **Camera-Distance-Cutoff für Mikro-Deko**, **Animation-LOD** (`60/30/15/0 Hz` nach Distanz/Frustum), **GPU-Indirect-Culling (`GpuCuller`)** |
| **Performance-Ziel** | `~18–20 ms/Frame` headless (`1280×720`) | **`<= 10–14 ms/Frame` (`60+ FPS` stabil)** auf RADV Renoir iGPU auch mit **35+ NPCs & 300+ Bäumen / 1000+ Flora-Instanzen** |

---

## 2. Grafik & Natur näher an `game/pics/` (`V3-01` bis `V3-04`)

### `V3-01` – Scharfe Camera-Focused Shadows & PBR-Foliage/Atmosphäre (`engine/src/gpu/`)
- **Camera-Focused Shadow Frustum (`ShadowPass.cpp` / `PipelineRender.cpp`):**
  - Statt starrer `scene.sceneAABB` (`256 m`) bekommt `ShadowPass::Render` optional eine `FocusBounds` (`center = cameraTarget`, `radius = 38–42 m`, Texel-grid-aligned in Light-Space zur Vermeidung von Shadow-Edge-Flimmern).
  - Ergebnis: ~3,5× höhere effektive Shadow-Map-Auflösung im Dorf ohne mehr VRAM oder größere Shadow Map (`2048×2048`).
- **Foliage Backlight / Subsurface Wrap (`pbr.wgsl`):**
  - Für Materialien mit `foliage` / Alpha-Cutoff (`baseColor` grün-dominiert oder dediziertes `MaterialFlag` `IsFoliage` in `MaterialUniforms`) weicheres Wrap-Diffuse (`ndotl * 0.65 + 0.35`) plus subtiler warmer Sonnen-Durchschein (`pow(max(dot(-V, L), 0.0), 3.0)`), damit Baumkronen nicht wie graue Körper abschatten, sondern wie in `pics/image copy.png` von innen warm leuchten.
- **Tal-Horizontdunst (`terrain.wgsl` & `pbr.wgsl`):**
  - Subtiler exponentieller Höhen-/Distanz-Nebel ab `48–130 m` (warmes Sonnen-Beige bei Tag, kühles Blau-Grau bei Regen), genau passend zum weichen Wald-Hintergrund in `pics/image.png` & `pics/image copy 2.png`.
- **Sanfter GPU-Wind in `pbr.wgsl` (`weatherParams`):**
  - Leichte Vertex-Schwingung abhängig von Weltraum-Höhe & Position für Baumkronen, Weizenhalme, Farne, Schilf & Gras-Billboards ohne CPU-Kosten.
- **Regen-Plätscher-Ringe & Morgennebel (`water.wgsl`):**
  - Prozedurale Regentropfen-Ringe auf der Bach-/Teichoberfläche bei `WeatherKind::Rain` plus weiche Flussnebel-Schwaden in den Morgenstunden (`05:30–08:30h`).

### `V3-02` – `512×512` Terrain-Splatmap, Kontakt-AO & Regen-Atmosphäre (`game/src/sim/`, `game/src/render/`)
- **Verdoppelte Splatmap-Auflösung (`TerrainWorld::kSplatDim = 512`, `0.5 m/Texel`):**
  - Ermöglicht glatte, natürlich geschwungene Dorfpfade (`RoadDirt` / `RoadCobble`) mit weichem Sand-Saum und runden Plätzen um Bäckerei & Dorfbrunnen statt `1 m`-Pixelkanten.
- **Automatisches Fundament-Planieren & Kies-Saum (`TerrainWorld` + `SettlementWorld`):**
  - Beim Platzieren neuer Gebäude wird das Baugrund-Relief sanft auf Zielhöhe angeglichen und ein schmaler Erd-/Kies-Übergang ins Splatmap gezeichnet, damit keine Hauswand schief im Hang hängt.
- **Boden-Kontakt-AO (`AO`-Modulation im Splatmap / Vertex-Farbe / Decal):**
  - Beim Platzieren von Gebäuden (`SettlementWorld::RebuildNavGrid`) sowie um Bäume und Felsen in `TerrainWorld` eine leichte Kontakt-Abdunklung (`0.72..1.0`) um die Grundfläche prägen (über ein kleines `TerrainAoTex` `512×512 R8` oder gepackt), damit Häuser, Zäune und Büsche geerdet wirken.
- **Regen & Wasserrad-Gischt (`MedievalApp.cpp`, `FloraSystem.cpp`, `terrain.wgsl`):**
  - Bei `WeatherKind::Rain`: aktivierte schräge `particle_rain_drop.png`-Partikel im Kamera-Volumen (`180` aktive Tropfen-Billboards rund um `cameraPos`), glänzende Pfützen-Reflexionen mit Himmelstönung in `terrain.wgsl` sowie leicht feucht-glänzender `pbr.wgsl`-Wetness.
  - Am `WaterWheel` der `watermill` ein dauerhafter Gischt-Partikelemitter (`particle_smoke.png` weißlich/türkis oder neues `particle_splash.png`), passend zu `pics/image.png` rechts unten.

### `V3-03` – Dichte Natur auf hohem Level: Flüsse, Steine & 3-Schichten-Wälder (`game/tools/assets/`, `game/src/`)

#### A. Flüsse, Bachbett & Mühlenteich (`V3-03a`)
- **Erweitertes Gewässer-Netz (`TerrainWorld` + `WaterPass`):**
  - Verbreiterter, organisch mäandernder **Hauptbach (`4.5–6.5 m`)** mit tiefem Bett (`-1.45 m`) + **Mühlenteich (`r = 11 m`)** im SW + schmaler **NW-Gebirgszufluss (`2.5 m`)** vom Steinbruch-Hang über Steinstufen in den Hauptbach.
- **Hochwertiger Wasser- & Ufershader (`water.wgsl`, `terrain.wgsl`):**
  - **Grund-Transparenz & Kiesel-Durchblick:** Durch Tiefen-Blending & prozedurale Unterwasser-Caustics schimmern Flusskiesel und sandiges Bachbett klar durch das flache Uferwasser (`pics/image.png` rechts unten).
  - **Dynamischer Schaum & Gischt:** Weißer Strudel-Schaum rund um eingetauchte Flussfelsen, Brückenpfosten und das drehende `WaterWheel` (kombiniert mit Weißwasser-Partikeln).
  - **Dichter Ufersaum:** Nasser glänzender Kies-/Sandsaum in `terrain.wgsl` (`y = -0.95..-0.30 m`), gesäumt von **`45+` `river_reeds.glb`** und **`60+` Flusssteinen**.

#### B. Steine, Klippen & Fels-Biotope (`V3-03b`)
- **Erweiterte Stein-Bibliothek (`gen_nature_extra.py` + `rock_granite.png` Normal-/Detailtextur):**
  - **`cliff_slab.glb`** *(neu)*: Geschichtete Steilwand-Felsplatte (`4.5×3.0×3.2 m`) für NW-Steinbruch-Terrassen & Wasserfall-Kante.
  - **`mossy_boulder_large.glb`** *(neu)*: Großer verwitterter Granit-Findling (`2.8×2.4×1.7 m`) mit dicker Mooshaube (wie rechts/unten in `pics/image copy 2.png`).
  - **`river_pebbles_cluster.glb`** *(neu)*: Abgerundete, feucht-glänzende Flusskiesel-Gruppen für Furten, Bachbiegungen & Teichrand.
- **Gezielte geologische Platzierung (`FloraSystem` + `world_01.json`):**
  - **Steinbruch-Kante (NW):** Lückenlose Stufen aus `cliff_slab` + `rock_cluster` + `iron_vein` mit Holzgerüst-Leitern.
  - **Flussufer & Bachmitte:** `river_pebbles_cluster` + `rock_01` an Biegungen und unter Brücken.
  - **Mikro-Biotope im Tal:** Jeder größere Findling (`mossy_boulder_large`) im Wald/Wiesenrand bekommt automatisch `2–3` angeschmiegte `forest_fern`, `berry_bush` und `grass_billboard_clump`.

#### C. Dichte Wälder, ausgefranste Baumkronen & Dorf-Deko (`V3-03c`)
- **Alpha-Blattkarten-Ringe auf Baumkronen (`foliage_leaf_card.png` + `gen_plants.py`):**
  - Jeder Laubbaum (`oak_tree`, **`oak_tree_tall.glb`** *(neu)*, `apple_tree`, `birch_tree`) behält seine texturierten Volumen-Puffs als Kern (`~1.000 Tris`) und bekommt zusätzlich **18–26 gekreuzte Alpha-Blattbüschel-Karten** an der äußeren Kronenhülle (`alphaMode=MASK`, Up-Normals). Dadurch bricht die Silhouette in echte Einzelblätter auf (`~1.500–2.200 Tris` gesamt).
- **3-Schichten-Dichtwald (`260–340` Bäume + `220+` Unterholz + `500+` Bodenflora):**
  - **Biome-Clustering statt Uniform-Zufall (`FloraSystem::PopulateValley`):** 2D-Noise teilt das Tal in charaktervolle Waldzonen (*Nadelwald-Hang* mit dichten `pine_tree`-Gruppen, *Eichen-Mischforst*, *Birken-Bachauen*, *Obstgarten-Lichtung* am Dorf).
  - **Schicht 1 (Kronen):** `260–340` Bäume mit leichter Skalen- (`0.82..1.35`) & Neigungs-Variation (`±4°`).
  - **Schicht 2 (Unterholz):** `220+` `berry_bush`, `forest_fern`, `tree_stump`, `hedge_row` zwischen Stämmen & Lichtungsrändern.
  - **Schicht 3 (Bodendecker):** `500+` kompakte `grass_billboard_clump`, `flower_billboard_clump` und `wildflower_cluster` gezielt um Baumwurzeln, Felsen, Zäune und Bachufer.
- **Zusätzliche Diorama-Deko (`gen_props.py`):** **`hay_bale.glb`**, **`laundry_line.glb`**, **`flower_bed_box.glb`**.

---

## 3. Drastische NPC-Verbesserung (`V3-04` bis `V3-06`)

### `V3-04` – Neues NPC-Mesh, Gesicht/Kleidungs-Textur & Vielfalt (`gen_villager.py`, `gen_villager_roles.py`)
Die bisherigen Zylinder-Puppen werden komplett durch einen überarbeiteten, texturierten **Stylized-Dorfbewohner-Generator** ersetzt:
1. **Charakter-Texturatlas (`villager_atlas.png`, `512×512`):**
   - **Gesichts-Bereich**: Warme Hautschattierung, sanfte Wangenröte, echte gezeichnete Augen mit Iris & Lichtpunkt, freundliche Augenbrauen, leichter Bartansatz je Rolle (keine schwarzen Murmel-Kugeln als Augen!).
   - **Kleidungs-Bereich**: Grobe Leinen-/Wollwebstruktur, gefaltete Schürzenschatten, gestickte Borten, Ledernähte an Gürtel & Stiefeln, Mehlspuren (Bäcker) und Rußspuren (Schmied/Köhler).
2. **Organischere Proportionen & Silhouetten (ohne Gelenk-Lücken):**
   - Überlappende Gelenk-Kapseln (`sphere-capped` Ärmel & Beine mit sauberen Gewichtungs-Übergängen `0.7 / 0.3` zwischen `upper_arm`↔`forearm`, `thigh`↔`shin`, `spine`↔`chest`) statt getrennter harter Zylinder.
   - Stilisierte Diorama-Proportionen (leicht größerer ausdrucksstarker Kopf, breitere Schultern/Hüften, sauberer Halskragen/Tuch).
3. **6 eigenständige Charakter-Varianten (`game/assets/models/charaktere/`):**
   - **`villager.glb`** (Bürger/Träger mit Kappe/Weste)
   - **`villager_woman.glb`** (Dorfbewohnerin mit weitem Rock, Schürze, Kopftuch/Zopf – wie in `image.png` & `image copy.png` mit Brotkorb!)
   - **`villager_builder.glb`** (Handwerker/Steinmetz mit Leder-Trägerschürze, Schnurrbart, Kappe)
   - **`villager_baker.glb`** (Bäcker/Müller mit weißem Wams, Bäckermütze, mehlbestäubter Schürze)
   - **`villager_farmer.glb`** (Bauer mit breitem Strohhut, grünem Wams, umgehängtem Leinenbeutel)
   - **`pig.glb`** *(neu)* neben `chicken.glb` & `sheep.glb` (für Gehege bei den Gehöften wie in `image.png` links).

### `V3-05` – Geerdetes Schubkarren-Schieben (`WalkPush`), Werkzeuge & Außen-Arbeitsstationen
- **Neuer Animations-Clip `WalkPush`:**
  - Vorgebeugter Oberkörper (`spine/chest` +12°), beide Arme nach vorn-unten gestreckt auf Griffhöhe (`0.68 m`), Beine mit kräftigerem Schubschritt.
  - **`wheelbarrow.glb` wird auf Bodenhöhe (`y = 0.0`, vor den Beinen `z = +0.62 m`)** an `root` statt `socket_carry` positioniert – inklusive drehendem Rad (`wheel_rot += speed * dt / r`)! Nie wieder schwebende Schubkarren!
- **Rollen-Werkzeuge & Korbschalen:**
  - Bäckerin trägt **`bread_basket.glb`** beidhändig vor der Brust (`WalkCarry`), Holzfäller schwingt **`axe_tool.glb`**, Bauer arbeitet mit **`scythe_tool.glb`** am Weizenfeld, Steinmetz nutzt **`hammer_tool.glb`** + **`chisel_tool.glb`**.
- **Sichtbare Außen-Arbeitsstationen (`BuildingEntity::workSlots`):**
  - `stonemason`, `blacksmith`, `bakery`, `woodcutter_shed`, `wheat_field` definieren je `1–2` lokale `WorkStation`-Offsets im Freien (z. B. Steinblock-Werkbank, Amboss, Backtisch, Hackklotz).
  - Zugewiesene NPCs stehen während `BuildingPhase::Active` sichtbar dort, führen `Work` aus und triggern zyklisch Steinstaub- / Funken- / Holzspan-Partikel + 3D-Audio (`stonemason_hammer.wav`, `blacksmith_anvil.wav`).
- **Dorf-Wuselfaktor, sichtbare Warenstapel & Tagesrhythmus:**
  - **Sichtbare Eingangs-Warenstapel (`BuildingEntity` Stockpile-Slots):** Je nach lokalem Lagerbestand (`logs`, `flour`, `bread`, `raw_stone`, `cut_stone`) erscheinen kleine Prop-Stapel direkt vor dem jeweiligen Gebäude (`log_bundle`, `flour_sack`, `crate_goods`), sodass Vorräte auch ohne HUD erkennbar sind.
  - **Tagesrhythmus (`timeOfDay`):** Tagsüber arbeiten NPCs an ihren `WorkSlots`; abends (`> 18:00h`) wechseln sie Richtung `tavern`, `village_well` oder heim in `cottage_*` (mit leuchtenden Laternen), und Idle-NPCs halten kurzen Plausch am `notice_board` / `market_stall`.
  - Bei `WeatherKind::Rain` spawnen wandernde Träger wahlweise mit dunkler Regen-Kapuze oder Schirm (`umbrella_prop.glb`, wie in `image.png` rechts!).

---

## 4. Performance, LOD-Levels & Quadtree-Architektur (`V3-06` bis `V3-09`)

### `V3-06` – Static/Dynamic-Split im `Quadtree` (`engine/src/scene/Quadtree.hpp/.cpp`)
- **Problem in v0.2:** `EngineCore::UpdateSimulation` ruft `quadtree_->Refit()` bei jeder Änderung von `activeScene_->transformVersion_` auf — und durch laufende NPCs ändert sich das **jeden Frame** für die gesamte Szene!
- **Lösung:**
  - `SceneNode::isDynamic` Flag (Gebäude, Props, 149+ Flora-Sektoren = `static`; nur Villager, Tiere, Baustellen-Bounce, Wind-/Wasserräder = `dynamic`).
  - `Quadtree` verwaltet einen **statischen Baum** (nur bei Bau/Abriss/Rodung neu gebaut) plus eine **flache Dynamic-Item-Liste / separaten Fast-Update-Zweig**, sodass `UpdateDynamicBounds()` nur die ~20–50 dynamischen Nodes prüft ($< 0.03\text{ ms/Frame}$ statt Vollbaum-Refit).

### `V3-07` – Mehrstufige Mesh-LODs `0..3`, Tree-Impostors, Crowd-Animation-LOD & Distance-Cutoff
1. **4-stufige Baum-/Fels-LODs inkl. Impostor-LOD3 (`SceneMeshOps.cpp` & `gen_plants.py`):**
   - `LOD 0` (`< 24 m`): Vollmodell inkl. Alpha-Blattkarten (`~1.5k–2.2k` Tris).
   - `LOD 1` (`24–48 m`): Volumenkern ohne feine Zweig-/Karten-Details (`~650–950` Tris).
   - `LOD 2` (`48–85 m`): Stark dezimierte Kronen-Silhouette (`~220–350` Tris).
   - `LOD 3` (`> 85 m`): **2-Kreuz-Karten-Tree-Impostor (`12–24 Tris` pro Baum)** für ferne Waldkämme → `300` Hintergrundbäume brauchen zusammen nur `~4.000–6.000` Dreiecke!
2. **Saubere Character- & Gebäude-LODs (`SceneMeshOps.cpp` & `PipelineRender.cpp`):**
   - `GenerateLODs()` auch für geskinnte Charakter-Meshes sauber aktivieren/verifizieren (Index-Decimation bei geteilten Vertex-/Joint-Buffers → `villager*.glb` fällt von `~3.8k` Tris auf `2.0k` (`LOD1`), `1.1k` (`LOD2`), `550` (`LOD3`)!).
   - **Per-Material/Node Distance-Cutoff im `Quadtree` (`maxRenderDistance`):**
     - `grass_billboard_clump`, `flower_billboard_clump`, `forest_fern`, `wildflower_cluster`, `river_pebbles_cluster` erhalten `maxRenderDistance = 52 m` (mit sanftem Scale-/Alpha-Dither-Fade `42..52 m`), sodass am Talrand keine Sub-Pixel-Büschel gezeichnet werden müssen.
3. **Animation-LOD & Frustum-Skip für NPCs (`VillagerAnim.cpp`):**
   - Kamera-Frustum-Check pro NPC-`SceneNode` vor `EvaluateClipOnClonedNodes()`:
     - **Außerhalb Frustum:** Bone-Clip-Evaluation & `UpdateTransforms` komplett überspringen (nur `root->translation/rotation` aktualisieren).
     - **Im Frustum `< 25 m`:** Volle Framerate (`60 Hz`).
     - **Im Frustum `25–48 m`:** Update jeden 2. Frame (gestaffelt per `entityId & 1`).
     - **Im Frustum `> 48 m`:** Update jeden 4. Frame (`entityId & 3`).

### `V3-08` – Compute `GpuCuller` (`16×16 m` Dorf- / `24×24 m` Wald-Sektoren) & Shadow-LOD
- **Feineres Spatial-Grid für dichte Bestände:** Dorfnähe & Flussufer in `16×16 m`-Sektoren, Außenwald in `24×24 m`-Sektoren unterteilen.
- Aktivierung und Verdrahtung des bereits existierenden `GpuCuller` (`gpu_cull.wgsl`) für statische instanziierte Flora-Sektoren (`>= 1000` Gesamtinstanzen über `DrawIndexedIndirect`), inklusive Unit-Test und Benchmark-Vergleich gegen CPU-Frustum-Culling.
- **Shadow-LOD-Auswahl (`ShadowPass.cpp`):** Distante Bäume/Felsen (`> 35 m` vom Fokus) zeichnen automatisch `LOD 2` (`30%` Tris) statt `LOD 1` in die Shadow Map; kleine Deko-Billboards & Kiesel (`grass_billboard_clump`, `flower_billboard_clump`, `forest_fern`, `river_pebbles_cluster`) werfen **keinen** Shadow-Pass-Drawcall (`castsShadow = false`).

### `V3-09` – Live-Telemetry im F3-HUD, `--screenshot`-Flag & Benchmark-Verifikation (`GameHud.cpp`, `MedievalApp.cpp`, `main.cpp`)
- Erweiterung des `[F3]`-Telemetrie-Panels um:
  - `Frame ms (CPU / Total)` + `FPS` Sparkline
  - `Draws / Visible Prims / Rendered Tris`
  - **`LOD0 / LOD1 / LOD2 / LOD3`-Verteilung** (`pipelineManager_.GetLodCounts()`)
  - **`Culled (Frustum / Hi-Z)`** Zähler + `Active Villagers / Animals`
- **`--screenshot <pfad.png>` CLI-Flag** (analog `asset_inspector`): rendert N Frames headless und speichert das Final-Swapchain-Bild als PNG zum direkten Pixel-Vergleich mit `game/pics/`.
- Automatisierter Headless-Benchmark (`--headless --frames 120 --benchmark`) zur Reproduzierbarkeit aller Performance-Ziele.

---

## 5. Umsetzungs-Reihenfolge & Abhängigkeiten

```text
V3-01 (Camera-Focused Shadows + Foliage/Nebel Shader) ──▶ V3-02 (512er Splatmap, Kontakt-AO, Regen/Gischt)
                                                               │
V3-03 (Blattkarten-Bäume + Steinbruch/Deko) ───────────────────┼──▶ V3-07 / V3-08 (LOD 0..3, Distance-Cutoff, Shadow-Flags, GpuCuller)
                                                               │
V3-04 (Neue NPC-Meshes + villager_atlas.png + pig) ──▶ V3-05 (WalkPush-Schubkarre + WorkSlots) ──▶ V3-06 (Static/Dynamic Quadtree + Anim-LOD)
                                                                                                           │
                                                                                                           ▼
                                                                                                    V3-09 (F3-Telemetry + Benchmark + Cleanup)
```

---

## 6. Abnahmekriterien & Verifikation für v0.3
1. **Asset-Pipeline:** Alle Blender-Generatoren (`gen_textures.py`, `gen_plants.py`, `gen_billboards.py`, `gen_villager.py`, `gen_villager_roles.py`, `gen_animals.py`, `gen_props.py`, `gen_nature_extra.py`) laufen fehlerfrei durch; `node game/tools/validate_glb.mjs game/assets/models/*/*.glb` meldet **`0` Errors**.
2. **Engine-Qualität:** `check_layering.py`, `check_shader_sync.py` und `clang-format --dry-run -Werror` bestehen ohne Verstöße; `ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest` erreicht **100% Pass** inkl. neuer `Quadtree`-Dynamic- & `ShadowFocus`-Unit-Tests.
3. **Visuelle & Performance-Abnahme (`./build/Release/medieval_game`):**
   - Scharfe Schatten im Dorf, weiche geschwungene `0.5 m`-Wege mit Kontakt-AO, klarer mäandernder Bach mit Kieseln & NW-Zufluss, dichte Fels-/Steinbruch-Biotope, `260–340` Bäume mit ausgefransten Blattkarten-Kronen, Regenpfützen & Regenfäden, Mühlrad-Gischt.
   - Schubkarren rollen geerdet vor den Siedlern (`WalkPush`), neue texturierte NPCs inkl. `villager_woman` & `pig` arbeiten sichtbar an Außen-Werkbänken.
   - Headless-60/120-Frame-Benchmark liegt bei **`<= 14 ms/Frame` (`>= 60 FPS`)** trotz `300+` Bäumen, `1000+` Flora-Instanzen und `30+` NPCs; im `[F3]`-Overlay ist eine aktive `LOD0/LOD1/LOD2/LOD3`-Verteilung sichtbar.
