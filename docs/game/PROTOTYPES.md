# Prototypen-Historie (`v0.1` – `v0.4`)

> [← Dokumentations-Index](../README.md) · [Aktuelle v0.4-Spezifikation](V04_SPEC.md)

## Meilensteine (Git-Tags)

- **`0.1-p01` / `0.1` — Grundgerüst & Dorf-Diorama:**
  Trennung `medieval_sim` / `medieval_game`, `256×256`-Terrain, erstes Dorf-Layout, Bäckerei/Mühlen-Ketten, grundlegende Kamera & Shader-Pipeline.
- **`0.2` — Interaktive Siedlung:**
  52 `.glb`-Assets, Baustellen-System, 5 Produktionsketten, 4 Siedler-Rollen, Dorftiere (`chicken`, `sheep`, `pig`), A\*-Logistik, Gebäude-Upgrades, Warn-Badges, Save/Load (`world_save.json`) und 3D-Audio.
- **`0.3` — Grafik, NPCs & Performance:**
  Camera-Focused Shadows, `512×512` Splatmap + Kontakt-AO, Blattkarten-Bäume, überarbeitete NPC-Meshes + `WalkPush`-Schubkarre, Static/Dynamic-`Quadtree`, Animation-LOD, `LOD 0..3` und GPU-Instancing-Sektoren.
- **`0.4` — Rendering-Qualität, Core-Engine-Upgrades, Icon-UI, 5 Speisen & DualSense:**
  - **Core-Engine & Performance:** Flimmerfreie `LOD1`-Schatten mit Wind-Sync & Alpha-Fast-Path, 3×3-GTAO-Blur, `lights[32]` Frustum-Culling, `depthReadOnly`-Transparent-Pass, bedingter `OpaqueSnapshot`, `64B` Per-Instance-Tint/Windphase, `IsZeroScale()`-Early-Outs, allokationsfreies `SceneNode::UpdateTransforms` und `0 B` A\*-Scratch.
  - **Grafik & Animation:** HDR-Bloom + `AgX`-Tonemapping, Abend-Glühwürmchen, Beer-Lambert-/Fresnel-/Cubemap-Wasser, 3-Zonen-Terrain + Triplanar-Klippen + Trampelpfade, `0.18s` Animation-Crossfade + 4 neue Clips + wachsende Baustellen.
  - **Gameplay & Steuerung:** Pergament-&-Eiche-Icon-HUD (`ui_icons_atlas.png`) mit Live-FPS-Zähler, 5 essbare Ressourcen (`Bread`, `Apples`, `Vegetables`, `Cheese`, `Fish`) + Dorffest (`TriggerFeast`), Nahzoom (`4.2 m`), Schulter-Kamera (`[F]`/`L3`) und PS5 DualSense mit Haptik.
