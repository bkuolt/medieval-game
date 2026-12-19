# Asset-Beschreibung & Detail-Katalog (`pics/`-Referenzstil → glTF 2.0)

> **Navigation:** [← 05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md) · [Asset-Status (`assets.md`)](./assets.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [06 – UI & Audio](./06_ui_hud_und_audio.md) · [07 – Arbeitspaket `T12`](./07_implementierungsplan_arbeitspakete.md)

Dieses Dokument ist das **vollständige Bauplan-Handbuch** für die **27 High-Poly-Modelle** des Spiels (**18 Basis-Assets** für den Vertical Slice + **9 Natur-/Deko-/Ausbau-Assets**, ergänzt durch **2 GPU-Instancing-Billboards** in [`assets.md`](./assets.md) → gesamt **29 `.glb`**), exakt abgeleitet aus den Referenz-Renderings in [`pics/`](../game/pics/).  
Jedes Asset ist geometrisch, farblich und materialtechnisch bis ins Detail vorbeschrieben, sodass ein KI-Modell später mit minimalem Aufwand hochdetaillierte, einheitliche `.glb` (glTF 2.0) Dateien per Blender-Python (`bpy`) generieren kann.

---

## 1. Stil-Bibel & Globale Material-Palette

### 1.1 Formsprache („Warmes Stylized Low-Poly Diorama“)
- **Keine scharfen Box-Kanten:** Alle tragenden Holzbalken, Steinblöcke und Dachfirste bekommen einen sichtbaren **Bevel (`0.015 m – 0.03 m`, 1–2 Segmente)**, damit Kanten im WebGPU-Sonnenlicht weich glänzen.
- **Gebaute Tiefe statt flacher Texturen:**
  - Fachwerkbalken stehen **`0.04 m – 0.06 m`** vor der Putzwand hervor.
  - Feldsteinsockel (`0.40 m – 0.55 m` hoch) bestehen aus leicht unterschiedlich tiefen Einzelsteinen.
  - Ziegeldächer bestehen aus abgestuften Ziegelreihen (`Biberschwanz`-Überlappung) mit einzelnen leicht gekippten/farblich variierten Ziegeln.
  - Stroh-/Reetdächer bestehen aus 2–3 weich abgerundeten, geschichteten Strohmatten mit überhängender Traufe und geschnürtem First.
- **Mikro-Storytelling:** Jedes Gebäude bringt seine typischen Requisiten (Fässer, Säcke, Holzstapel, Werkbänke, Blumenkästen, Laternen) direkt im `.glb` mit, damit es sofort lebendig wirkt wie in [`pics/image.png`](../game/pics/image.png).

### 1.2 Verbindliche PBR-Material-Palette (Blender `Principled BSDF` + Baked/Procedural Texturen)

| Material-ID | Verwendung | BaseColor (sRGB Hex) | Roughness | Metallic | Besonderheit / Detail |
|---|---|---|---|---|---|
| `mat_oak_dark` | Fachwerk-Balken, Türen, Dachsparren | `#5A3A22` bis `#6E492D` | `0.78` | `0.0` | Leichte vertikale Holzmaserung, Kanten-Aufhellung |
| `mat_wood_warm` | Bretter, Zäune, Kisten, Karren, Brücken | `#8C6239` bis `#A47649` | `0.74` | `0.0` | Etwas heller als Balken für Kontrast |
| `mat_plaster_cream` | Fachwerk-Gefache (Putzwände) | `#DED2B7` | `0.90` | `0.0` | Subtile Verputz-Noise & leichte Bodennässe unten |
| `mat_stone_cobble` | Sockel, Schornsteine, Brunnen, Mauern | `#7E7B74` / `#918D84` | `0.85` | `0.0` | Jede Stein-Insel leicht unterschiedliche Helligkeit (±8 %) |
| `mat_stone_quarry` | Steinbruch-Felsen, behauene Quader | `#9A9891` | `0.82` | `0.0` | Harte Facetten für gemeißelten Kalkstein |
| `mat_roof_tile` | Terrakotta-Biberschwanzziegel | `#B85A34` / `#C96A3E` / `#9E4728` | `0.68` | `0.0` | Pro Ziegel-Cluster leicht gemischte Töne + Moos `#5E733B` |
| `mat_roof_thatch` | Stroh- / Reetdächer | `#C8A866` / `#B49250` | `0.92` | `0.0` | Warmer Gold-Ocker-Ton, leichte Schattenfurchen |
| `mat_iron_dark` | Türbeschläge, Laternen, Kran-Ketten, Radreifen | `#2B2E33` | `0.42` | `0.88` | Dunkles Schmiedeeisen |
| `mat_window_glow` | Fenster-Glas & Laternen-Scheiben | `#FFB65C` | `0.25` | `0.0` | **Emissive:** `#FFA03A`, Strength `2.2` |
| `mat_oven_embers` | Backofen-Glut (Bäckerei) / Schmiedefeuer | `#FF6A1A` | `0.35` | `0.0` | **Emissive:** `#FF5500`, Strength `3.5` |
| `mat_awning_stripe` | Gestreifte Stoffmarkisen | `#E8DCC2` & `#C88A42` | `0.88` | `0.0` | Abwechselnde Stoffbahnen (`0.22 m` breit) |
| `mat_foliage_green` | Laub-Cluster (Eiche, Apfelbaum, Kohl) | `#4C7A34` / `#5F8E3E` | `0.78` | `0.0` | Saftiges Mittelgrün mit helleren Kronenspitzen |
| `mat_foliage_pine` | Nadelbäume | `#345930` | `0.80` | `0.0` | Tieferes Waldgrün |
| `mat_apple_red` | Äpfel an Bäumen & in Kisten | `#C82E26` | `0.32` | `0.0` | Leicht glänzende Schale |
| `mat_pumpkin_orange` | Kürbisse im Gemüsebeet | `#D96E1E` | `0.55` | `0.0` | Gerippte Kugelform (8–10 Segmente) |
| `mat_wheat_gold` | Weizenhalme & Strohsäcke | `#D6B45A` | `0.85` | `0.0` | Warmes Goldgelb |
| `mat_bread_crust` | Brotlaibe & Brötchen | `#C27D38` | `0.62` | `0.0` | Mit heller Mehlbestäubung oben |

---

## 2. Wiederverwendbarer Kitbashing-Baukasten (`game/tools/templates/medieval_kit.py`)

*(Hinweis zur Achsen-Konvention: Alle Helfer in `medieval_kit.py` konstruieren im nativen Blender-Z-Up-System (`rot_z` = Rotation um die Hochachse); `finalize_and_export()` aus [05 – Asset-Spezifikation (Abschnitt 4)](./05_asset_spezifikation_fuer_ki.md) wandelt per `export_yup=True` automatisch in das Engine-Y-Up-Koordinatensystem mit `-Z` Forward um.)*

Damit jedes KI-Modell beim Generieren eines neuen `.glb` nur noch Baukasten-Aufrufe zusammenstecken muss, stellt `medieval_kit.py` diese exakten Bausteine bereit:

1. `add_stone_plinth(w, d, h=0.45, stone_size=0.35)` – Generiert einen leicht abgeschrägten Sockel aus einzelnen, abgerundeten Feldsteinen.
2. `add_fachwerk_box(w, d, h, floor_y=0.45, bays_x=2, bays_z=2, cross_braces=True)` – Putz-Kernkörper + vorstehende Eckpfosten (`0.18×0.18`), Schwell-/Rähmbalken, Mittelständer und diagonale Streben.
3. `add_gable_roof_tiled(w, d, ridge_h, base_y, overhang=0.45, tile_rows=6)` – Satteldach mit Giebel-Fachwerkdreieck, Dachüberstand, Firstziegeln und versetzten Ziegelreihen (`mat_roof_tile`).
4. `add_gable_roof_thatch(w, d, ridge_h, base_y, overhang=0.55)` – Geschwungenes, dickes Strohdach (`0.38 m` Stärke) mit gekrümmtem Firstbalken-Abschluss (`mat_roof_thatch`).
5. `add_dormer(pos, rot_z, width=1.1, style="arched"|"gable")` – Kleine Dachgaube inkl. Sprossenfenster (`mat_window_glow`).
6. `add_stone_chimney(pos, height=2.2)` – Gemauerter Schornstein (`0.65×0.65 m`) mit breiterem Kranzgesims und dunklem Rauchfang; setzt Empty-Node `SmokeAnchor` exakt auf Oberkante.
7. `add_arched_door(pos, rot_z, w=1.05, h=1.85)` – Rundbogen-Holzrahmen, vertikale Bohlen, 2 Eisenbänder + Ringgriff.
8. `add_glowing_window(pos, rot_z, w=0.85, h=0.85, flower_box=True)` – Rahmen + Holzkreuz + `mat_window_glow` + optionaler Blumenkasten mit kleinen bunten Blüten.
9. `add_striped_awning(pos, rot_z, w=2.2, depth=1.2)` – Schräggestelltes gestreiftes Markisendach auf 2 Holzstützen.
10. `add_barrel(pos, scale=1.0)` / `add_crate(pos, contents="bread"|"apples"|"empty")` / `add_flour_sack(pos, rot_z)` / `add_bread_rack(pos, rot_z)`.
11. `add_fence_run(p1, p2)` / `add_lantern_bracket(pos, rot_z)`.

---

## 3. Detaillierte Baupläne aller 27 Basis- & Deko-Assets

> **Einheitliche Export-Konventionen:**  
> - Ursprung `(0, 0, 0)` = Bodenmitte (`min_y ≈ 0.0`), **1 Unit = 1 Meter**, Blender Front = **`+Y`** (exportiert zu glTF `-Z`).  
> - **Detail-Budgets (High-Poly Stylized, abgeglichen mit [assets.md](./assets.md) & [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md)):** Hero-Gebäude `8.000 – 25.000` Tris, Standard-Häuser `2.000 – 10.000` Tris, Pflanzen/Bäume/Felder `1.500 – 12.000` Tris, Props `200 – 1.500` Tris, Siedler `1.000 – 4.500` Tris. Textur-Baking auf max. **2 Textur-Sets pro Gebäude** (`1024×1024` Albedo + ORM + optional `512×512` Emissive) oder kompakte PBR-Material-Slots!

---

### 3.1 Gebäude (`game/assets/models/gebaeude/`)

#### 1. `bakery.glb` – Dorf-Bäckerei (Hero-Asset aus `pics/image copy.png`)
- **Footprint:** `6.0 × 5.0 m` (inkl. Auslagen `7.4 × 6.2 m`), **Gesamthöhe:** `5.6 m`, **Ziel-Tris:** `9.000 – 12.500`
- **Geometrischer Aufbau (von unten nach oben):**
  1. **Basis:** `add_stone_plinth(5.8, 4.6, h=0.45)` + kleine gepflasterte Steinplatten-Zone vorne (`Y = 0.02`, `X ∈ [-3.2, 3.2]`, `Z ∈ [2.0, 3.6]` in glTF-Orientierung bzw. `-Y` in Blender).
  2. **Hauptkörper:** `add_fachwerk_box(5.6, 4.4, h=2.45, floor_y=0.45, bays_x=3, bays_z=2)`.
  3. **Dach:** `add_gable_roof_tiled(5.6, 4.4, ridge_h=2.5, base_y=2.90, tile_rows=7)` + **1 zentrale Bogen-Dachgaube** an der Frontseite (`add_dormer`) + **gemauerter Schornstein** rechts auf dem Dach (`SmokeAnchor` bei lokal `[1.3, 5.5, -0.5]`).
  4. **Anbau Links (Markise):** `add_striped_awning(w=2.4, depth=1.3)` über 2 Holzfässern und einem Verkaufstisch.
  5. **Anbau Rechts (Kuppel-Backofen & Vordach):**
     - Gemauerter Backofen (`1.7 × 1.8 × 1.9 m`, abgerundetes Backstein-Gewölbe mit offener Halbkreis-Feuerstelle voller glühender Kohlen `mat_oven_embers` und Holzlager-Nische darunter!).
     - Darüber offenes hölzernes Pult-Vordach auf 2 Eckpfosten (`[2.8, 0.0, 1.5]`), darunter kleiner Arbeitstisch mit Mehlsack.
  6. **Front-Auslage (Verkauf):** 2 gestufte Holz-Brotregale und ein Vorratstisch voller geformter Brotlaibe, Baguettes & Brezeln (`mat_bread_crust`), flankiert von 3 prallen Mehlsäcken (`mat_plaster_cream` mit brauner Schnur) und einer Hängelaterne neben der Tür.

#### 2. `windmill.glb` – Windmühle (`pics/image.png` & `image copy.png`)
- **Footprint:** `4.0 × 4.0 m`, **Gesamthöhe (ohne Flügelspitze):** `7.8 m`, **Ziel-Tris:** `5.500 – 8.000`
- **Geometrischer Aufbau:**
  1. **Unterbau:** 8-eckiger (oktagonaler) massiver Feldstein-Sockel (`Radius = 2.0 m`, `Höhe = 2.0 m`, konisch nach oben auf `1.75 m`) mit rundem Steinportal + Holztür (`add_arched_door`).
  2. **Turmkörper:** Verjüngendes Fachwerk-Oktogon (`Höhe = 3.6 m`, Radius `1.70 m → 1.35 m`) mit umlaufenden dunklen Holzringen, 2 kleinen Fenstern (`mat_window_glow`) und vertikalen Bretter- oder Putzfeldern.
  3. **Mühlenhaube:** Spitzes Kegel-/Walmdach (`Höhe = 2.2 m`) aus dunkelbraunen Holzschindeln oder Terrakotta-Ziegeln mit kleiner Stirnöffnung für die Achse.
  4. **Seitenschuppen:** Kleiner Holz-Anbau (`1.6 × 1.8 m`) auf der Rückseite mit gestapelten Holzscheiten und 2 Mehlsäcken.
  5. **Animierter Node `SailWheel`:** Pivot exakt bei `(0, 5.45, -1.55)` (zeigt entlang `-Z` vorne raus): zentrale Nabe (`r=0.28`), 2 gekreuzte `6.8 m`-Holzholme (`0.14×0.14 m`) mit je einem **`2.6 × 0.85 m` Gitterrahmen** bespannt mit leicht durchhängendem Leinen-Segel (`#E6DEC8`).

#### 3. `watermill.glb` – Wassermühle / Sägewerk (`pics/image.png` rechts)
- **Footprint:** `6.0 × 5.0 m`, **Gesamthöhe:** `4.6 m`, **Ziel-Tris:** `5.500 – 8.500`
- **Geometrischer Aufbau:**
  1. **Steinfundament (Bachseite):** `1.2 m` breite Ufermauer aus Feldsteinen (`Höhe = 1.4 m`), durch die ein Wassergerinne führt.
  2. **Offene Sägehalle:** `5.0 × 4.2 m` Holzpfosten-Konstruktion (ohne geschlossene Putzwände!) mit schwerem Fachwerk-Dachstuhl und leicht unregelmäßig gedecktem Holzschindel-Satteldach (`mat_wood_warm`).
  3. **Innenleben:** Lange Sägebank mit eingespanntem Holzstamm, Sägeblatt, Axt im Hackklotz und gestapelten Brettern.
  4. **Außen-Props:** Links und rechts je ein Pyramiden-Stapel aus `5–6` geschälten Baumstämmen (`Radius = 0.18 m`, `Länge = 2.4 m`) mit Rindenenden.
  5. **Animierter Node `WaterWheel`:** Pivot an der Uferseite (`X = -2.2, Y = 1.05, Z = 0.0`): großes Holz-Wasserrad (`Radius = 1.45 m`, `Breite = 0.55 m`) mit Speichenkreuz und **12 umlaufenden Schaufelbrettern**.

#### 4. `quarry.glb` – Steinbruch-Anlage (`pics/image copy 2.png` links)
- **Footprint:** `8.0 × 8.0 m`, **Gesamthöhe:** `6.2 m`, **Ziel-Tris:** `7.000 – 11.000`
- **Geometrischer Aufbau:**
  1. **Felsstufen-Hintergrund:** 2-stufig abgetreppte kantige Kalkstein-Abbauwand (`mat_stone_quarry`, `Höhe = 4.2 m`) als offene Rückseite.
  2. **Holzgerüste & Leitern:** Zwei verbundene Baugerüst-Plattformen aus Rundhölzern (`Radius = 0.08 m`) mit Bohlenbelag, Querstreben und **2 schräg angelehnten Sprossenleitern**.
  3. **Zwei Holzkräne (`CraneArm_L`, `CraneArm_R`):** Drehbarer Holz-Galgenkran auf schwerem Holzsockel mit Seilwinde (`mat_wood_warm`), Diagonalstrebe, gespanntem Seil (`mat_iron_dark`) und **schwebender Holzkiste voller Steinbrocken**.
  4. **Boden-Props:** Abgeschlagene Quaderblöcke, Schubkarre mit Steinen, Spitzhacke und Vorschlaghammer.

#### 5. `stonemason.glb` – Steinmetz-Werkstatt (`pics/image copy 2.png` Mitte)
- **Footprint:** `8.0 × 7.0 m`, **Gesamthöhe:** `4.8 m`, **Ziel-Tris:** `8.000 – 12.000`
- **Geometrischer Aufbau:**
  1. **Hauptgebäude (Hinten):** `5.4 × 3.8 m` Fachwerk-Werkstatt mit Ziegeldach (`mat_roof_tile`), Schornstein (`SmokeAnchor`), kleinem Seitenvordach mit kleiner Schmiedeesse (`mat_oven_embers` zum Werkzeug-Schärfen) und aufgehängten Werkzeugen an der Außenwand.
  2. **Eingefriedeter Werkhof (Vorne):** Umlaufende, `0.95 m` hohe Trocken-Steinmauer (`mat_stone_cobble`) mit hölzernem Doppeltor vorne.
  3. **Werkhof-Einrichtung:**
     - **3 stabile Holz-Werkbänke** mit halbfertigen behauenen Steinquadern und Hämmern/Meißeln.
     - **1 hohes Werkzeugregal** an der linken Mauer mit Kellen, Eimern und Winkelmaßen.
     - **Gestapelte Quaderblöcke** (`0.55 × 0.45 × 0.45 m`) auf Holzpaletten und 2 Holzkisten mit Kleinwerkzeug.

#### 6. `cottage_thatch.glb` – Strohdach-Wohnhaus (`pics/image.png`)
- **Footprint:** `5.0 × 4.0 m`, **Gesamthöhe:** `4.9 m`, **Ziel-Tris:** `4.500 – 6.500`
- **Aufbau:** `add_stone_plinth(4.6, 3.6)` → `add_fachwerk_box(4.5, 3.5, 2.2)` → `add_gable_roof_thatch(4.5, 3.5, 2.3)` + Bogen-Gaube + Steinkamin (`SmokeAnchor`) + angebauter kleiner Holzschuppen seitlich (`1.4×1.6 m`) für Brennholz + `add_arched_door` + `2× add_glowing_window(flower_box=True)` + Laterne + 1 Fass.

#### 7. `cottage_tile.glb` – Ziegeldach-Wohnhaus (`pics/image copy.png` & `image copy 2.png`)
- **Footprint:** `5.0 × 4.0 m`, **Gesamthöhe:** `5.1 m`, **Ziel-Tris:** `5.000 – 7.500`
- **Aufbau:** Wie `cottage_thatch`, aber mit gestuftem `add_gable_roof_tiled`, kleiner Steintreppe vor der Tür, Holzkiste & 2 Fässern an der Seitenwand, optional kleiner hölzerner Eingangsvordach-Konstruktion.

#### 8. `village_well.glb` – Dorfbrunnen (`pics/image copy 2.png`)
- **Footprint:** `2.0 × 2.0 m`, **Gesamthöhe:** `2.9 m`, **Ziel-Tris:** `1.800 – 3.000`
- **Aufbau:** Kreisrunder Ring aus 16 Feldsteinen (`r_outer = 0.85 m, h = 0.78 m`), dunkle Wasserfläche im Inneren, 2 gedrechselte Holzpfosten (`h = 2.1 m`), kleines Satteldach mit Ziegeln, querliegende Holzwelle mit Eisenkurbel, umwickeltes Seil und hängender Holzeimer.

#### 9. `wooden_bridge.glb` – Holzbrücke über den Bach (`pics/image.png`)
- **Footprint:** `6.0 × 2.4 m`, **Gesamthöhe:** `1.35 m`, **Ziel-Tris:** `1.400 – 2.200`
- **Aufbau:** 2 leicht gebogene Längsträger (`Länge = 6.0 m`, Scheitelhöhe `+0.35 m`), 22 einzelne leicht abgefaste Querbohlen mit `0.02 m` Spalt, 8 stabile Geländerpfosten (`h = 0.95 m`) mit oberem Handlauf und unterer Querlatte.

#### 10. `woodcutter_shed.glb` – Holzfäller-Schuppen (`pics/image copy.png` rechts)
- **Footprint:** `4.0 × 4.0 m`, **Gesamthöhe:** `3.3 m`, **Ziel-Tris:** `2.800 – 4.200`
- **Aufbau:** Offener Fachwerk-Unterstand mit Pult-/Satteldach aus Holzschindeln oder Stroh, sauber aufgeschichtetes Brennholz unter dem Dach, Hackklotz (`r = 0.28 m, h = 0.55 m`) mit steckender Axt davor, 3 lange Baumstämme seitlich am Boden.

---

### 3.2 Natur, Felder & Props (`game/assets/models/natur/` & `props/`)

11. **`wheat_field.glb` (`4.0 × 4.0 m`, `~1.800` Tris):** Niedrige Holzzaun-Umrandung, leicht gewellte dunkle Ackerfurchen (`#5C4328`), ca. `120–160` gebündelte goldene Weizenbüschel mit leicht geneigten Ährenköpfen (Root bei `Y = 0` für Reife-Skalierung!).
12. **`vegetable_patch.glb` (`4.0 × 4.0 m`, `~2.200` Tris):** Holzzaun-Beet mit 2 Reihen kugeliger geschichteter Kohlköpfe (`#4F8C3A`), 5–6 gerippte orangefarbene Kürbisse mit Stiel und Karotten-Reihen.
13. **`apple_tree.glb` (`h = 5.2 m`, `~1.600` Tris):** Knorriger verzweigter Stamm (`#5E4229`) mit 4 Wurzelansätzen, 6 leicht abgeflachten Ico-Sphere-Laubwolken (`subdivisions=2` mit Vertex-Jaggedness) und `18–24` leuchtend roten Äpfeln (`mat_apple_red`).
14. **`oak_tree.glb` (`h = 6.5 m`, `~1.500` Tris):** Breite stattliche Dorf-Eiche mit dickem Stamm und 8 geschichteten Laub-Clustern.
15. **`pine_tree.glb` (`h = 6.8 m`, `~1.100` Tris):** 5 übereinander gestapelte, leicht asymmetrische gezackte Nadel-Kegel (`mat_foliage_pine`).
16. **`birch_tree.glb` (`h = 5.8 m`, `~1.200` Tris):** Schlanker weißer Stamm (`#E2DFD5`) mit dunklen Querstreifen und luftigen hellgrünen Laub-Clustern.
17. **`rock_01.glb` (`1.6 × 1.4 × 1.0 m`, `~450` Tris):** Facettierter Kalk-/Granit-Felsblock mit Mooskappe oben (`#5F733A`).
18. **`berry_bush.glb` (`1.3 × 1.3 × 1.3 m`, `~4.900` Tris):** Holziger Strauch mit 6 `subdiv=3` Laubhügeln, 36 roten Beeren und Blüten.
19. **`wildflower_cluster.glb` (`1.2 × 1.2 × 0.6 m`, `~3.000` Tris):** 28 Grashalme + 16 mehrblättrige Mohn-, Kornblumen- und Margeritenblüten.
20. **`forest_fern.glb` (`1.8 × 1.8 × 0.8 m`, `~4.100` Tris):** 12 bogenförmig geschwungene Farnwedel mit gepaarten Fiederblättchen.
21. **`river_reeds.glb` (`1.0 × 1.0 × 1.6 m`, `~1.750` Tris):** Uferkiesel, 24 gebogene Schilfhalme und 9 Rohrkolben.
22. **`sunflower_clump.glb` (`1.1 × 1.1 × 2.0 m`, `~3.800` Tris):** 7 hohe Stängel mit Blättern, dunklen Samenscheiben und je 14 gelben Blütenblättern.
23. **`crate_goods.glb` (`0.55 × 0.40 × 0.35 m`, `~450` Tris):** Offene Lattenkiste mit Griff-Aussparungen, gefüllt mit 6 goldenen Brotlaiben oder 8 roten Äpfeln.
24. **`wheelbarrow.glb` (`1.25 × 0.65 × 0.65 m`, `~850` Tris):** Holzwanne mit zwei langen Griffholmen, zwei Stützbeinen hinten, großem Speichenrad vorne (Eisenreifen) und Ladung (Äpfel/Steine).
25. **`fence_segment.glb` (`2.0 × 0.2 × 0.95 m`, `~220` Tris):** Modul-Stück zum Aufreihen entlang von Wegen/Feldern.
26. **`lantern_post.glb` (`0.6 × 0.6 × 2.5 m`, `~550` Tris):** Rustikaler Holzpfosten mit schrägem Stützbalken, Eisenhaken und warmer sechseckiger Laterne (`mat_window_glow`).

---

### 3.3 Charaktere (`game/assets/models/charaktere/`)

#### 27. `villager.glb` – Dorfbewohner (Siedler)
- **Größe:** `1.65 m` (leicht stilisierte Proportion: etwas größerer Kopf & Hände für gute Lesbarkeit aus der RTS-Perspektive wie in `pics/image.png`), **Ziel-Tris:** `2.400 – 3.600`
- **Kleidungs- & Detail-Aufbau:**
  - Stiefel (`#473120`), weite Hose, Tunika mit Ledergürtel & Messingschnalle, kleine Stoffkapuze oder Mütze (Farbe über Vertex-Tint bzw. leicht färbbare Material-Zone für Varianz: Blau/Grün/Rot/Braun), optional Stoffschürze.
- **Verbindliches Rig (≤ 32 Bones):**
  - `root` → `hips` → `spine` → `chest` → `neck` → `head`
  - `shoulder_l/r` → `upper_arm_l/r` → `forearm_l/r` → `hand_l/r`
  - `thigh_l/r` → `shin_l/r` → `foot_l/r`
  - **Pflicht-Sockets:** `socket_carry` (Kind von `chest`, bei `(0.0, 0.15, -0.42)` in glTF-Sicht bzw. vor dem Bauch), `socket_hand_r`, `socket_hand_l`.
- **Pflicht-Animationen (4 Clips):**
  - `Idle` (`2.0 s`, Loop): leichtes Atmen + minimales Umschauen
  - `Walk` (`0.9 s`, Loop): schwungvoller Schritt passend zu `2.6 m/s`
  - `WalkCarry` (`0.9 s`, Loop): angewinkelte Oberarme halten Position vor der Brust (`socket_carry` bleibt ruhig!)
  - `Work` (`1.2 s`, Loop): rhythmisches Vorbeugen/Hämmern

---

## 4. KI-Generierungs-Workflow („Low-Effort, High-Detail“)

Wenn später Assets erstellt werden, geht das KI-Modell **genau in 3 Schritten** vor:
1. **Zuerst `game/tools/templates/asset_template.py` und `game/tools/templates/medieval_kit.py` einmalig implementieren** (Export-Pipeline + alle 11 Bausteine aus Abschnitt 2).
2. **Pro Asset ein kurzes Generator-Skript (`game/tools/assets/gen_<asset>.py`, 40–90 Zeilen)** schreiben, das ausschließlich die Maße, Positionen und Kit-Aufrufe aus Abschnitt 3 aufruft → `blender -b -P game/tools/assets/gen_<asset>.py`.
3. **Automatisch validieren:** `node game/tools/validate_glb.mjs game/assets/models/.../<asset>.glb` prüft Triangulierung, Budget, `min_y ≈ 0`, Socket-Bones und Animationsnamen.

---

## Verwandte Dokumente
- **Produktionsstatus & vorhandene `.glb`s:** [High-Poly Asset-Katalog (`assets.md`)](./assets.md)
- **Technische Regeln & Validator:** [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md)
- **Umsetzungspaket:** [07 – Arbeitspaket `T12`](./07_implementierungsplan_arbeitspakete.md) · [Ideen zu Kitbashing (`08`)](./08_ideen_und_konzepte.md)
