# 3D-Mittelalter-Siedlungsspiel („Dorf & Stein“) – Master-Übersicht

> **Navigation:** [Repository-Portal](./README.md) · [Offene Fragen](./Fragen.md) · [Game-Übersicht](./game/README.md) · [Engine-Doku](./engine/README.md) · [Engine-Architektur](./engine/docs/ARCHITECTURE.md) · [Agent-Richtlinien](./engine/AGENT_INSTRUCTIONS.md)

Die komplette Spezifikation befindet sich modular im Ordner [`plan/`](./plan/), visuell abgestimmt auf die Konzeptbilder in [`game/pics/`](./game/pics/) (lebendiges Mittelalter-Aufbau- & Siedlungsspiel im Stil von *Die Siedler* / *Foundation*).

Als technische Basis dient die im Unterordner [`engine/`](./engine/) gekapselte **`bgl`-Engine (v1.6.0, C++23)**:
- **Primärfokus (Phase A–D):** Native Desktop-Version (`game/src/`, Target `medieval_game`) mit **SDL2** + RHI (**Vulkan 1.3** / **`wgpu-native`**), **`bgl::ui::UiContext`** (Retained SDF-UI mit FreeType 2 / HarfBuzz) und **`bgl::audio::SoundEngine`** (`miniaudio` 3D Spatial Audio).
- **Browser-Ziel (Phase E):** Plattformneutrale Spielsimulation (`game/src/sim/`, `medieval_sim`) + Web-Auslieferung über **Emscripten / WebGPU (`emdawnwebgpu` / `engine/web/`)** mit HTML5-HUD & Web Audio API.

---

## Dokument-Index (`plan/`, thematisch gruppiert)

### Gruppe A – Fundament, Build & Systemarchitektur
| Datei | Inhalt |
|---|---|
| [00_masterplan_und_projektstruktur.md](./plan/00_masterplan_und_projektstruktur.md) | Verbindliche Baseline (`C++23` + `bgl`-Engine, Conan 2.x, CMake/Ninja, SDL2 + WebGPU/WASM), Layering-Regeln & exakter Dateibaum |
| [01_architektur_wasm_host.md](./plan/01_architektur_wasm_host.md) | Dual-Target-Architektur (`game/src/` `medieval_game` auf `EngineCore` nativ mit SDL2 ↔ `medieval::sim` ↔ Browser-WASM/WebGPU) |

### Gruppe B – Rendering, Welt & Gameplay-Simulation
| Datei | Inhalt |
|---|---|
| [02_webgpu_rendering_pipeline.md](./plan/02_webgpu_rendering_pipeline.md) | Nutzung von `bgl::gpu` (`PipelineManager`, `ShadowPass`, `Skybox`, `PostProcessPass`, `Weather`) + Terrain/Water/Selection-Ring-Erweiterungen + SPIR-V-Sync |
| [03_welt_terrain_und_physik.md](./plan/03_welt_terrain_und_physik.md) | `256×256 m` Tal mit Fluss & Steinbruch-Hang, dynamische Splatmap, `bgl::core::Ray`/Heightmap-Picking, A\*-`NavGrid`, JSON-Schemas |
| [04_gameplay_ecs_und_systeme.md](./plan/04_gameplay_ecs_und_systeme.md) | Produktionsketten (Holz, Stein, Weizen→Mehl→Brot), C++23-`SettlementWorld`, Siedler-Transport-FSM, RTS-Kamera & Bau-/Straßenmodus |

### Gruppe C – Assets, UI & Audio
| Datei | Inhalt |
|---|---|
| [05_asset_spezifikation_fuer_ki.md](./plan/05_asset_spezifikation_fuer_ki.md) | `.glb`-Standards (`FastGltfLoader`), Socket-Rigging (`socket_carry` + Attachment-Matrix), Budgets, `asset_template.py` & `validate_glb.mjs` |
| [asset_beschreibung.md](./plan/asset_beschreibung.md) | **Detail-Katalog aller 27 Basis-/Deko-Assets** aus [`game/pics/`](./game/pics/): exakte Hex-Farben, PBR-Werte & `medieval_kit.py` |
| [assets.md](./plan/assets.md) | **Aktueller Asset-Produktionsstatus:** Übersicht über die **18 / 29** validierten `.glb`-Modelle, **10** PNG-Texturen & `ingame_preview.png` |
 ex
