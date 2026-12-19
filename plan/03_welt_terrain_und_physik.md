# 03 – Weltaufbau, Terrain, Splatmap, Picking & A*-Pathfinding

> **Navigation:** [← 02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [04 – Gameplay & Logistik](./04_gameplay_ecs_und_systeme.md) · [Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md)

Dieses Dokument definiert die **deterministische Siedlungs-Raumarchitektur** in plattformneutralem C++23 (`game/src/sim/`) unter Nutzung von `glm`, `bgl::core::Ray` und `bgl::core::AABB`.

---

## 1. Weltmaßstab, deterministische Heightmap & Chunk-System (`world_01`)

- **Kartengröße:** `256 m × 256 m`, Ursprung `(0, 0, 0)` in der Dorfmitte (`X ∈ [-128, 128]`, `Z ∈ [-128, 128]`).
- **Heightmap-Dimension:** `257 × 257` Höhenwerte (`step = 1.0 m`, Index `idx = gz * 257 + gx` mit `gx, gz ∈ [0, 256]`, `worldX = float(gx) - 128.0f`, `worldZ = float(gz) - 128.0f`).
- **Render-Chunks:** `4 × 4` Chunks à `64 m × 64 m` (`65 × 65` Vertices je Chunk für nahtlose Ränder). Jeder Chunk speichert eine `bgl::core::AABB` für Frustum-Culling (`bgl::core::Frustum::IntersectsAABB`).

### 1.1 Exakte prozedurale Höhenformel (`TerrainWorld::ComputeHeight(float x, float z)`)
Damit das Startdorf (`(0, 0)`) garantiert trocken und bebaubar ist, der Fluss sauber unter der Brücke durchfließt und der Steinbruch-Hang im NW exakt passt:
```cpp
inline float SmoothStep(float e0, float e1, float x) noexcept {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float RiverCenterZ(float x) noexcept {
    return 18.0f + 8.0f * std::sin(x * 0.045f);
}

inline float ComputeValleyHeight(float x, float z) noexcept {
    // 1. Sanfte Tal-Hügel (außerhalb des zentralen Dorfplatzes r <= 28 m komplett flach)
    const float r = std::hypot(x, z);
    const float hillMask = SmoothStep(24.0f, 55.0f, r);
    const float hills = hillMask * (1.8f * std::sin(x * 0.035f) * std::cos(z * 0.032f)
                                  + 0.0018f * std::max(0.0f, r - 60.0f) * std::max(0.0f, r - 60.0f));

    // 2. Nordwestlicher Steinbruch-Hang (X in [-78, -32], Z in [-68, -22]) auf +9.0 m
    const float qx = SmoothStep(-32.0f, -52.0f, x) * (1.0f - SmoothStep(-78.0f, -92.0f, x));
    const float qz = SmoothStep(-22.0f, -42.0f, z) * (1.0f - SmoothStep(-68.0f, -82.0f, z));
    const float quarryStep = 9.0f * qx * qz;

    // 3. Bachlauf (Mitte bei Z ≈ 18 m, Brücke bei X = 0, Z = 18 m)
    const float distRiver = std::abs(z - RiverCenterZ(x));
    const float riverCarve = -1.65f * (1.0f - SmoothStep(2.2f, 5.8f, distRiver));

    return hills + quarryStep + riverCarve;
}
```
- **Wasserfläche:** Konstant `waterLevel = -0.8f`.
- **Bilineare Interpolation (`HeightAt(float x, float z)`):** Klammt `(x, z)` auf `[-128.0f, 127.999f]`, bestimmt `gx = floor(x + 128)`, `gz = floor(z + 128)`, `fx = (x + 128) - gx`, `fz = (z + 128) - gz` und interpoliert bilinear über `h00, h10, h01, h11`.
- **Normale (`NormalAt(float x, float z)`):** Zentrale Differenz mit `eps = 0.5f`:
  `glm::normalize(glm::vec3{HeightAt(x - eps, z) - HeightAt(x + eps, z), 2.0f * eps, HeightAt(x, z - eps) - HeightAt(x, z + eps)})`.

---

## 2. Dynamische Splatmap (`256×256 Rgba8Unorm`) & Regen-Nässe

Die Splatmap wird in `TerrainWorld` (`sim/TerrainWorld.cpp`) prozedural initialisiert und zur Laufzeit aktualisiert (z. B. beim Straße-Ziehen oder Gebäudebau):

| Kanal | Layer | Auswirkung im `terrain.wgsl` |
|---|---|---|
| `R` | **Wiese / Moos** | Standard-Vegetationsboden; leichte Farbvariation per World-Noise |
| `G` | **Erde / Schmutzweg** | Dorfwege & Baustellen. Bei Regen (`rainWetness > 0`) senkt sich die Roughness auf `0.08..0.15` → **Pfützen-Glanz wie in `pics/image.png`!** |
| `B` | **Kopfsteinpflaster** | Marktplatz, Bereich vor Bäckerei/Steinmetz |
| `A` | **Fels / Klippe** | Automatisch hoch bei `normal.y < 0.74` (Steinbruch-Wände) |

> **Dynamischer GPU-Upload (`TerrainPass`):** Sobald `terrain.IsSplatmapDirty()` wahr ist, lädt `TerrainPass` die `256×256` RGBA8-Splatmap per `rhi::Device::WriteTexture` hoch und setzt das Flag zurück:
> ```cpp
> device.WriteTexture(
>     {.texture = splatTex_.Get(), .mipLevel = 0},
>     std::as_bytes(std::span<const uint8_t>{terrain.SplatmapRgba()}),
>     {.offset = 0, .bytesPerRow = 256u * 4u, .rowsPerImage = 256u},
>     {256u, 256u, 1u});
> ```

---

## 3. Picking & Bauplatz-Prüfung (`sim/Picking.hpp/.cpp`)

Nutzung von `bgl::core::Ray` und `bgl::core::AABB` (`engine/src/core/Types.hpp`):

### 3.1 Screen → World-Ray
- **In `MedievalApp`:** Nutzt direkt die fertige Engine-Methode **`camera_.ScreenPointToRay(screenX, screenY, width, height)`** ([`Camera.hpp`](../engine/src/core/Camera.hpp#L161)), die WebGPU-Depth `[0, 1]` und SDL2 Y-Flip bereits exakt berücksichtigt!
- **In `sim/Picking.hpp` (für pure Headless-Unit-Tests ohne `Camera`):**
```cpp
inline bgl::core::Ray RayFromNdc(glm::vec2 ndc, const glm::mat4& invViewProj) noexcept {
    const glm::vec4 nearH = invViewProj * glm::vec4{ndc.x, ndc.y, 0.0f, 1.0f};
    const glm::vec4 farH  = invViewProj * glm::vec4{ndc.x, ndc.y, 1.0f, 1.0f};
    const glm::vec3 nearP = glm::vec3{nearH} / nearH.w;
    const glm::vec3 farP  = glm::vec3{farH} / farH.w;
    return bgl::core::Ray{nearP, glm::normalize(farP - nearP)};
}
```
*(Hinweis: `bgl::scene::RayPicker` steht zusätzlich für dreiecksgenaues Node-Picking in `SceneNode`s bereit.)*

### 3.2 Ray-Terrain-Schnitt (`IntersectRayTerrain`)
1. Schrittweises Raymarching entlang `ray` (`step = 1.0 m`, `t ∈ [0.5, 160.0]`) bis `p.y <= terrain.HeightAt(p.x, p.z)`.
2. Danach **8 Iterationen Binary Search** zwischen `tPrev` und `tCurr` → Genauigkeit `< 4 mm`, Kosten `< 5 µs`.

### 3.3 Ray-AABB-Building-Picking (`IntersectRayBuilding`)
- Jedes platzierte Gebäude speichert eine `bgl::core::AABB` in World-Space (bzw. lokale AABB + `rotY` via Invers-Transform).
- Bei `lmbClicked` prüft `Picking` alle Gebäude-AABBs (`aabb.Intersects(ray, tMin, tMax)`); das Gebäude mit kleinstem `tMin > 0` (vor dem Terrain-Schnittpunkt) wird selektiert → aktiviert Engine-Outline + goldenen Auswahlring (`pics/image copy.png`).

---

## 4. Bau- & Navigationsgrid (`sim/NavGrid.hpp/.cpp`)

Beide Systeme teilen sich das `256 × 256` Zell-Grid (`1.0 m` je Zelle, Index `(x + 128) + (z + 128) * 256`):

| Zell-Typ (`CellKind`) | Bebaubar? | A*-Bewegungskosten |
|---|---|---|
| `Grass` | Ja (wenn `slope <= 18°`) | `3` (Siedler bevorzugen Wege!) |
| `RoadDirt` / `RoadCobble` | Nein (erst abreißen) | `1` (3× schneller/bevorzugt!) |
| `Water` (`height < -0.5`) | Nein (außer `wooden_bridge`) | `Blocked` (außer Brücken-Zelle = `1`) |
| `Bridge` | Nein | `1` |
| `BuildingFootprint` | Nein | `Blocked` (außer `doorEntryCell` = `1`) |
| `Cliff` (`slope > 24°`) | Nein | `Blocked` |

- **A\*-Pathfinding (`NavGrid::FindPath(glm::ivec2 start, glm::ivec2 goal)`):**
  - Grid-Koordinaten: `gx = std::clamp(x + 128, 0, 255)`, `gz = std::clamp(z + 128, 0, 255)`.
  - 8-Nachbarschaft: orthogonale Schritte kosten `cellCost(nx, nz)`, diagonale Schritte `1.4142135f * cellCost(nx, nz)` **und sind nur erlaubt, wenn beide benachbarten orthogonalen Zellen `(x, nz)` und `(nx, z)` begehbar (`!= Blocked`) sind** (kein Corner-Cutting!).
  - Oktile-Heuristik: `dx = std::abs(nx - goal.x)`, `dz = std::abs(nz - goal.z)`, `h = float(dx + dz) + (1.4142135f - 2.0f) * float(std::min(dx, dz))`.
  - Max. `4096` expandierte Knoten pro Call (liefert bei Timeout `std::nullopt`, damit der Frame niemals ruckelt).
  - Falls `goal` oder `start` auf einer blockierten Gebäudezelle liegt, sucht `FindPath` automatisch von/bis zur nächsten begehbaren Nachbarzelle (z. B. `entryCell`).

---

## 5. Verbindliche JSON-Schemas (`game/assets/data/`)

*(Geparst über **`nlohmann_json/3.11.3`** – in `T06` in `conanfile.py` ergänzt; das Paket liegt bereits im lokalen Conan-Cache.)*

### `game/assets/data/manifest.json`
```json
{
  "data": [
    { "id": "items", "path": "game/assets/data/items.json" },
    { "id": "buildings", "path": "game/assets/data/buildings.json" },
    { "id": "world_01", "path": "game/assets/data/world_01.json" }
  ],
  "textures": [
    { "id": "terrain_grass", "path": "game/assets/textures/terrain_grass.png", "srgb": true },
    { "id": "terrain_dirt", "path": "game/assets/textures/terrain_dirt.png", "srgb": true },
    { "id": "terrain_cobble", "path": "game/assets/textures/terrain_cobble.png", "srgb": true },
    { "id": "terrain_rock", "path": "game/assets/textures/terrain_rock.png", "srgb": true },
    { "id": "billboard_grass_tuft", "path": "game/assets/textures/billboard_grass_tuft.png", "srgb": true },
    { "id": "billboard_wildflower", "path": "game/assets/textures/billboard_wildflower.png", "srgb": true },
    { "id": "particle_smoke", "path": "game/assets/textures/particle_smoke.png", "srgb": true },
    { "id": "particle_rain_drop", "path": "game/assets/textures/particle_rain_drop.png", "srgb": true },
    { "id": "particle_spark", "path": "game/assets/textures/particle_spark.png", "srgb": true },
    { "id": "selection_ring", "path": "game/assets/textures/selection_ring.png", "srgb": true }
  ],
  "models": [
    { "id": "bakery", "path": "game/assets/models/gebaeude/bakery.glb" },
    { "id": "windmill", "path": "game/assets/models/gebaeude/windmill.glb" },
    { "id": "watermill", "path": "game/assets/models/gebaeude/watermill.glb" },
    { "id": "quarry", "path": "game/assets/models/gebaeude/quarry.glb" },
    { "id": "stonemason", "path": "game/assets/models/gebaeude/stonemason.glb" },
    { "id": "cottage_thatch", "path": "game/assets/models/gebaeude/cottage_thatch.glb" },
    { "id": "cottage_tile", "path": "game/assets/models/gebaeude/cottage_tile.glb" },
    { "id": "village_well", "path": "game/assets/models/gebaeude/village_well.glb" },
    { "id": "wooden_bridge", "path": "game/assets/models/gebaeude/wooden_bridge.glb" },
    { "id": "wheat_field", "path": "game/assets/models/natur/wheat_field.glb" },
    { "id": "vegetable_patch", "path": "game/assets/models/natur/vegetable_patch.glb" },
    { "id": "apple_tree", "path": "game/assets/models/natur/apple_tree.glb" },
    { "id": "oak_tree", "path": "game/assets/models/natur/oak_tree.glb" },
    { "id": "pine_tree", "path": "game/assets/models/natur/pine_tree.glb" },
    { "id": "rock_01", "path": "game/assets/models/natur/rock_01.glb" },
    { "id": "villager", "path": "game/assets/models/charaktere/villager.glb" },
    { "id": "crate_goods", "path": "game/assets/models/props/crate_goods.glb" },
    { "id": "wheelbarrow", "path": "game/assets/models/props/wheelbarrow.glb" }
  ]
}
```

### `game/assets/data/world_01.json` (Ausschnitt)
```json
{
  "world_id": "world_01",
  "size_meters": 256,
  "seed": 42019,
  "water_level": -0.8,
  "initial_camera": { "target": [0.0, 0.0, 0.0], "yaw_deg": 45.0, "distance": 26.0 },
  "starting_resources": { "logs": 20, "planks": 12, "raw_stone": 10, "cut_stone": 8, "wheat": 6, "flour": 4, "bread": 8, "apples": 6 },
  "sun": { "azimuth_deg": 42.0, "elevation_deg": 40.0, "color": [1.0, 0.94, 0.82], "intensity": 3.0 },
  "buildings": [
    { "type": "bakery", "grid_x": 0, "grid_z": 0, "rot_y_deg": 0 },
    { "type": "cottage_thatch", "grid_x": -12, "grid_z": 6, "rot_y_deg": 90 },
    { "type": "windmill", "grid_x": -10, "grid_z": -14, "rot_y_deg": 0 },
    { "type": "stonemason", "grid_x": -34, "grid_z": -18, "rot_y_deg": 90 },
    { "type": "quarry", "grid_x": -48, "grid_z": -36, "rot_y_deg": 0 }
  ],
  "roads": [
    { "from": [-12, 6], "to": [0, 0], "kind": "dirt" },
    { "from": [-10, -14], "to": [0, 0], "kind": "dirt" },
    { "from": [-34, -18], "to": [0, 0], "kind": "dirt" }
  ],
  "point_lights": [
    { "pos": [1.5, 1.8, 2.2], "color": [1.0, 0.58, 0.2], "radius": 9.0, "intensity": 5.5, "flicker": true }
  ]
}
```
*Hinweise:*
- `scale` für platzierbare Gebäude ist immer uniform `1.0f`, damit die Normal-Matrix im Shader exakt bleibt.
- Ein kleiner Pfad-Helper `ResolveAssetPath(relPath)` in `game/src/render/` prüft `relPath` und `"../" + relPath`, sodass `./build/Release/medieval_game` sowohl aus dem Repo-Root als auch aus `build/Release/` startet.

---

## Verwandte Dokumente
- **Rendering & Splatmap-Shader:** [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md)
- **Gameplay, Logistik & RTS-Kamera:** [04 – Gameplay & Systeme](./04_gameplay_ecs_und_systeme.md)
- **Asset-Liste & Manifest-Modelle:** [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md) · [Asset-Beschreibung](./asset_beschreibung.md)
