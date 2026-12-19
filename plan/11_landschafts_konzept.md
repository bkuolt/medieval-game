# 11 – Landschafts-Konzept: Erstellung, Rendering & Persistenz (Abgleich mit `game/pics/`)

> **Navigation:** [← 10 – Prototyp v0.2](./10_prototyp_v02_interaktive_siedlung.md) · [Master-Übersicht](../Plan.md) · [03 – Welt & Terrain](./03_welt_terrain_und_physik.md)

Dieses Konzept fasst die visuelle Zielrichtung aus [`game/pics/`](../game/pics/) (`image.png`, `image copy.png`, `image copy 2.png`) für die **Landschaftserstellung, das Terrain-Rendering und das Abspeichern** im Prototypen zusammen.

---

## 1. Visuelle Kernmerkmale aus `game/pics/`

1. **Geschlossenes grünes Tal statt flacher Platte (`image.png`, `image copy 2.png`):**
   - Zentrales, sanft gewelltes Dorfplateau (`r <= 28 m`) mit Kopfstein-Plätzen unter Bäckerei/Markt/Brunnen/Vogthaus.
   - Ringsum sanft ansteigende, bewaldete Talhügel (`+8..16 m` am Rand), sodass die Kamera niemals ins Leere schaut.
2. **Gestufter Steinbruch-Krater (`image copy 2.png` links):**
   - Im Nordwesten (`X ∈ [-78, -32], Z ∈ [-68, -22]`) steigt das Gelände stufenförmig an und bildet harte Fels-Terrassen (`normal.y < 0.84` → automatischer `Rock`-Layer) für `quarry.glb` + `iron_vein.glb`.
3. **Bachlauf & kleiner Dorf-Teich (`image.png` hinten links & vorne rechts):**
   - Geschwungener Bach (`RiverCenterZ(x)`) mit Uferkies, `river_reeds.glb` und `wooden_bridge.glb`.
   - Zusätzliche flache Teich-Senke westlich hinter der Windmühle (`(-26, -24)` bzw. `(-28, 6)`), gespeist auf derselben `kWaterLevel = -0.8 m`.
4. **Organische Wege, Pfützen & lebendige Wiesen (`image.png`, `image copy.png`):**
   - Breite, weich verblendete Erdwege (`G`-Kanal) mit glänzenden Regen-Pfützen bei `Weather::Rain`, Kopfsteinpflaster (`B`-Kanal) auf Dorfplätzen und dicht gestreute `grass_billboard_clump` / `flower_billboard_clump` / `sunflower_clump` / Obstbäume.

---

## 2. Architektur: Erstellen → Rendern → Speichern

| Phase | Modul | Umsetzung im Prototyp |
|---|---|---|
| **1. Erstellen & Formen** | `sim::TerrainWorld` | Deterministischer Seed-Generator (`FBM`-Hügel + Terrassen-Steinbruch + Bach + Teich) **plus** Live-Terrain-Pinsel (`Hügel +`, `Tal -`, `Ebnen`) im Baumenü (`Wege & Deko`). |
| **2. Rendern** | `render::TerrainPass` + `terrain.wgsl` + `water.wgsl` | `4×4` Chunks (`65×65` Vertices) mit dynamischem Vertex-Buffer-Reupload bei Heightmap-Änderung (`IsHeightDirty()`), Makro-Gras-Farbvariation, Hang-Fels-Detail, Tal-AO, `2048×2048` PCF-Schatten und Regen-Pfützen. |
| **3. Abspeichern & Laden** | `sim::TerrainWorld` + `sim::SettlementWorld` | `SerializeLandscapeJson()` / `DeserializeLandscapeJson()` speichert `seed`, `257×257` Höhenwerte und `256×256` RGBA8-Splatmap als kompaktes JSON (`landscape_01.json` bzw. integriert in `world_save.json` per `F5` / `F9`). |
