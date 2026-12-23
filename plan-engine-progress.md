# Engine Cleanup & Reusability Progress

Referenz: [plan-engine-cleanup.md](plan-engine-cleanup.md)

## Phase 1: Core-, Audio- & Scene-Basistools
- [x] 1.1 `Vfs::FindProjectRoot`, `Vfs::MountProjectDefaults`, `NetworkUri.cpp` VFS-Schema-Auflösung, `SoundEngine.cpp` VFS-Pfadauflösung (`PreloadSound`, `PlaySoundInternal`, `CrossfadeMusic`)
- [x] 1.2 `bgl::core::FileWatcher` (`engine/src/core/FileWatcher.hpp/.cpp`, `engine/CMakeLists.txt`)
- [x] 1.3 `bgl::core::FrameStats` (`engine/src/core/FrameStats.hpp`)
- [x] 1.4 `TextureDecoder::EncodePNG` & `SavePNG` (`engine/src/scene/TextureDecoder.hpp/.cpp`)
- [x] 1.5 `SceneNode::WorldPosition`, `FindByName`, `AttachChild`, `Scene::DetachNode` (`engine/src/scene/Scene.hpp/.cpp`)
- [ ] 1.6 Phase-1-Gate (`check_layering.py`, `bgl_unit_tests`, `ctest`) — läuft

## Phase 2: Input, Gamepad & `InputActionMap`
- [ ] 2.1 `InputTypes.hpp`, fehlende `Key`-Codes, `InputState` Sub-Frame-Latch & `FOCUS_LOST`-Fix
- [ ] 2.2 Zentrales `Gamepad` in `bgl::Input` & `EngineCore`
- [ ] 2.3 `bgl::core::InputActionMap`
- [ ] 2.4 Unit-Tests & Phase-2-Gate

## Phase 3: `PrefabLibrary` & `SubtreeAnimator`
- [ ] 3.1 `bgl::scene::PrefabLibrary`
- [ ] 3.2 `bgl::scene::SubtreeAnimator`
- [ ] 3.3 `test_prefab_library.cpp` & Phase-3-Gate

## Phase 4: Engine-Runtime, App-Shell, CLI & Screenshots
- [ ] 4.1 `CommonCliOptions`
- [ ] 4.2 `EngineCore`: `PumpPlatformEvents`, HiDPI-Resize, `SaveScreenshot`, `LoadSpriteTexture`, `Run`, `Shutdown`-Fix
- [ ] 4.3 `EngineImpl`, `Engine.cpp`, `App.cpp` entduplizieren
- [ ] 4.4 `asset_inspector` anbinden
- [ ] 4.5 Tests & Phase-4-Gate

## Phase 5: Shaders, `GraphicsPipelineBuilder`, `GpuTextureUtils`, `SelectionRingPass`, `RibbonTrailPass`
- [ ] 5.1 `ShaderManager` Multi-Dir, VFS, externes `.spv`, `std::to_array`
- [ ] 5.2 `compile_shaders_spirv.mjs` generalisieren
- [ ] 5.3 `GraphicsPipelineBuilder` & `GpuTextureUtils` (sRGB-Mip-Fix)
- [ ] 5.4 `SelectionRingPass` & `RibbonTrailPass`
- [ ] 5.5 `terrain.wgsl` & `water.wgsl` nach `games/medieval/src/render/shaders/` verschieben
- [ ] 5.6 Tests & Phase-5-Gate

## Phase 6: UI-Helfer, Theme-Presets & `UiLoadingOverlay`
- [ ] 6.1 `UiContext::ProjectWorldToScreen` & `ComputeGridIconUv`
- [ ] 6.2 `UiThemePreset` & `ApplyThemePreset`
- [ ] 6.3 `UiLoadingOverlay`
- [ ] 6.4 Tests & Phase-6-Gate

## Phase 7: Migration `games/3d-racer`
- [ ] 7.1 `CMakeLists.txt` & Cleanup (`PNG::PNG`, `ShaderLoader.hpp`, `compile_racer_shaders.mjs`, `ConfigHotReload`)
- [ ] 7.2 `main.cpp` & `RacerApp` (`CommonCliOptions`, `Vfs`, `FileWatcher`, `PumpPlatformEvents`, `Input`, `SaveScreenshot`)
- [ ] 7.3 `RacerPrefabManager` -> `PrefabLibrary`
- [ ] 7.4 `SkidmarkPass` -> `RibbonTrailPass`, Passes -> `GraphicsPipelineBuilder` & `ShaderManager` & `rhi::Unique*`
- [ ] 7.5 `RacerHud` -> `UiThemePreset`, `ProjectWorldToScreen`, `UiLoadingOverlay`
- [ ] 7.6 Phase-7-Gate

## Phase 8: Migration `games/medieval` & End-Aufräumen
- [ ] 8.1 `CMakeLists.txt` & `main.cpp`
- [ ] 8.2 `MedievalApp` (`Vfs`, `PumpPlatformEvents`, `SaveScreenshot`, `bgl::Input`, `DetachNode`)
- [ ] 8.3 `PrefabRegistry`, `FloraSystem`, `VillagerAnim` -> `PrefabLibrary`, `SubtreeAnimator`, `LoadSpriteTexture`
- [ ] 8.4 `Overlay3D` -> `SelectionRingPass`, `TerrainPass`/`WaterPass` -> `GraphicsPipelineBuilder` & `GpuTextureUtils`
- [ ] 8.5 `GameHud` -> `UiThemePreset`, `ProjectWorldToScreen`, `ComputeGridIconUv`, `FrameStats`
- [ ] 8.6 `Handle.hpp` deprecate, `check_layering.py`, `Taskfile.yml`, Docs
- [ ] 8.7 Finales Gesamt-Gate
