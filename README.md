# Medieval Game („Dorf & Stein“)

[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue?style=flat)](https://en.cppreference.com/w/cpp/23)
[![Engine](https://img.shields.io/badge/Engine-bgl--Engine%20v1.6.0-0f766e?style=flat)](engine/README.md)
[![Backend](https://img.shields.io/badge/Backend-Vulkan%201.3%20%7C%20WebGPU-0284c7?style=flat)](https://gpuweb.github.io/gpuweb/)

**3D-Mittelalter-Aufbau- & Siedlungsspiel** auf Basis der klar gekapselten **`bgl`-Engine (`engine/`)** (`C++23`, `bgl::rhi` mit **Vulkan 1.3** & **WebGPU**, `SDL2`, `FastGltfLoader`, `bgl::ui::UiContext` Retained SDF-UI und `miniaudio` 3D-Audio).

- **Primärfokus:** Native Desktop-Version (**SDL2**) unter [`game/`](game/README.md)
- **Browser-Ziel:** Plattformneutrale Spielsimulation (`medieval_sim`) für Emscripten / WebGPU (`emdawnwebgpu`)

---

## Repository-Aufteilung (Engine vs. Game)

```text
medieval-game/
├── README.md                  # Dieses Projekt-Portal
├── Plan.md / Fragen.md        # Master-Übersicht & offene Startfragen
├── CMakeLists.txt             # Root-Build: add_subdirectory(engine) + add_subdirectory(game)
├── CMakePresets.json          # Native Presets (default, debug, asan, sanitizers, clang)
├── conanfile.py / conan.lock  # Gemeinsame Conan-2.x-Abhängigkeiten
├── Taskfile.yml               # Kurzbefehle (build, test, check-layering, validate-assets)
├── engine/                    # Gekapselte bgl-Engine (SDK, RHI, GPU, Scene, UI, Audio, Web, Tests)
├── game/                      # Spiel-Code (src/sim, src/render), Assets, Blender-Tools & Konzeptbilder
└── plan/                      # Vollständige Architektur-, Asset- & Umsetzungspläne (00..09)
```

---

## Dokumentations-Navigator

| Bereich | Einstieg | Inhalt |
| :--- | :--- | :--- |
| **Spiel & Pläne** | [`Plan.md`](Plan.md) · [`Fragen.md`](Fragen.md) | Gruppierter Einstieg in [`plan/00`–`09`](plan/00_masterplan_und_projektstruktur.md) & [`plan/asset_beschreibung.md`](plan/asset_beschreibung.md) |
| **Erster Prototyp** | [`plan/09_erster_prototyp.md`](plan/09_erster_prototyp.md) | Scope, Aufwand & Google-Modell-/Thinking-Effort-Empfehlung |
| **Game-Verzeichnis** | [`game/README.md`](game/README.md) | `game/src/{sim,render}`, `game/assets/`, `game/tools/`, `game/pics/` |
| **Engine-Doku & SDK** | [`engine/README.md`](engine/README.md) | Architektur, `bgl::App`/`Engine`/`gui`, WGSL-Verträge, ADRs & WebGPU-Client |

---

## Schnellstart (Build & Verifikation)

```bash
# 1. Abhängigkeiten installieren & konfigurieren
conan install . -s build_type=Release --build=missing --lockfile=conan.lock
cmake -B build/Release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=build/Release/generators/conan_toolchain.cmake -DBGL_BUILD_TESTING=ON

# 2. Kompilieren (oder per: task build)
cmake --build build/Release -j$(nproc)

# 3. Tests, Layering & Shader-Verträge prüfen (oder per: task test)
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest

# 4. Generierte Spiel-Assets validieren
node game/tools/validate_glb.mjs game/assets/models/*/*.glb
```
