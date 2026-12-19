# bgl Engine (v1.6.0)

[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue?style=flat)](https://en.cppreference.com/w/cpp/23)
[![Backend](https://img.shields.io/badge/Backend-Vulkan%201.3%20%7C%20WebGPU-0284c7?style=flat)](https://gpuweb.github.io/gpuweb/)
[![Changelog](https://img.shields.io/badge/Changelog-v1.0.0_%E2%86%92_v1.6.0-d97706?style=flat)](CHANGELOG.md)

> **Navigation:** [← Repository-Portal](../README.md) · [Game-Übersicht](../game/README.md) · [Medieval Game Plan](../Plan.md)

Modulare C++23 3D-Engine auf Basis eines backend-agnostischen RHI (`bgl::rhi`) mit **Vulkan 1.3** (`vulkan.hpp` + VMA) und **WebGPU** (`wgpu-native` nativ / `--use-port=emdawnwebgpu` für WASM). Bietet glTF-2.0/2.1-PBR, HDR-IBL, Forward+-Clustered-Lighting, 2048²-PCF-Schatten, Post-Processing (GTAO, Bloom, Auto-Exposure, SSR, DoF, Khronos PBR Neutral/AgX/ACES), Retained-Mode-SDF-UI (`bgl::gui` mit FreeType 2 & HarfBuzz) sowie `miniaudio` 3D Spatial Audio hinter einer backend-freien Public-API (`#include <bgl/bgl.hpp>`).

---

## Engine-Dokumentation (`engine/docs/`)

| Dokument | Thema | Link |
| :--- | :--- | :--- |
| **Getting Started** | Build, Samples, CMake-Integration & CTest | [`docs/GETTING_STARTED.md`](docs/GETTING_STARTED.md) |
| **Engine Cheatsheet** | Kompakte `<bgl/bgl.hpp>`-Snippets (`App`, `Entity`, `gui`) | [`docs/CHEATSHEET.md`](docs/CHEATSHEET.md) |
| **Engine Architecture** | Modul-Layering (`core` → `rhi` → `scene`/`gpu`/`ui`/`audio` → `engine`) | [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) |
| **Agent Instructions** | Verbindliche C++23-, Speicher-, Layering- & Conan-Regeln | [`AGENT_INSTRUCTIONS.md`](AGENT_INSTRUCTIONS.md) |
| **WGSL Shader Contracts** | `@group`/`@binding`-Layouts, Alignment & Farbräume | [`docs/WGSL_SHADER_CONTRACTS.md`](docs/WGSL_SHADER_CONTRACTS.md) |
| **ADRs & Roadmap** | Generational Handles, HDR/sRGB Parity, `emdawnwebgpu` & Roadmap | [`ADR 0001`](docs/ADR/0001-rhi-generational-handles.md) · [`ADR 0002`](docs/ADR/0002-color-space-and-depth-conventions.md) · [`ADR 0003`](docs/ADR/0003-wasm-emdawnwebgpu-unification.md) · [`ROADMAP`](docs/ROADMAP.md) |
| **Web Runtime** | ES2022 WebGPU-Client, WGSL-Pipeline & `bgl_engine.wasm` | [`web/README.md`](web/README.md) |
| **Changelog** | Release-Historie `v1.0.0` → `v1.6.0` | [`CHANGELOG.md`](CHANGELOG.md) |

---

## Verzeichnisstruktur (`engine/`)

```text
engine/
├── CMakeLists.txt             # Targets: bgl_core, bgl_rhi, bgl_gpu, bgl_scene, bgl_ui, bgl_audio, bgl_engine, asset_inspector, samples, tests
├── VERSION / LICENSE / Doxyfile / lsan.supp / AGENT_INSTRUCTIONS.md / CHANGELOG.md
├── include/bgl/               # Öffentliches C++23-SDK (<bgl/bgl.hpp>)
├── src/                       # core/, rhi/, gpu/ (+ shaders/ + spirv/), scene/, ui/, audio/, engine/, wasm/
├── third_party/wgpu-native/   # Native WebGPU-Runtime
├── tools/asset_inspector/     # Engine-Asset-Inspektor (asset_inspector)
├── samples/                   # 01_hello_engine, 02_entities_and_lights, 03_sprites_and_billboards
├── tests/                     # GoogleTest-Suite (bgl_unit_tests), WebGPU/Web-Unit-Tests & Browser E2E
├── scripts/                   # check_layering.py, check_shader_sync.py, compile_shaders_spirv.mjs, build_wasm.sh, serve_web.py
├── profiles/ & docker/        # Conan-Profile & CI-Container
├── assets/                    # Test-Fixtures (ToyCar.glb, RobotExpressive.glb, Soldier.glb, fonts/)
└── web/                       # Browser-WebGPU-Client & bgl_engine.wasm
```

---

## Verifikation & Werkzeuge (im Repo-Root ausführen)

```bash
# Layering & Shader-Verträge prüfen
python3 engine/scripts/check_layering.py
python3 engine/scripts/check_shader_sync.py

# Native Tests + Asset-Inspektor
ctest --test-dir build/Release --output-on-failure -E BrowserE2ETest
(cd engine && ../build/Release/asset_inspector --asset assets/ToyCar.glb)

# WASM-Modul & Web-Client testen
bash engine/scripts/build_wasm.sh
(cd engine && node tests/test_web_unit.js && node tests/test_webgpu_path.js)
```
