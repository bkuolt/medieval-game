# 01 – Systemarchitektur: Native SDL2 (`EngineCore`) & Web/WASM-Brücke

> **Navigation:** [← 00 – Projektstruktur](./00_masterplan_und_projektstruktur.md) · [Master-Übersicht](../Plan.md) · **Weiter:** [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md) · [ADR 0003 (WASM)](../engine/docs/ADR/0003-wasm-emdawnwebgpu-unification.md)

Dieses Dokument definiert die **Dual-Target-Architektur** auf Basis der `bgl`-Engine:
1. **Primärfokus (Phase A–D):** Native Desktop-Anwendung (`game/`) auf Basis von `bgl::engine::EngineCore` mit **SDL2**, **Vulkan 1.3 / `wgpu-native`**, **`bgl::ui::UiContext`** und **`bgl::audio::SoundEngine`**.
2. **Browser-/WebGPU-Ziel (Phase E):** Wiederverwendung derselben plattformneutralen `medieval::sim`-Logik im Browser über Emscripten (**`emdawnwebgpu`** gemäß `engine/docs/ADR/0003-wasm-emdawnwebgpu-unification.md` bzw. `engine/src/wasm/` + `web/`).

---

## 1. Strikt getrennte Verantwortlichkeiten

| Schicht | Zuständigkeit | Verboten |
|---|---|---|
| **Simulation (`game/src/sim/`)** | `TerrainWorld`, `NavGrid`, A*-Pathfinding, Ray-Picking, `Economy`, `Logistics`-FSM, `UiSnapshot`/`UiCommand`/`AudioEvent` | Keine `<SDL2/SDL.h>`, keine `webgpu.h`/`vulkan.hpp`, keine Engine-Module außer `"core/Types.hpp"`, keine festen Pfade |
| **Render- & Scene-Adapter (`game/src/render/`)** | Multi-Prefab-Instancing in `bgl::scene::Scene`, Per-Siedler-Animation, Terrain/Water/Selection-Ring-Hooks auf `bgl::gpu` | Keine Gameplay-Logik, kein direktes RHI außerhalb `engine/src/rhi/` |
| **Native App (`game/src/MedievalApp.*`)** | Erbt von `bgl::engine::EngineCore` (wie `engine/tools/asset_inspector/Application`), pollt SDL2-Input (`SDL_PollEvent` + `SDL_GetKeyboardState`), steuert RTS-Kamera, baut `bgl::ui::UiContext`-HUD und füttert `SoundEngine` (`miniaudio`) | Keine Simulationsregeln direkt im UI-Code |
| **Web-Host (`web/` + `engine/src/wasm/`)** | `<canvas>`, Streaming-Download (`BglNetwork`), HTML/CSS-HUD (oder `bgl::ui` über `emdawnwebgpu`), Web Audio API (`PannerNode`) | Keine doppelte Spiellogik in JS (Pathfinding, Ökonomie, Picking bleiben in C++23!) |

---

## 2. Native-First Boot- & Frame-Sequenz (`game/`)

