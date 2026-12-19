# 08 – Ideen-Sammlung: Rendering, UI, Wuselfaktor & KI-Workflows

> **Navigation:** [← 07 – Arbeitspakete (`T01`–`T14`)](./07_implementierungsplan_arbeitspakete.md) · [Master-Übersicht](../Plan.md) · [Repository-Portal](../README.md)

Konkrete, kompakte Ideen direkt abgeleitet aus den Zielbildern in [`pics/`](../game/pics/) und den Fähigkeiten der **`bgl`-Engine**.

---

## 1. Engine- & Rendering-Ideen (Cozy Medieval Atmosphere)

1. **Nasse Weg-Pfützen bei Regen (siehe `pics/image.png`):**
   - Im `terrain.wgsl` nutzt ein prozeduraler Pfützen-Noise-Check (`noise(world_pos.xz * 0.45)`) die Splatmap-Maske `G` (Erdwege). Bei `Weather::Rain` füllen sich Vertiefungen auf den Wegen optisch mit Wasser (`roughness = 0.06`, erhöhte IBL-Reflexion) – komplett ohne Extra-Geometrie!
2. **Warme Fenster- & Backofen-Glow-Kurve (`PostProcessPass` Bloom):**
   - Alle Gebäude-Fenster und der Backofen der Bäckerei nutzen das native `Emissive`-Material-Attribut in `pbr.wgsl`. Bei Regen oder Abenddämmerung (`EngineCore::SetTimeOfDay()`) fährt der Bloom-Pass automatisch die warme orangefarbene Glut hoch (`#ff9b3d`).
3. **Kaminrauch- & Ofen-Partikel mit Wind-Drift (`SpriteRenderer`):**
   - Jedes Wohnhaus und jede Bäckerei hat einen `SmokeEmitter` auf dem Schornstein. `bgl::gpu::SpriteRenderer::SubmitBillboard` rendert weiche Rauch-Billboards, die aufsteigen, auf `2.5×` skalieren, in Windrichtung driften und ausblenden.
4. **GPU-Instanzierte Wildblumen & Grashalme:**
   - Wie in `pics/image.png` am Wegrand zu sehen: Über `SceneNode::instanceTransforms` (`EXT_mesh_gpu_instancing`) und `GpuCuller` werden tausende Grashalme und bunte Wiesenblumen (gelb/blau/weiß) auf Zellen mit `Splatmap.R > 0.6` gestreut.
5. **Animierte Bau-Enthüllung (Scale-Bounce + Staubwolke):**
   - Wird ein neues Gebäude platziert, springt es in `0.35 s` mit einer leichten Federkurve (`ease_out_back`) aus dem Boden + kleine ringförmige Staub-Billboards am Fundament.

---

## 2. UI/UX-Ideen (Siedlungsbau-Komfort)

1. **Produktionsketten-Linien beim Anklicken (`pics/image copy.png` Plus):**
   - Klickt man auf die Bäckerei, erscheinen nicht nur der goldene Bodenring und die `outline.wgsl`-Kontur, sondern über `AabbRenderer` / Linien-Overlay auch dezente gepunktete **3D-Flusslinien** zur liefernden Windmühle und den belieferten Wohnhäusern!
2. **Intelligente Straßen-Vorschau (Auto-A\* Preview):**
   - Im Straßen-Modus berechnet `NavGrid` schon während des Mausziehens den kürzesten Pfad zwischen Start- und Endpunkt und zeigt die geplante Schmutzstraße vorab an.
3. **Kontext-Warn-Badges über Gebäuden (`bgl::ui::UiContext::CreateBadge`):**
   - Fehlt einer Bäckerei Mehl oder Holz, schwebt ein kleines dezentes UI-Badge (projiziert via `viewProj`) über dem Dach – klickbar, um direkt zur fehlenden Quelle zu springen.
4. **Eingebauter Foto-/Diorama-Modus (`H` blendet HUD komplett aus):**
   - Perfekt, um Screenshots genau im Stil von `pics/` aufzunehmen!

---

## 3. Lebendiges Dorf & „Wuselfaktor“-Ideen

1. **Dekorative Dorf-Tiere (ohne Pathfinding-Overhead):**
   - Kleine Gruppen von Hühnern um die Höfe oder ein Schwein im Gehege (`pics/image.png`), die rein lokal innerhalb eines `3 m`-Radius um ihr Heimatgebäude picken und herumlaufen.
2. **Karren vs. Kisten je nach Warenmenge:**
   - Trägt ein Siedler Brot/Äpfel, nutzt er die Holzkiste (`crate_goods.glb`); transportiert der Steinmetz oder Bauer schwere Güter (`cut_stone`, `logs`, `wheat`), schiebt er eine animierte Schubkarre (`wheelbarrow.glb`)!
3. **Apfelbäume & Felder mit sichtbarem Reifezyklus:**
   - Ein `wheat_field` skaliert seine Getreide-Halme entlang `Y` von `0.2` (frisch gesät) bis `1.0` (erntereif golden) synchron zum Produktionsfortschritt!

---

## 4. KI-Workflow- & Qualitäts-Ideen

1. **Prozedurale `bpy`-Generatoren pro Gebäudetyp (`game/tools/templates/medieval_kit.py`):**
   - Stellt parametrische Hilfsfunktionen (`make_timber_frame_wall`, `make_tiled_roof`, `make_chimney`, `make_wooden_fence`) bereit, sodass jedes neue Mittelalter-Haus in ~40 Zeilen Python konsistent im exakt gleichen Stil entsteht.
2. **Headless-Visual-Check über `medieval_game --headless --screenshot`:**
   - Nutzt den vorhandenen Headless-Pfad der `bgl`-Engine (analog `asset_inspector --headless`, getestet durch `test_golden_image.cpp`), ideal für automatisierte Regressionstests nach Shader-Änderungen.

---

## Verwandte Dokumente
- **Arbeitspakete (`T01`–`T14`):** [07 – Implementierungsplan](./07_implementierungsplan_arbeitspakete.md)
- **Asset-Kitbashing:** [Asset-Beschreibung & Detail-Katalog](./asset_beschreibung.md) · [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md)
