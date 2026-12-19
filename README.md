# Medieval Game („Dorf & Stein“)

[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue?style=flat)](https://en.cppreference.com/w/cpp/23)
[![Version](https://img.shields.io/badge/Prototype-v0.4-amber?style=flat)](docs/game/PROTOTYPES.md)
[![Backend](https://img.shields.io/badge/Backend-Vulkan%201.3%20%7C%20WebGPU-0284c7?style=flat)](https://gpuweb.github.io/gpuweb/)

3D-Mittelalter-Aufbau- und Siedlungsspiel auf Basis der integrierten **`bgl`-Engine (`engine/`)** (`C++23`, **Vulkan 1.3** / **WebGPU**, `SDL2`, `FastGltfLoader`, Retained SDF-UI `bgl::ui` und `miniaudio` 3D-Audio).

---

## Features (`v0.4`)

- **Lebendiges Dorf-Diorama:** `256×256 m` Tal mit 3-Zonen-Relief (Dorfplatz, NO-Obstterrasse, Südrücken, NW-Steinbruch), Bachlauf, Mühlteich, Gebirgsbach und dynamischen Trampelpfaden.
- **Wirtschaft & 5 Speisen:** Produktionsketten für Holz, Stein, Erz/Kohle/Werkzeug, Weizen/Mehl/Brot sowie **5 essbare Ressourcen** (`Brot`, `Äpfel`, `Gemüse`, `Käse`, `Fisch`), Nahrungsvielfalt-Moralbonus und auslösbares **Dorffest**.
- **Grafik & Animation:** Flimmerfreie Camera-Focused Shadows (9-Tap-Tent-PCF), `AgX`-Tonemapping + HDR-Bloom, Fresnel-/Cubemap-Wasser mit Beer-Lambert-Absorption, Triplanar-Klippen, GPU-instanzierte Flora mit Wind & Per-Instance-Tint, `0.18s` Crossfade-Skelettanimationen und wachsende Baustellen.
- **Icon-HUD & Telemetrie:** Kompaktes Pergament-&-Eiche-HUD (`1024×1024` Icon-Atlas), Live-FPS-Anzeige und `[F3]`-Telemetrie.
- **Steuerung:** Maus/Tastatur sowie nativer **PS5 DualSense**-Support inkl. Haptik, Nahzoom bis `4.2 m` und `[F]`/`L3`-Schulterkamera.

---

## Repository-Struktur

```text
medieval-game/
├── README.md                  # Projekt-Einstieg (diese Datei)
├── docs/                      # Gesamte Dokumentation (Engine & Game)
│   ├── README.md              # Dokumentations-Index
│   ├── game/                  # Spiel-Architektur, Assets, Prototypen-Log & v0.4-Spec
│   └── engine/                # Engine-Architektur, Cheatsheet, Shader-Verträge, ADRs & Web-Build
├── engine/                    # Gekapselte bgl-Engine (core, rhi, scene, gpu, ui, audio, web, tests)
├── game/                      # Spiel-Code (src/sim, src/render), Assets, Blender-Tools & Konzeptbilder
├── CMakeLists.txt             # Root-CMake (engine + game)
├── CMakePresets.json          # Native Presets (default, debug, asan, sanitizers, clang)
├── conanfile.py / conan.lock  # Conan-2.x-Abhängigkeiten
└── Taskfile.yml               # Task-Kurzbefehle (build, test, check-layering, validate-assets)
```

---

## Build, Start & Tests

### Voraussetzungen
- `CMake` (≥ 3.28), `Ninja`, `Conan` 2.x, C++23-Compiler (`GCC` / `Clang`)
- Optional für Asset-/Shader-Checks: `Node.js`, `Python 3`, `Blender 5.x`

### Kompilieren & Starten (Native Release)

```bash
# 1. Abhängigkeiten installieren & CMake konfigurieren
conan install . -s build_type=Release --build=missing --lockfile=conan.lock
cmake -B build/Release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=build/Release/generators/conan_toolchain.cmake -DBGL_BUILD_TESTING=ON

# 2. Bauen (oder: task build)
cmake --build build/Release -j$(nproc)

# 3. Spiel starten
./build/Release/medieval_game
```

### Tests & Validierung

```bash
# Unit-Tests, Layering-Check & Shader-Sync-Check
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest

# Alle .glb-Modelle validieren
node game/tools/validate_glb.mjs game/assets/models/*/*.glb
```

### Steuerung (Kurzübersicht)
- **Kamera:** `WASD` / Pfeiltasten (Bewegen), `Q`/`E` oder `RMB`/`MMB` (Drehen/Neigen), Mausrad (Zoom `4.2 m – 56 m`), `[F]` (Siedler-Schulterkamera)
- **Bauen & Werkzeuge:** `[B]` (Baumenü), `[R]` (Drehen), `[X]` (Abriss), `LMB` (Auswählen/Platzieren), `RMB` / `ESC` (Abbrechen)
- **System:** `Leertaste` (Pause), `[F3]` (Telemetrie), `[F5]` / `[F9]` (Speichern/Laden), `[H]` (Foto-Modus)
- **PS5 DualSense:** Linker Stick (Bewegen), Rechter Stick (Orbit), `L2`/`R2` (Zoom), `Kreuz` (Klick + Haptik), `Kreis` (Zurück), `Viereck` (Drehen), `Dreieck` (Baumenü), `L3` (Schulterkamera), `D-Pad Hoch/Runter` (Spieltempo), `Options` (Pause)

---

## Dokumentation

Alle weiterführenden Dokumente befinden sich gesammelt unter [`docs/`](docs/README.md).