```text
1. main.cpp parst CLI (--backend auto|vulkan|webgpu, --headless, --validation, --screenshot).
2. MedievalApp::Initialize() ruft EngineCore::Initialize(cfg) auf:
   - Erstellt SDL2-Fenster (ohne GLFW!) + GPUContext + PipelineManager + Skybox + SpriteRenderer + SoundEngine.
3. PrefabRegistry lädt Manifest & JSONs (`items.json`, `buildings.json`, `world_01.json`)
   sowie alle 18 `.glb`-Modelle & Terrain-Texturen in den Speicher (`AssetManager` / `FastGltfLoader`).
4. SettlementWorld::InitWorld("world_01") baut:
   - 256×256 Terrain-Heightmap + 4×4 Chunks + Splatmap-Textur
   - 256×256 NavGrid + Startgebäude, Startstraßen, Start-Siedler und PointLights.
5. Titelzustand (`screen = Title`):
   - Engine rendert bereits das lebendige Startdorf im Hintergrund (inkl. Mühlenflügel & Rauch),
     `bgl::ui::UiContext` (`hudUi_`) zeigt ein kompaktes Start-Overlay („Siedlung betreten“).
6. Frame-Loop (Fixed Timestep `FIXED_DT = 1.0f / 60.0f`, max. 4 Substeps):
   - `uiInput_.BeginFrame()`, `SDL_PollEvent` → `engine::FeedUiSdlEvent(ev, uiInput_)` (Resize ruft `gpuContext_.Resize` + `pipelineManager_.GetPostProcessPass().InvalidateBindGroup()`), `SDL_GetKeyboardState(nullptr)` → `RtsInputState` (wenn `!hudUi_.WantsMouse()` / `!hudUi_.WantsKeyboard()`)
   - `hudUi_.Update(dt, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_)`
   - RTS-Kamera läuft immer mit unskaliertem `dt` (auch bei `gameSpeed == 0` / Pause!)
   - `SettlementWorld::Step(FIXED_DT * gameSpeed)` (Produktion, Logistik-FSM, Wetter, Animationen)
   - `EngineCore::UpdateSimulation(dt)` (ruft automatisch `SyncCameraAndListener()` → `camera_.Update(aspect)` + `soundEngine_.UpdateListener(...)` auf!)
   - `EngineCore::Render()` (ShadowPass → HDR Opaque + `OnRenderOpaque()` → Skybox → Transparent + `OnRenderTransparent()` + Billboards → Outline → PostProcess → `OnPrepareOverlay()` → `OnRenderOverlay()` für `hudUi_`)
   - `GameHud::Sync(snapshot)` + Audio-Event-Verarbeitung via `SoundEngine`.
```

### Verbindliche `EngineCore`-Erweiterung (2 virtuelle Render-Hooks, einmalig in `T03`)
`engine/src/engine/EngineCore.hpp` & `.cpp` erhalten genau diese 2 geschützten Hooks (Standardimplementierung leer, `asset_inspector` bleibt völlig unverändert):
```cpp
// In bgl::engine::EngineCore (protected):
virtual void OnRenderOpaque(rhi::RenderPassEncoder& hdrPass, const gpu::FrameView& frameView) {
    (void)hdrPass; (void)frameView;
}
virtual void OnRenderTransparent(rhi::RenderPassEncoder& transparentPass, const gpu::FrameView& frameView) {
    (void)transparentPass; (void)frameView;
}
```
- `OnRenderOpaque` wird in `EngineCore::Render()` direkt nach `pipelineManager_.RenderOpaqueScene(...)` aufgerufen (Ziel: `TerrainPass`, `4× MSAA`, `RGBA16Float`, `Depth24Plus`).
- `OnRenderTransparent` wird direkt vor `spriteRenderer_.Render3D(...)` aufgerufen (Ziel: `WaterPass` & `Overlay3D` Bodenring, `4× MSAA`, `RGBA16Float`, `Depth24Plus` mit `depthWriteEnabled = false`).
- `PipelineManager` erhält die 2 Getter `GetSceneGlobalsBindGroup()` und `GetSceneGlobalsBindGroupLayout()`, damit `TerrainPass` direkt `@group(0)` (Licht, Sonnen-ShadowMap, Wetter) mitbenutzt!

---

## 3. Plattform-Neutralitäts-Vertrag (Damit Web ohne Umschreiben funktioniert)

Damit `medieval::sim` sowohl in der nativen SDL2-App als auch im WebAssembly-Build identisch kompiliert:
- **Dateizugriff:** Assets und JSONs werden **ausschließlich** als `std::span<const uint8_t>` bzw. `std::string_view` an `WorldLoader` und `PrefabRegistry` übergeben. Nativ liest ein dünner Loader (`NetworkFetcher` / `std::ifstream`), im Browser liefert `fetch()` die Bytes.
- **UI- & Audio-Entkopplung:** `SettlementWorld` erzeugt ein reines Daten-Struct `UiSnapshot` und eine `std::vector<AudioEvent>`-Queue sowie verarbeitet `UiCommand`.
  - **Nativ:** `GameHud` bindet `UiSnapshot` direkt an `bgl::ui::UiWidget`-Handles; `AudioAdapter` übersetzt `AudioEvent` in `bgl::audio::SoundEngine::PlaySound3D()`.
  - **Web:** Die WASM-Brücke serialisiert `UiSnapshot` / `AudioEvent` als JSON/TypedArray an `web/` (oder nutzt `bgl::ui` direkt via `emdawnwebgpu`).
