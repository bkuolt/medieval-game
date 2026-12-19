# 04 – Gameplay-Architektur: Siedlungs-Datenmodell, Wirtschaft & Logistik (C++23)

> **Navigation:** [← 03 – Welt & Terrain](./03_welt_terrain_und_physik.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [05 – Asset-Spezifikation](./05_asset_spezifikation_fuer_ki.md) · [06 – UI & Audio](./06_ui_hud_und_audio.md)

Dieses Dokument spezifiziert alle Gameplay-Strukturen (`SettlementWorld`), Produktionsketten, den Siedler-Transport-Automaten („Wuselfaktor“) sowie die RTS-Kamera auf Basis von **`bgl`-Engine** (`glm`, `bgl::core::Camera`, `bgl::scene::SceneNode`).

---

## 1. Wirtschafts- & Produktionsketten (`game/assets/data/items.json` & `buildings.json`)

### 1.1 Waren (`items.json`)
`logs` (Holzstamm), `planks` (Bretter), `raw_stone` (Rohstein), `cut_stone` (Quaderstein), `wheat` (Weizen), `flour` (Mehl), `bread` (Brot), `apples` (Äpfel).

### 1.2 Gebäude-Definition (`game/assets/data/buildings.json` – Schema)
```json
{
  "bakery": {
    "display_name": "Dorf-Bäckerei",
    "category": "food",
    "model": "bakery",
    "footprint": [6, 5],
    "entry_offset": [0, 3],
    "selection_radius": 5.8,
    "build_cost": { "planks": 8, "cut_stone": 4 },
    "workers_required": 2,
    "recipe": {
      "inputs": { "flour": 1, "logs": 1 },
      "outputs": { "bread": 2 },
      "duration_sec": 8.0
    },
    "smoke_emitter_local": [1.1, 4.6, -0.8],
    "local_aabb_half": [3.0, 2.2, 2.5]
  }
}
```
Alle weiteren Startgebäude folgen **demselben Schema**:
- `cottage_thatch` / `cottage_tile`: `+4` verfügbare Siedler (Wohnhaus), kein Rezept.
- `windmill`: `wheat (2) -> flour (2)` in `6.0 s`, animierter Rotor-Node `"SailWheel"`.
- `watermill` (Sägewerk): `logs (1) -> planks (2)` in `5.0 s`, animierter Node `"WaterWheel"`, muss nahe Bach platziert werden (`water_adjacent: true`).
- `quarry`: `() -> raw_stone (1)` in `7.0 s` (muss nahe Stein-Hang platziert werden).
- `stonemason`: `raw_stone (1) -> cut_stone (1)` in `6.5 s`.
- `wheat_field`: `() -> wheat (2)` in `9.0 s`.
- `apple_tree` / `vegetable_patch`: `() -> apples (2)` in `8.0 s`.

---

## 2. C++23-Simulations-Datenmodell (`game/src/sim/GameTypes.hpp`)

Statt externem ECS nutzt `SettlementWorld` flache, cache-freundliche `std::vector`-Pools mit stabilen ID-Handles (`uint32_t BuildingId`, `uint32_t VillagerId`) und optionalem Link zu `std::shared_ptr<bgl::scene::SceneNode>`:

```cpp
namespace medieval::sim {

enum class ItemKind : uint8_t {
    Logs = 0, Planks, RawStone, CutStone, Wheat, Flour, Bread, Apples, Count
};
constexpr size_t kItemCount = static_cast<size_t>(ItemKind::Count);

enum class VillagerState : uint8_t { Idle, WalkToPickup, PickUp, WalkToDropoff, DropOff };

struct BuildingEntity {
    uint32_t id{0};
    std::string typeId{};
    glm::ivec2 gridPos{0, 0};
    glm::ivec2 footprint{1, 1};
    glm::ivec2 entryCell{0, 0};
    float rotYRad{0.0f};
    float selectionRadius{4.0f};
    glm::vec3 localAabbHalf{1.0f};
    bgl::core::AABB worldAabb{};
    bool paused{false};

    // Produktion & Lager (indiziert über ItemKind)
    std::array<uint32_t, kItemCount> inputs{};
    std::array<uint32_t, kItemCount> outputs{};
    std::array<uint32_t, kItemCount> reservedInputs{};  // Vorab-Reservierung gegen Doppel-Lieferung
    std::array<uint32_t, kItemCount> reservedOutputs{}; // Vorab-Reservierung gegen Doppel-Abholung
    float progressSec{0.0f};
    float durationSec{0.0f};

    // Optionale Partikel-/Rotationsmetadaten
    std::optional<glm::vec3> smokeOffsetLocal{};
    float smokeTimer{0.0f};
    std::string rotatingNodeName{}; // "SailWheel" | "WaterWheel"
};

struct VillagerEntity {
    uint32_t id{0};
    uint32_t homeBuildingId{0};
    VillagerState state{VillagerState::Idle};
    glm::vec3 position{0.0f};
    float yawRad{0.0f};
    std::vector<glm::ivec2> path{};
    size_t pathIndex{0};
    float speedMps{2.6f}; // Standard: 2.6 m/s (auf Straße 3.3 m/s)
    float waitTimer{0.0f};

    // Aktueller Transportauftrag
    uint32_t sourceBuildingId{0};
    uint32_t targetBuildingId{0};
    uint8_t itemIndex{0};
    bool carryingVisual{false};
    bool useWheelbarrow{false}; // Schwerlast (Stein, Holz, Weizen) -> Schubkarre statt Kiste
};

} // namespace medieval::sim
```

---

## 3. Produktion & Siedler-Transport-State-Machine (`sim/Economy.cpp` & `sim/Logistics.cpp`)

### 3.1 Produktions-Tick (`Economy::Step(float simDt)`)
Für jedes aktive `BuildingEntity` mit `!paused && durationSec > 0`:
1. Prüfe, ob alle `recipe.inputs` im Gebäude-Lager `>= required` vorhanden sind **und** alle `recipe.outputs` noch Platz haben (`outputs[item] + outAmount <= maxPerGood`, Standard `maxPerGood = 8`).
2. Wenn ja: `progressSec += simDt`.
3. Sobald `progressSec >= durationSec`:
   - `progressSec -= durationSec`
   - Ziehe `recipe.inputs` ab und addiere `recipe.outputs` (und spiegel synchron in das globale `ResourceCounts`-Aggregat für das HUD!).
   - Erzeuge optionales 3D-Audio-Event (`bakery_oven`, `sawmill_work`, `hammer_stonemason`).

### 3.2 Siedler-Transport-State-Machine (`sim/Logistics.cpp`)

So entsteht der lebendige Siedler-Verkehr aus [`pics/image.png`](../game/pics/image.png) und [`pics/image copy 2.png`](../game/pics/image%20copy%202.png):

| Zustand | Aktion | Übergang |
|---|---|---|
| `Idle` | Steht am Wohnhaus / Marktplatz. Prüft jede `0.5 s` alle Gebäude: Gibt es einen Empfänger `R` mit `inputs[item] + reservedInputs[item] < recipeNeed * 2` UND einen Sender `S` mit `outputs[item] - reservedOutputs[item] >= 1`? | `S.reservedOutputs[item] += 1`; `R.reservedInputs[item] += 1`; berechne `NavGrid::FindPath(posGrid, S.entryCell)` → `WalkToPickup` |
| `WalkToPickup` | Läuft Pfad ab (`speed = onRoad ? 3.3f : 2.6f` m/s, Clip `Walk`). | Erreicht `S.entryCell` → `waitTimer = 0.4f`, Clip `Work` → `PickUp` |
| `PickUp` | Wartet `0.4 s`, dekrementiert `S.outputs[item]` & `S.reservedOutputs[item]`, aktiviert `carryingVisual` (`wheelbarrow` für `Logs`/`RawStone`/`CutStone`/`Wheat`, sonst `crate_goods`), berechnet `FindPath(posGrid, R.entryCell)`. | Nach `0.4 s` → `WalkToDropoff` |
| `WalkToDropoff` | Läuft mit Kiste/Schubkarre zum Empfänger (Clip `WalkCarry`). | Erreicht `R.entryCell` → `DropOff` |
| `DropOff` | Inkrementiert `R.inputs[item]`, dekrementiert `R.reservedInputs[item]`, blendet Trage-Prop aus. | Sofort → `Idle` |

> **Fail-Safe bei Gebäude-Abriss:** Wird Sender `S` oder Empfänger `R` abgerissen, während ein Träger unterwegs ist, bricht der Träger den Auftrag ab, gibt verbleibende Reservierungen frei (falls Ziel noch existiert) und wechselt sauber zu `Idle`.

---

## 4. RTS-Aufbaukamera (`MedievalApp` auf `bgl::core::Camera`)

Baut direkt auf `bgl::core::Camera` (`engine/src/core/Camera.hpp`, `Orbit`-Modus) auf. Exakte Update-Formel mit **unskaliertem `dt`** (funktioniert auch in Spielpause!):
```cpp
// 1. Orbit-Yaw & Zoom
if (in.rotateAxis != 0.0f) targetYaw_ += in.rotateAxis * 1.8f * dt;
if (in.rmbDown || in.mmbDown) {
    targetYaw_ -= in.mouseDeltaPx.x * 0.0055f;
    if (in.mmbDown) pitchOffsetDeg_ = std::clamp(pitchOffsetDeg_ + in.mouseDeltaPx.y * 0.12f, -12.0f, 12.0f);
}
targetDistance_ = std::clamp(targetDistance_ - in.wheelDelta * 2.4f, 10.0f, 52.0f);

// 2. WASD / Pfeile Panning relativ zu targetYaw_
const glm::vec3 fwd{-std::sin(targetYaw_), 0.0f, -std::cos(targetYaw_)};
const glm::vec3 right{std::cos(targetYaw_), 0.0f, -std::sin(targetYaw_)};
const float panSpeed = targetDistance_ * 0.85f * (in.fastPan ? 2.0f : 1.0f);
targetXZ_ += (fwd * in.moveAxes.y + right * in.moveAxes.x) * panSpeed * dt;
targetXZ_ = glm::clamp(targetXZ_, glm::vec2{-115.0f}, glm::vec2{115.0f});

// 3. Exponentielles Smoothing + automatische Pitch-Kurve (26°..56°)
const float alpha = 1.0f - std::exp(-12.0f * dt);
smoothDistance_ = glm::mix(smoothDistance_, targetDistance_, alpha);
smoothYaw_      = glm::mix(smoothYaw_, targetYaw_, alpha);
const float tZoom = (smoothDistance_ - 10.0f) / (52.0f - 10.0f);
const float pitchRad = glm::radians(std::clamp(glm::mix(26.0f, 56.0f, tZoom) + pitchOffsetDeg_, 18.0f, 68.0f));
const glm::vec3 target3D{targetXZ_.x, terrain.HeightAt(targetXZ_.x, targetXZ_.y), targetXZ_.y};

camera.SetMode(bgl::core::CameraMode::Orbit);
camera.SetTarget(target3D);
camera.SetDistance(smoothDistance_);
camera.SetYawPitch(smoothYaw_, pitchRad);
// camera.Update(aspect) und SoundEngine::UpdateListener werden automatisch von EngineCore::SyncCameraAndListener() aufgerufen!
```
*(Hinweise: `SetTarget()` und `SetDistance()` werden in `T02`/`P01` als 2-Zeiler in [`engine/src/core/Camera.hpp`](../engine/src/core/Camera.hpp) ergänzt. `Camera::SetYawPitch` klemmt `pitch` in `[-1.55f, 1.55f]`, positive Werte kippen die Kamera von oben auf das Tal hinab.)*

---

## 5. Bau- & Auswahl-System

- **Modus `Select` (Standard):** `lmbClicked` → `Picking::IntersectRayBuilding()`. Treffer setzt `selectedBuildingId` → Engine-Outline + goldener Auswahlring (`selection_ring.wgsl`). `rmbClicked` / `Escape` hebt Auswahl auf.
- **Modus `Build(typeId)`:** Ray schneidet Terrain (`camera_.ScreenPointToRay(...)` → `Picking::IntersectRayTerrain`) → auf `1.0 m`-Grid snappen (`gx = std::round(hit.x)`). Prüft `NavGrid`: alle Zellen im Footprint `Grass` & `slope <= 18°` & Baukosten vorhanden? Wenn ja → grüner Ghost-Tint `[0.35, 1.0, 0.45]`, sonst rot `[1.0, 0.3, 0.3]`. `KeyR` dreht um `90°`. `lmbClicked` zieht Ressourcen ab, blockiert Footprint im `NavGrid`, spawnt Gebäude + `SmokeEmitter` (bei `cottage_*` erhöht sich zudem `popTotal` um `+4` bzw. es werden freie Siedler nachgezogen)!
- **Modus `Road`:** `lmbDown` zieht über Terrain → malt `RoadDirt` in Splatmap & `NavGrid` (`cost = 1`) entlang Bresenham-Linie zwischen letztem und aktuellem Grid-Feld!

---

## Verwandte Dokumente
- **Picking & A\*-Navigation:** [03 – Weltaufbau & Terrain](./03_welt_terrain_und_physik.md)
- **HUD- & Audio-Anbindung:** [06 – UI, HUD & Audio](./06_ui_hud_und_audio.md)
- **Arbeitspakete:** [07 – Implementierungsplan (`T05`–`T07`)](./07_implementierungsplan_arbeitspakete.md)
