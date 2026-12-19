# Offene Fragen & Bestätigung vor Start (`T01`)

> **Navigation:** [← Master-Übersicht](./Plan.md) · [Projektstruktur](./plan/00_masterplan_und_projektstruktur.md) · [Arbeitspakete (`T01`–`T14`)](./plan/07_implementierungsplan_arbeitspakete.md) · [Repository-Portal](./README.md)

Die **`bgl`-Engine (`engine/`, v1.6.0, C++23, SDL2 + Vulkan 1.3 / `wgpu-native` + Emscripten/WebGPU)** ist bereits sauber getrennt vom Spielordner **`game/`** im Repository integriert und verifiziert (`ctest` 6/6 grün, `engine/web/dist/bgl_engine.wasm` gebaut). Alle Pläne in [`plan/`](./plan/) sind auf diesen Stack sowie auf den **Fokus Native-SDL2 zuerst (mit Web-Ziel im Blick)** abgestimmt.

Bitte gib mir zu diesen 5 kurzen Punkten noch kurz dein Go (oder Änderungswünsche):

1. **Genre-Bestätigung:** Passt der Fokus auf das **Aufbau- & Siedlungsspiel** aus [`game/pics/`](./game/pics/) (Bäckerei, Windmühle, Wassermühle, Steinbruch, Steinmetz, Wege & Warentransport mit Schubkarren/Kisten)?
2. **Engine & Native-First-Fokus:** Einverstanden, direkt mit **SDL2** (bereits fest in `bgl::engine::EngineCore` integriert; GLFW ist per Engine-Architektur ausgeschlossen) als primäre Entwicklungsplattform zu starten und das Spiel über `game/` (`medieval_game` + plattformneutrales `medieval_sim`) für die spätere **Web/WASM**-Auslieferung vorzubereiten?
3. **Multiplayer vs. Singleplayer:** Bleiben wir beim **Singleplayer** (inkl. lokalem Speichern/Laden von `world_*.json`), oder soll später ein Koop-/Server-Modus bedacht werden?
4. **Asset-Erstellung:** Sollen wir die noch fehlenden Modelle aus [05_asset_spezifikation_fuer_ki.md](./plan/05_asset_spezifikation_fuer_ki.md) und [asset_beschreibung.md](./plan/asset_beschreibung.md) weiter über **Blender-Python-Skripte (`bpy`)** in `game/tools/assets/` erzeugen (**18 `.glb`-Modelle & 10 PNG-Texturen** liegen bereits validiert vor, siehe [assets.md](./plan/assets.md))?
5. **Startsignal:** Sollen wir nach deinem OK direkt **Arbeitspaket `T01`** (`game/CMakeLists.txt`, `medieval_sim`-Bibliothek, `medieval_game` & SDL2-Smoke-Start) umsetzen?