- **Fixed Timestep & Resize-Sicherheit:** `gpuContext_.Resize(w, h)` ignoriert `0×0`-Minimierungen automatisch; `EngineCore` kapselt Swapchain-Recreation sauber für Vulkan und WebGPU.

---

## 4. Browser-/WebGPU-Strategie (Abgleich mit `engine/docs/ADR/0003-wasm-emdawnwebgpu-unification.md`)

In `bgl`-Engine existieren bereits zwei Bausteine für den Browser:
1. **`engine/src/rhi/webgpu/` + `--use-port=emdawnwebgpu`** (ADR 0003): Portierung des gesamten C++23 RHI/GPU-Cores auf Emscripten (`-sASYNCIFY`, `engine/profiles/emscripten_wasm`).
2. **Freestanding `web/dist/bgl_engine.wasm` (`engine/src/wasm/wasm_bridge.cpp`) + `engine/web/js/renderer.js`**: Leichtgewichtiger ES2022-WebGPU-Client als sofort lauffähige Web-Baseline.

**Verbindlicher Pfad für das Siedlungsspiel:**
- Während Phase A–D wird ausschließlich die **native SDL2-App** entwickelt und mit `check_layering.py` + `ctest` sauber gehalten.
- In Phase E (`T13`) wird `medieval::sim` + `bgl::engine` über Emscripten (`engine/profiles/emscripten_wasm` + `emdawnwebgpu`) für den Browser kompiliert (Fallback: `medieval::sim` über `wasm_bridge.cpp` an `web/` koppeln, falls `fastgltf`/`freetype`-Emscripten-Ports mehr Anpassung brauchen).

---

## 5. RTS-Input-Abstraktion (`RtsInputState`)

Statt eines starren 40-Byte-Wasm-Puffers ab Tag 1 definiert `game/` ein sauberes C++23-Struct `RtsInputState`:
- `moveAxes` (`W/S/A/D` + Pfeile), `rotateAxis` (`Q/E`), `fastPan` (`Shift`)
- `mouseNdc` (`vec2` in `[-1, +1]`), `mouseDeltaPx`, `wheelDelta`
- `lmbDown`, `rmbDown`, `mmbDown`, `lmbClicked` (nur wenn `< 5 px` Drag **und** `!hudUi_.WantsMouse()`!), `rmbClicked`
- `rotateBuildingPressed` (`R`), `buildMenuPressed` (`B`), `debugPressed` (`F3`), `pausePressed` (`Space`), `escapePressed` (`Esc`).

Dieses Struct wird nativ direkt in `MedievalApp` aus `SDL_PollEvent` + `SDL_GetKeyboardState(nullptr)` befüllt (`bgl::Input` existiert nur in der High-Level-Fassade `bgl::Engine`, nicht in `EngineCore`) und lässt sich im Browser 1:1 aus DOM-Pointer/Key-Events speisen.

---

## Verwandte Dokumente
- **Projektstruktur & Layering:** [00 – Masterplan](./00_masterplan_und_projektstruktur.md)
- **Rendering & Shader-Verträge:** [02 – Rendering-Pipeline](./02_webgpu_rendering_pipeline.md) · [WGSL Contracts](../engine/docs/WGSL_SHADER_CONTRACTS.md)
- **WASM-Konvergenz:** [ADR 0003 – `emdawnwebgpu` Unification](../engine/docs/ADR/0003-wasm-emdawnwebgpu-unification.md) · [Web Client README](../engine/web/README.md)
