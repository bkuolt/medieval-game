# 05 – Asset-Spezifikation, Socket-Rigging & Blender-KI-Template

> **Navigation:** [← 04 – Gameplay & Logistik](./04_gameplay_ecs_und_systeme.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [Asset-Detail-Katalog (27 Baupläne)](./asset_beschreibung.md) · [Produktionsstatus (`assets.md`)](./assets.md) · [06 – UI & Audio](./06_ui_hud_und_audio.md)

Alle 3D-Assets orientieren sich visuell an [`pics/`](../game/pics/) (warmes Fachwerk, Stroh- & Ziegeldächer, Holzkarren, Steinbruch-Kräne, runde Bäume mit Früchten) und werden direkt von **`bgl::scene::FastGltfLoader`** (und im Web-Client von `engine/web/js/gltf.js`) eingelesen.

---

## 1. Achsen, Pivots & Export-Regeln (Keine Laufzeit-Hacks!)

| Regel | Verbindlicher Standard |
|---|---|
| **Format** | `.glb` (glTF 2.0 Binary, Texturen eingebettet oder als PNG im Manifest) |
| **Blender → glTF Ausrichtung** | In Blender schauen **Vorderseiten (Hauseingang / Gesicht des Siedlers) nach `+Y`** (bzw. Export-Setting `+Y Up`). Der Blender-glTF-Exporter bildet Blender `+Y` automatisch auf **`-Z`** in glTF ab → exakt unser Engine-Forward **`-Z`**! Dadurch ist **keine** Sonderdrehung in `FastGltfLoader` nötig! |
| **Origin / Pivot** | Gebäude, Bäume, Steine, Siedler: **Unten Mitte `(0, 0, 0)` auf Bodenhöhe** (`min_y ≈ 0.0`). |
| **Footprint-Zentrierung (Gebäude)** | Ein `6×5 m` Gebäude liegt exakt innerhalb `X ∈ [-3.0, +3.0]`, `Z ∈ [-2.5, +2.5]` (Eingangstür bei `+Z` oder `-Z`, konsistent zu `entry_offset` in `buildings.json`). |
| **Transforms** | Vor Export zwingend `Apply Scale & Rotation` (`scale = [1, 1, 1]`). |
| **Rotierende Teile** | Windmühlen-Flügel heißen im glTF-Node exakt **`SailWheel`**, Wassermühlen-Rad exakt **`WaterWheel`** (Pivot = Drehachse!). |
| **Trage-Sockets (Siedler)** | Siedler-Rig enthält exakt einen Bone namens **`socket_carry`** (Position vor der Brust/Händen für Kisten) und **`socket_hand_r`** / **`socket_hand_l`**. |

### Exakte Attachment-Mathematik (WICHTIG für `T05`!)
Um eine Kiste (`crate_goods.glb`) an `socket_carry` des Siedlers zu hängen (`bgl::scene::Skin`):
```cpp
// RICHTIG: Model-Matrix des Siedlers * globale Bone-Pose (OHNE InverseBindMatrix!)
const glm::mat4 attachWorld = villagerWorldMat * boneGlobalTransforms[socketCarryJointNodeIdx];
```
*(Die `inverseBindMatrices` aus `bgl::scene::Skin` werden **nur** für die GPU-Skinning-Matrizen in `jointMatrices` eingerechnet, niemals für Child-Attachments!)*

---

## 2. Polygon- & Textur-Budgets (Abgeglichen mit `asset_beschreibung.md`)

> Die detaillierten Einzel-Baupläne inklusive Kitbashing-Bausteinen und exakten Farbwerten liegen in **[asset_beschreibung.md](./asset_beschreibung.md)**; welche `.glb`-Dateien & Texturen bereits fertig validiert im Repo liegen, führt **[assets.md](./assets.md)** (`18 / 29 .glb`, `10 / 10` Texturen).

| Kategorie | Max. Dreiecke (Echtes High-Poly Stylized) | Textur | Besonderheiten |
|---|---|---|---|
| **Prop** (`crate_goods`, `wheelbarrow`, `rock_01`, `fence_segment`, `lantern_post`) | 400 – 2.500 | 256×256 / 512×512 | `crate_goods` Pivot unten Mitte |
| **Pflanze / Baum / Feld** (`oak_tree`, `pine_tree`, `wheat_field`, `berry_bush`, `forest_fern`, etc.) | 5.000 – 45.000 | 512×512 | High-Poly Äste, `subdiv=3/4` Kronen & Einzelhalme |
| **Standard-Haus / Kleinbau** (`cottage_*`, `village_well`, `wooden_bridge`, `woodcutter_shed`) | 4.000 – 18.000 | 1024×1024 | Fenster mit `Emissive`-Maske (`PostProcessPass` Bloom!) |
| **Hero-Gebäude** (`bakery`, `windmill`, `watermill`, `quarry`, `stonemason`) | 15.000 – 35.000 | 1024×1024 | Mikro-Props, Einzelsteine & abgeschrägte Ziegelreihen integriert; `Emissive` Glut |
| **Siedler** (`villager.glb`) | 3.000 – 6.000 | 512×512 | Ziel **≤ 32 Bones** (Validator-Limit **48**), max. **4 Weights/Vertex**, Clips: **`Idle`**, **`Walk`**, **`WalkCarry`**, **`Work`** |

### PBR-Material-Standard (`FastGltfLoader` & `TextureDecoder`)
- `BaseColor` / `Emissive`: **sRGB** (`Rgba8UnormSrgb`)
- `Normal` (OpenGL `+Y Up`) & `ORM` (`R=AO, G=Roughness, B=Metallic`): **Linear** (`Rgba8Unorm`)

---

## 3. Starter-Asset-Liste (18 Basis-Assets; Status siehe `assets.md`)

Die **18 Basis-Assets** decken den kompletten Vertical Slice (`manifest.json` in `03`, `T12` in `07`) ab; **9 weitere Natur-/Deko-Assets** (inkl. `woodcutter_shed`, `birch_tree`, `berry_bush`, `wildflower_cluster`, `forest_fern`, `river_reeds`, `sunflower_clump`, `fence_segment`, `lantern_post`) sind in [`asset_beschreibung.md`](./asset_beschreibung.md) beschrieben, plus 2 Billboard-Assets in [`assets.md`](./assets.md):

1. `gebaeude/bakery.glb` (Fachwerk + rotes Ziegeldach + Backofen-Glut + Kamin)
2. `gebaeude/windmill.glb` (inkl. Node `SailWheel`)
3. `gebaeude/watermill.glb` (inkl. Node `WaterWheel`)
4. `gebaeude/quarry.glb` (Holzkran, Gerüst, Steinstufen)
5. `gebaeude/stonemason.glb` (offener Schuppen, Steinmauer, Werkbänke)
6. `gebaeude/cottage_thatch.glb` (Strohdach-Fachwerkhaus)
7. `gebaeude/cottage_tile.glb` (Ziegeldach-Fachwerkhaus)
8. `gebaeude/village_well.glb` (Steinbrunnen)
9. `gebaeude/wooden_bridge.glb` (6 m lange Holzbrücke über Bach)
10. `natur/wheat_field.glb` (4×4 m Beet mit goldenen Halmen)
11. `natur/vegetable_patch.glb` (Kohl & Kürbisse im Holzbeet)
12. `natur/apple_tree.glb` (Laubbaum mit roten Äpfeln)
13. `natur/oak_tree.glb`
14. `natur/pine_tree.glb`
15. `natur/rock_01.glb`
16. `charaktere/villager.glb` (inkl. `socket_carry` + `Idle`, `Walk`, `WalkCarry`, `Work`)
17. `props/crate_goods.glb` (Holzkiste mit Broten/Waren)
18. `props/wheelbarrow.glb` (Schubkarre)

---

## 4. Blender-Python-Referenz-Template (`game/tools/templates/asset_template.py`)

```python
import bpy, os

def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)

def get_or_create_pbr_mat(name: str, base_hex: str, roughness: float, metallic: float = 0.0,
                          emissive_hex: str | None = None, emissive_strength: float = 0.0):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    def hex_to_linear(h: str):
        h = h.lstrip('#')
        srgb = [int(h[i:i+2], 16) / 255.0 for i in (0, 2, 4)]
        return [((c / 12.92) if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4) for c in srgb] + [1.0]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = hex_to_linear(base_hex)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if emissive_hex:
        bsdf.inputs["Emission Color"].default_value = hex_to_linear(emissive_hex)
        bsdf.inputs["Emission Strength"].default_value = emissive_strength
    return mat

def finalize_and_export(filepath: str):
    os.makedirs(os.path.dirname(filepath), exist_ok=True)
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    for obj in bpy.context.scene.objects:
        if obj.type == 'MESH':
            bpy.context.view_layer.objects.active = obj
            mod = obj.modifiers.new(name="Triangulate", type='TRIANGULATE')
            bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.ops.export_scene.gltf(
        filepath=filepath,
        export_format='GLB',
        export_yup=True,
        export_apply=True,
        export_tangents=True,
        export_animations=True,
    )
```

---

## 5. Automatischer Validator (`game/tools/validate_glb.mjs`)

Reines Node.js-Skript mit eigenem GLB-Chunk-0/JSON-Reader (ohne npm-Abhängigkeiten). Prüft pro `.glb`:
1. **Header:** Magic `0x46546C67`, Version `2`, JSON-Chunk valid, mindestens ein Mesh.
2. **Triangulierung & Attribute:** Jedes `primitive` hat `(prim.mode ?? 4) === 4` (`TRIANGLES`) sowie `NORMAL` und `TEXCOORD_0`.
3. **Pivot-Bodenhöhe:** Minimales `min[1]` aller `POSITION`-Accessoren (inkl. Node-Y-Translation) liegt in `[-0.08, +0.08]`.
4. **Spezial-Nodes & Rigging:**
   - `bakery.glb` & `stonemason.glb`: Node `"SmokeAnchor"` vorhanden.
   - `windmill.glb`: Node `"SailWheel"` vorhanden.
   - `watermill.glb`: Node `"WaterWheel"` vorhanden.
   - `villager.glb`: Skin vorhanden (`skins[0].joints.length <= 64`, Rig-Zielwert **≤ 32**), Socket-Nodes `"socket_carry"`, `"socket_hand_l"`, `"socket_hand_r"` vorhanden, Animations-Clips `"Idle"`, `"Walk"`, `"WalkCarry"`, `"Work"` enthalten.
5. **Exit-Code:** `0` wenn alle geprüften `.glb` bestehen, sonst `1` mit Fehlermeldung; gibt pro Datei JSON-Metriken (`sizeKB`, `tris`, `heightM`, `minY`, `materials`, `animations`) aus.

---

## Verwandte Dokumente
- **Produktionsstatus & Bestandsliste:** [High-Poly Asset-Katalog (`18/29 .glb`, `10` PNGs)](./assets.md)
- **Detail-Baupläne & Kitbashing:** [Asset-Beschreibung & Detail-Katalog](./asset_beschreibung.md)
- **Skinning & Attachment-System:** [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md) · [07 – Arbeitspaket `T05` & `T12`](./07_implementierungsplan_arbeitspakete.md)
