# Documentation — Medieval Game ("Dorf & Stein") & `bgl` Engine

> [← Back to Project README](../README.md) · [Engine & Graphics Audit (`flaws.md`)](../flaws.md)

The repository documentation is intentionally consolidated into **8 Markdown files**:

| Document | Contents |
| :--- | :--- |
| [`README.md`](../README.md) | Project overview, feature summary, build/test instructions, and controls |
| [`docs/README.md`](README.md) | Documentation index (this file) |
| [`flaws.md`](../flaws.md) | Comprehensive engine & graphics audit (RHI, pipeline, shaders, RT, core) with recommendations & roadmap |
| [`game/GAME.md`](game/GAME.md) | Game architecture (`sim/` vs `render/`), Blender asset pipeline & prototype history (`v0.1`–`v0.4`) |
| [`engine/ENGINE.md`](engine/ENGINE.md) | `bgl` Engine handbook: architecture, getting started, API cheatsheet, WGSL contracts, ADRs & roadmap |
| [`engine/WEB_BUILD.md`](engine/WEB_BUILD.md) | Browser WebGPU & Emscripten / WASM (`emdawnwebgpu`) runtime guide |
| [`engine/CHANGELOG.md`](engine/CHANGELOG.md) | Release history of the `bgl` Engine |
| [`engine/AGENT_INSTRUCTIONS.md`](engine/AGENT_INSTRUCTIONS.md) | Engineering, coding-standard & module-layering directives for contributors and automated agents |

To build the unified HTML API documentation (covering both `engine/` and `game/` plus all Markdown guides above) via Doxygen + Graphviz:

```bash
task docs
# Output: build/docs/html/index.html
```
