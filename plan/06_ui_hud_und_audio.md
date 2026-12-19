# 06 – UI, HUD & Audio-System (Native `bgl::gui` + `miniaudio` & Web-Adapter)

> **Navigation:** [← Asset-Katalog](./asset_beschreibung.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [07 – Arbeitspakete (`T01`–`T14`)](./07_implementierungsplan_arbeitspakete.md) · [Engine `Gui.hpp`](../engine/include/bgl/Gui.hpp)

Dieses Dokument definiert das UI- und Audio-Interface passend zum Siedlungsbau-Konzept in [`pics/`](../game/pics/) für beide Zielplattformen:
- **Nativ (SDL2, Primärziel):** Direktes Rendering über das vorhandene **`bgl::gui`** (Retained Frosted-Glass SDF-UI mit FreeType 2 / HarfBuzz) und 3D-Audio über **`bgl::audio::SoundEngine`** (`miniaudio`).
- **Web (Phase E):** Derselbe `UiSnapshot` / `UiCommand` / `AudioEvent`-Vertrag an HTML/CSS-HUD und Web Audio API (`PannerNode`) oder direkt `bgl::ui` über `emdawnwebgpu`.

---

## 1. Verbindliche `UiSnapshot` & `UiCommand` Verträge (`sim/GameTypes.hpp`)

Beide Backends (natives `bgl::gui`-HUD und späteres Web-HUD) lesen exakt dieselben Zustandstypen aus `SettlementWorld`:

### 1.1 `UiSnapshot`
```cpp
namespace medieval::sim {

enum class GameScreen : uint8_t { Title, Playing, Paused };
enum class WeatherKind : uint8_t { Sunny, Rain };

struct ResourceCounts {
    uint32_t logs{0}, planks{0}, rawStone{0}, cutStone{0};
    uint32_t wheat{0}, flour{0}, bread{0}, apples{0};
};

struct SelectedBuildingInfo {
    uint32_t entityId{0};
    std::string typeId{};
    std::string displayName{};
    bool paused{false};
    float progress01{0.0f}; // 0.0 .. 1.0
    std::array<uint32_t, kItemCount> inputs{};
    std::array<uint32_t, kItemCount> outputs{};
    uint32_t workersAssigned{0};
    uint32_t workersRequired{0};
};

struct BuildModeInfo {
    enum class Kind : uint8_t { None, Building, Road } kind{Kind::None};
    std::string typeId{};
    bool valid{false};
};

struct UiSnapshot {
    GameScreen screen{GameScreen::Title};
    uint8_t gameSpeed{1}; // 0=Pause, 1=Normal, 2=Schnell, 3=Sehr schnell
    WeatherKind weather{WeatherKind::Sunny};
    uint32_t popTotal{0};
    uint32_t popIdle{0};
    ResourceCounts resources{};
    BuildModeInfo buildMode{};
    std::optional<SelectedBuildingInfo> selectedBuilding{};
    float fps{0.0f}, frameMs{0.0f};
    uint32_t drawCalls{0}, triangles{0}, villagerCount{0};
};

} // namespace medieval::sim
```

### 1.2 `UiCommand` (UI → `SettlementWorld`)
- `StartGame`
- `SetScreen(Playing | Paused)`
- `SetSpeed(0 | 1 | 2 | 3)`
- `SetWeather(Sunny | Rain)`
- `EnterBuildMode(buildingTypeId)` / `EnterRoadMode` / `CancelMode`
- `ToggleBuildingPause(entityId)` / `DemolishBuilding(entityId)`
- `SetGraphics(shadows, ao, bloom, exposure)` *(direkt auf `bgl::engine::EngineCore` / `RenderSettings`)*

---

## 2. Native Umsetzung mit `bgl::ui::UiContext` (`game/src/render/GameHud.cpp`)

Da `MedievalApp` von `EngineCore` erbt (wie `engine/tools/asset_inspector`), nutzt das Spiel **`bgl::ui::UiContext`** (`engine/src/ui/UiContext.hpp`, nicht die `bgl::Engine`-Fassade `bgl::gui`) für die native SDF-UI:
1. **Oben Links → Mitte (Ressourcen-Topbar):**
   - `hudUi_.CreatePanel({.anchor = ui::Anchor::TopLeft, .frosted = true})` mit horizontalem Container für Holz, Bretter, Rohstein, Quaderstein, Weizen, Mehl, Brot, Äpfel und Siedler (`frei / gesamt`).
   - Warmes Holz-/Pergament-/Gold-Styling über `hudUi_.SetAccentColor(...)` und `WidgetStyle` (`backgroundColor`, `borderColor`, `cornerRadius`).
2. **Oben Rechts (Zeit, Wetter & F3-Debug):**
   - `Panel` mit `ui::Anchor::TopRight`: Speed-Buttons (`Pause`, `1x`, `2x`, `3x`), Wetter-Toggle (`Sonne` / `Regen` → schaltet `bgl::gpu::WeatherMode::Rain`), `F3`-Debug-Panel mit `AddSparkline` für Frame-Time.
3. **Unten Mitte (Baumenü-Dock):**
   - Panel unten zentriert mit `AddTabs` (`Wohnen`, `Nahrung`, `Handwerk`, `Wege`), Gebäude-Buttons mit Tooltip (`AddButton(...)`), ausgegraut via `SetEnabled(canAfford)` bei fehlenden Ressourcen.
   - Status-Badge (`[R] Drehen · [LMB] Bauen · [RMB] Abbrechen`) bei aktivem Bau-/Straßenmodus.
4. **Rechts Unten (Gebäude-Inspektor, nur sichtbar wenn `selectedBuilding.has_value()`):**
   - Entspricht der selektierten Bäckerei aus [`pics/image copy.png`](../game/pics/image%20copy.png):
   - Titel, Status-Label („Produziert“ / „Wartet auf Mehl“ / „Pausiert“), `AddProgress`, Input-/Output-Lagerbestände, Buttons `Pausieren` & `Abreißen`.
5. **Titel- & Ladebildschirm:**
   - `hudUi_.ShowLoadingScreen` während Initial-Load, danach ein zentriertes Titel-Panel (`Siedlung betreten`) über dem laufenden 3D-Dorf.

> **Input-Schutz:** Vor jedem Terrain-Picking/Bau-Klick prüft `MedievalApp`: `if (hudUi_.WantsMouse()) return;` – UI-Klicks schlagen niemals ins 3D-Terrain durch.

### 2.1 Konkretes `UiContext`-Sync-Muster (`GameHud::Sync(const UiSnapshot&)`)
Um flackerfreie 60-FPS-Updates ohne UI-Neubau pro Frame zu garantieren:
1. Alle Widgets (Labels, Buttons, ProgressBar, Panels) werden **einmalig** in `GameHud::Initialize()` über `hudUi_` (`bgl::ui::UiContext`) erzeugt und deren `bgl::ui::UiWidget`-Handles gespeichert.
2. Pro Frame aktualisiert `GameHud::Sync(snap)` nur geänderte Werte (`SetText`, `SetProgress`, `SetEnabled`, `SetVisible`) und ruft **niemals** `Clear()` + Neuaufbau im Loop auf!
3. Rendering erfolgt in `MedievalApp::OnRenderOverlay(swapchainPass)` über `hudUi_.Render(swapchainPass)`.
4. Beispiel Inspektor-Update:
   ```cpp
   inspectorPanel_.SetVisible(snap.selectedBuilding.has_value());
   if (snap.selectedBuilding) {
       const auto& b = *snap.selectedBuilding;
       inspectorTitle_.SetText(b.displayName);
       inspectorStatus_.SetText(b.paused ? "Pausiert" : "Produziert");
       inspectorProgress_.SetProgress(b.progress01);
       pauseBtn_.SetText(b.paused ? "Fortsetzen" : "Pausieren");
   }
   ```

---

## 3. Audio-System (`bgl::audio::SoundEngine` nativ & Web Audio API im Browser)

### 3.1 `AudioEvent`-Queue (`sim/GameTypes.hpp`)
- `PlaySfx3D { soundId, worldPos, volume, loop }`
- `StopSfx { soundId }`
- `SetWeatherAudio { rainIntensity }` (regelt Regen-Ambience-Loop weich)

### 3.2 Native Anbindung (`miniaudio` via `bgl::audio::SoundEngine`)
- `EngineCore::SyncCameraAndListener()` aktualisiert bereits automatisch die 3D-Hörerposition (`soundEngine_.UpdateListener(pos, forward)`).
- `AudioAdapter` mappt `soundId` auf Dateien in `game/assets/audio/*.wav` (`build_place_wood`, `build_place_stone`, `road_paint`, `select_building`, `bakery_oven`, `watermill_stream`, `stonemason_hammer`, `sawmill_work`, `rain_ambience_loop`).
- Fehlt eine `.wav`-Datei beim Entwickeln noch auf Disk, loggt `AudioAdapter` genau einmal eine Warnung und bricht **niemals** den Spielstart ab (`PlaySound3D` liefert `Result<void>`).

### 3.3 Web-Anbindung (Phase E)
- Im Browser übernimmt die Web Audio API (`masterGain`, `sfxGain` mit `PannerNode`, `ambienceGain`, `musicGain`), freigeschaltet beim Klick auf „Siedlung betreten“ (`AudioContext.resume()`).

---

## Verwandte Dokumente
- **Gameplay-Zustand (`ItemKind`, `BuildingEntity`):** [04 – Gameplay & Logistik](./04_gameplay_ecs_und_systeme.md)
- **Engine-APIs:** [`engine/include/bgl/Gui.hpp`](../engine/include/bgl/Gui.hpp) · [`engine/src/audio/SoundEngine.hpp`](../engine/src/audio/SoundEngine.hpp) · [Engine Cheatsheet](../engine/docs/CHEATSHEET.md)
- **Arbeitspakete:** [07 – `T10`, `T11`, `T13`](./07_implementierungsplan_arbeitspakete.md)
