# Medieval Game ("Dorf & Stein")

[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue?style=flat)](https://en.cppreference.com/w/cpp/23)
[![Version](https://img.shields.io/badge/Prototype-v0.4-amber?style=flat)](docs/game/GAME.md)
[![Engine](https://img.shields.io/badge/bgl--engine-v1.6.0-0ea5e9?style=flat)](docs/engine/ENGINE.md)
[![Backend](https://img.shields.io/badge/Backend-Vulkan%201.3%20%7C%20WebGPU-0284c7?style=flat)](https://gpuweb.github.io/gpuweb/)

A 3D medieval village-building and settlement simulation game powered by the embedded **`bgl` Engine (`engine/`)** (`C++23`, **Vulkan 1.3** / **WebGPU**, `SDL2`, `FastGltfLoader`, retained analytical SDF UI `bgl::ui`, and `miniaudio` 3D spatial audio).

*(The in-game UI title remains German: "Dorf & Stein".)*

---

## Features (`v0.4`)

- **Living Village Diorama:** `256×256 m` valley with 3-zone terrain relief (central village green, northeast orchard terrace, southern ridge, northwest quarry), winding river, millpond, mountain stream, and dynamic worn-in desire paths.
- **Economy & 5 Foods:** Production chains for timber/planks, stone/ashlar, ore/charcoal/tools, and wheat/flour/bread alongside **5 edible foods** (`Bread`, `Apples`, `Vegetables`, `Cheese`, `Fish`), a food-variety morale bonus, and a triggerable **Village Feast**.
- **Graphics & Animation:** Flicker-free camera-focused shadows (9-tap tent PCF), `AgX` tonemapping + HDR bloom, Fresnel/cubemap water with Beer-Lambert absorption, triplanar cliffs, GPU-instanced flora with wind and per-instance tinting, `0.18 s` crossfade skeletal animations, and staged growing construction sites.
- **Icon HUD & Telemetry:** Compact parchment-and-oak HUD (`1024×1024` icon atlas), live FPS counter, recipe inspector, and `[F3]` telemetry overlay.
- **Controls:** Full mouse/keyboard support plus native **PS5 DualSense** integration with haptics, close zoom down to `4.2 m`, and an `[F]` / `L3` over-the-shoulder villager camera.

---

## Repository Layout

```text
medieval-game/
├── README.md                  # Project overview & quickstart (this file)
├── flaws.md                   # Engine & graphics audit (RHI, pipeline, shaders, RT, core)
├── docs/                      # Consolidated documentation (Engine & Game)
│   ├── README.md              # Documentation index
│   ├── game/                  # Game architecture, Blender asset pipeline & prototype history
│   └── engine/                # bgl-engine handbook, API cheatsheet, WGSL contracts, ADRs & Web build
├── engine/                    # Self-contained bgl Engine (core, rhi, scene, gpu, ui, audio, web, tests)
├── games/                     # Game projects powered by bgl Engine
│   ├── medieval/              # Medieval settlement game (src/sim, src/render, assets, tools)
│   └── 3d-racer/              # 3D Arcade Racer prototype & specifications
├── CMakeLists.txt             # Root CMake project (engine + game)
├── CMakePresets.json          # Native presets (default, debug, asan, sanitizers, clang)
├── conanfile.py / conan.lock  # Pinned Conan 2.x dependencies
└── Taskfile.yml               # Task runner shortcuts (build, test, docs, check-layering, validate-assets)
```

---

## Build, Run & Verification

### Prerequisites
- `CMake` (≥ 3.28), `Ninja`, `Conan` 2.x, and a C++23 compiler (`GCC` / `Clang`)
- Optional for asset, shader, and documentation workflows: `Node.js`, `Python 3`, `Blender 5.x`, `Doxygen` + `Graphviz`

### Configure, Build & Launch (Native Release)

```bash
# 1. Install dependencies from the lockfile and configure CMake
conan install . -s build_type=Release --build=missing --lockfile=conan.lock
cmake -B build/Release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=build/Release/generators/conan_toolchain.cmake -DBGL_BUILD_TESTING=ON

# 2. Build (or simply run: task build)
cmake --build build/Release -j$(nproc)

# 3. Launch the game
./build/Release/medieval_game
```

### Tests, Validation & API Docs

```bash
# Unit tests, layering enforcement & WGSL shader sync check
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest

# Validate all generated .glb assets
node games/medieval/tools/validate_glb.mjs games/medieval/assets/models/*/*.glb

# Generate unified Doxygen + Graphviz HTML docs (build/docs/html/index.html)
task docs
```

Useful `Taskfile.yml` shortcuts: `task build`, `task test`, `task test-web`, `task check-layering`, `task check-shaders`, `task validate-assets`, `task format`, `task lint`, `task docs`, `task ci-quick`, `task ci`.

### Controls (Quick Reference)
- **Camera:** `WASD` / Arrow keys (pan), `Q`/`E` or `RMB`/`MMB` drag (orbit/tilt), scroll wheel (zoom `4.2 m – 56 m`), `[F]` (over-the-shoulder villager camera)
- **Building & Tools:** `[B]` (build menu), `[R]` (rotate), `[X]` (demolish), `LMB` (select/place), `RMB` / `ESC` (cancel)
- **System:** `Space` (pause), `[F3]` (telemetry), `[F5]` / `[F9]` (save/load), `[H]` (photo mode)
- **PS5 DualSense:** Left stick (pan), right stick (orbit), `L2`/`R2` (zoom), `Cross` (confirm + haptics), `Circle` (back), `Square` (rotate), `Triangle` (build menu), `L3` (shoulder camera), `D-Pad Up/Down` (game speed), `Options` (pause)

---

## Documentation

All further documentation is consolidated under [`docs/`](docs/README.md).