| [06_ui_hud_und_audio.md](./plan/06_ui_hud_und_audio.md) | `UiSnapshot`/`UiCommand`-Vertrag, natives `bgl::ui::UiContext`-HUD & `miniaudio` 3D-Sound + Web-HUD & Web Audio API (`PannerNode`) |

### Gruppe D – Umsetzung, Prototyp & Erweiterungsideen
| Datei | Inhalt |
|---|---|
| [07_implementierungsplan_arbeitspakete.md](./plan/07_implementierungsplan_arbeitspakete.md) | 14 atomare Arbeitspakete (**`T01`–`T14`**) auf Basis der vorhandenen `bgl`-Engine inkl. Verifikationskommandos |
| [08_ideen_und_konzepte.md](./plan/08_ideen_und_konzepte.md) | Ideen zu Regen-Pfützen, GPU-instanzierter Flora, Produktionsketten-Linien, Hühner/Karren-Wuselfaktor & `bpy`-Kitbashing |
| [09_erster_prototyp.md](./plan/09_erster_prototyp.md) | **Erster Prototyp v0.1 („Dorf-Diorama“):** Scope (`P01`–`P07`), `P01`-Basis getaggt als `0.1-p01` |
| [10_prototyp_v02_interaktive_siedlung.md](./plan/10_prototyp_v02_interaktive_siedlung.md) | **Interaktiver Prototyp v0.2 („Lebendige Siedlung“):** **52 `.glb`-Assets** (`18` + `34` neue), Baustellen, 5 Produktionsketten, 4 Siedler-Rollen, Dorftiere (`chicken`/`sheep`), A\*-Logistik, Upgrades, Warn-Badges, Save/Load & 3D-Audio (`V2-01`–`V2-10`) |
| [11_landschafts_konzept.md](./plan/11_landschafts_konzept.md) | **Landschafts-Konzept (`game/pics/`):** Tal-Relief, Terrassen-Steinbruch, Bach & Teich, Live-Sculpting, `terrain.wgsl`-Look & JSON-Persistenz |
| [12_prototyp_v03_grafik_natur_npcs_performance.md](./plan/12_prototyp_v03_grafik_natur_npcs_performance.md) | **Prototyp v0.3 („Grafik, NPCs & Performance“):** Camera-Focused Shadows, `512×512` Splatmap + Kontakt-AO, Blattkarten-Bäume, komplett neue NPC-Meshes/Texturen + geerdete `WalkPush`-Schubkarre & Außen-Werkbänke, Static/Dynamic-`Quadtree`, Animation-LOD, `LOD 0..3` & `GpuCuller` (`V3-01`–`V3-09`) |
| [13_prototyp_v04_ui_grafik_animation_food_level.md](./plan/13_prototyp_v04_ui_grafik_animation_food_level.md) | **Prototyp v0.4 („Pic-Qualität, Bloom, realistisches Wasser, Terrain-Höhen, Icon-UI, 5 Speisen, Nahzoom & PS5-Controller“):** Flimmerfreies Shadow-PCF, warmer Multi-Mip-HDR-Bloom, Fresnel/Skybox-Wasser mit Tiefenabsorption & Schaum, 3-Zonen-Terrainrelief mit Triplanar-Fels & Hangrampen, Animation-Crossfade + 400+ Bäume/Flora, texturiertes Icon-HUD (~85 % weniger Text), **5 essbare Ressourcen** (`Brot`, `Äpfel`, `Gemüse`, `Käse`, `Fisch`), Nahzoom bis `4.2 m` & volle PS5 DualSense Steuerung (`V4-01`–`V4-09`) |

---

## Offene Fragen & Nächster Schritt
Siehe [Fragen.md](./Fragen.md) – die `bgl`-Engine ist bereits integriert, gebaut und per `ctest` verifiziert. Nach deiner kurzen Bestätigung starten wir direkt mit **`T01`** in [07_implementierungsplan_arbeitspakete.md](./plan/07_implementierungsplan_arbeitspakete.md).
