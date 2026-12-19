# Dokumentation — Medieval Game („Dorf & Stein“) & `bgl`-Engine

> [← Zurück zur Projekt-README](../README.md)

Alle Markdown-Dokumente des Repositories liegen gebündelt unter `docs/`.

## Spiel (`docs/game/`)
| Dokument | Inhalt |
| :--- | :--- |
| [ARCHITECTURE.md](game/ARCHITECTURE.md) | Dual-Target-Architektur (`sim/` vs `render/`), Terrain, NavGrid, Wasser, Kamera & HUD |
| [ASSETS.md](game/ASSETS.md) | `.glb`-Standards, Blender-`bpy`-Pipeline, Validator & Asset-Bestand |
| [PROTOTYPES.md](game/PROTOTYPES.md) | Konsolidierte Historie von `v0.1` bis `v0.4` & Engine/Grafik-Audit |
| [V04_SPEC.md](game/V04_SPEC.md) | Detaillierte technische Spezifikation von Prototyp `v0.4` |

## Engine (`docs/engine/`)
| Dokument | Inhalt |
| :--- | :--- |
| [ARCHITECTURE.md](engine/ARCHITECTURE.md) | Modul-Architektur der `bgl`-Engine (`core`, `rhi`, `scene`, `gpu`, `ui`, `audio`, `engine`) |
| [GETTING_STARTED.md](engine/GETTING_STARTED.md) | Einstieg, Build-Optionen & erste Schritte mit der Engine |
| [CHEATSHEET.md](engine/CHEATSHEET.md) | API-Kurzreferenz für App, Kamera, UI & Renderer |
| [WGSL_SHADER_CONTRACTS.md](engine/WGSL_SHADER_CONTRACTS.md) | Verbindliche Uniform-, BindGroup- & Vertex-Layouts (`pbr.wgsl`, `shadow.wgsl`, etc.) |
| [WEB_BUILD.md](engine/WEB_BUILD.md) | Emscripten / WebGPU (`emdawnwebgpu`) Browser-Build |
| [ROADMAP.md](engine/ROADMAP.md) · [CHANGELOG.md](engine/CHANGELOG.md) | Engine-Entwicklungsstand & Änderungen |
| [ADR/](engine/ADR/0001-rhi-generational-handles.md) | Architecture Decision Records (`0001`–`0003`) |
| [AGENT_INSTRUCTIONS.md](engine/AGENT_INSTRUCTIONS.md) | Entwicklungs- & Layering-Regeln für automatisierte Agents |
