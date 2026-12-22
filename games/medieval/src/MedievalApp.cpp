/**
 * @file MedievalApp.cpp
 * @brief Interactive settlement runtime v0.4 (HDR bloom, water, relief, crossfade anims, icon HUD, 5 foods, DualSense).
 */
#include "MedievalApp.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include "engine/InputBackend.hpp"
#include "gpu/ShaderManager.hpp"
#include "sim/Picking.hpp"
#include <SDL2/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <png.h>
#include <sstream>

namespace medieval {

namespace {

std::filesystem::path ResolveShaderDirectory() {
    namespace fs = std::filesystem;
    const fs::path direct{"engine/src/gpu/shaders"};
    if (fs::exists(direct))
        return direct;
    const fs::path parent{"../engine/src/gpu/shaders"};
    if (fs::exists(parent))
        return parent;
    return direct;
}

void ToggleFollowVillager(sim::SettlementWorld& world) {
    world.followVillager = !world.followVillager;
    if (world.followVillager && !world.selectedVillagerId && !world.GetVillagers().empty()) {
        world.selectedVillagerId = world.GetVillagers().front().id;
    }
}

void UpdateEveningLanterns(bgl::scene::Scene& scene, float timeOfDay) {
    float eveningFactor{0.0f};
    if (timeOfDay >= 17.0f) {
        eveningFactor = std::clamp((timeOfDay - 17.0f) / 2.0f, 0.0f, 1.0f);
    } else if (timeOfDay <= 7.0f) {
        eveningFactor = std::clamp((7.0f - timeOfDay) / 2.0f, 0.0f, 1.0f);
    }
    const float range{eveningFactor > 0.01f ? 10.0f : 0.001f};
    for (auto& pl : scene.lights) {
        if (pl.name == "lantern_light") {
            pl.intensity = 4.5f * eveningFactor;
            pl.range = range;
        }
    }
}

std::string ReadFileText(std::string_view relPath) {
    const std::string resolved{render::ResolveAssetPath(relPath)};
    auto bytes{bgl::core::NetworkFetcher::FetchSync(resolved)};
    if (!bytes)
        return {};
    return std::string{reinterpret_cast<const char*>(bytes->data()), bytes->size()};
}

std::string_view PrefabForVillager(const sim::VillagerEntity& v) noexcept {
    switch (v.role) {
    case sim::VillagerRole::Builder:
        return "villager_builder";
    case sim::VillagerRole::Baker:
        return "villager_baker";
    case sim::VillagerRole::Farmer:
        return "villager_farmer";
    default:
        return (v.id % 2u == 1u) ? "villager_woman" : "villager";
    }
}

} // namespace

MedievalApp::MedievalApp() = default;

MedievalApp::~MedievalApp() {
    Shutdown();
}

bgl::core::Result<void> MedievalApp::Initialize(const MedievalAppConfig& config) {
    appConfig_ = config;
    bgl::gpu::ShaderManager::Instance().SetShaderDirectory(ResolveShaderDirectory());

    bgl::engine::EngineCoreConfig coreCfg{};
    coreCfg.width = config.width;
    coreCfg.height = config.height;
    coreCfg.sampleCount = 1; // Use FXAA post-process instead of 4x MSAA on integrated GPUs
    coreCfg.windowTitle = "Dorf & Stein — Lebendige Siedlung v0.3";
    coreCfg.backend = config.backend;
    coreCfg.headless = config.headless;
    coreCfg.enableValidation = config.enableValidation;

    if (auto res{EngineCore::Initialize(coreCfg)}; !res) {
        return res;
    }

    pipelineManager_.SetEnvironmentPreset(bgl::gpu::EnvironmentPreset::MediterraneanCourtyard);
    pipelineManager_.SetRayTracingEnabled(false);
    pipelineManager_.SetLodEnabled(true);
    pipelineManager_.SetAutoLodEnabled(true);
    pipelineManager_.SetLodBias(1.35f);
    SetShadowFocusRadius(42.0f);
    auto& pp{pipelineManager_.GetPostProcessPass()};
    pp.SetToneMapOperator(bgl::gpu::ToneMapOperator::AgX);
    pp.SetExposure(1.06f);
    pp.SetBloomEnabled(true);
    pp.SetBloomThreshold(0.68f);
    pp.SetBloomSoftKnee(0.55f);
    pp.SetBloomScatter(1.25f);
    pp.SetBloomIntensity(0.75f);
    pp.SetSsrEnabled(false);
    pp.SetGodRaysEnabled(false);
    pp.SetLensFlareEnabled(false);
    SetSunAzimuthElevation(glm::radians(44.0f), glm::radians(34.0f));
    SetTimeOfDay(13.5f);
    showBoundingBoxes_ = false;
    showSelectionBoundingBox_ = false;

    prefabs_ = std::make_unique<render::PrefabRegistry>(assetManager_);
    SetupInitialWorld();

    if (auto tRes{terrainPass_.Initialize(gpuContext_.GetDevicePtr(), pipelineManager_.GetSceneGlobalsBindGroupLayout(),
                                          gpuContext_.GetSampleCount(), world_.GetTerrain())};
        !tRes) {
        BGL_LOG_WARN("TerrainPass disabled: {}", tRes.error());
    }
    if (auto wRes{waterPass_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount(), world_.GetTerrain())};
        !wRes) {
        BGL_LOG_WARN("WaterPass disabled: {}", wRes.error());
    } else {
        waterPass_.SetEnvironmentCubemap(pipelineManager_.GetEnvironmentCubemapView(),
                                         pipelineManager_.GetDefaultSampler());
    }
    if (auto oRes{overlay3D_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetSampleCount())}; !oRes) {
        BGL_LOG_WARN("Overlay3D disabled: {}", oRes.error());
    }
    flora_.InitializeParticles(spriteRenderer_);

    render::HudCallbacks cb{};
    cb.onStartGame = [this] { world_.screen = sim::GameScreen::Playing; };
    cb.onSetSpeed = [this](uint8_t s) { world_.gameSpeed = s; };
    cb.onToggleWeather = [this] {
        world_.weather = (world_.weather == sim::WeatherKind::Sunny) ? sim::WeatherKind::Rain : sim::WeatherKind::Sunny;
        pipelineManager_.SetWeatherMode(world_.weather == sim::WeatherKind::Rain ? bgl::gpu::WeatherMode::Rain
                                                                                 : bgl::gpu::WeatherMode::None);
    };
    cb.onSetTimeOfDay = [this](float h) {
        world_.timeOfDay = h;
        SetTimeOfDay(h);
    };
    cb.onTriggerFeast = [this] { (void)world_.TriggerFeast(); };
    cb.onSave = [this] { SaveWorldToDisk(); };
    cb.onLoad = [this] { LoadWorldFromDisk(); };
    cb.onToggleInstantBuild = [this] { world_.instantBuild = !world_.instantBuild; };
    cb.onSelectTool = [this](sim::BuildToolKind tool, std::string_view typeId) {
        world_.tool = tool;
        if (!typeId.empty())
            world_.activeBuildTypeId = std::string{typeId};
        roadDragStart_.reset();
        roadPreviewPath_.clear();
    };
    cb.onTogglePause = [this](uint32_t id) {
        for (const auto& b : world_.GetBuildings()) {
            if (b.id == id) {
                world_.SetBuildingPaused(id, !b.paused);
                break;
            }
        }
    };
    cb.onAdjustWorkers = [this](uint32_t id, int d) { world_.AdjustBuildingWorkers(id, d); };
    cb.onUpgradeBuilding = [this](uint32_t id) { (void)world_.UpgradeBuilding(id); };
    cb.onDemolishBuilding = [this](uint32_t id) { (void)world_.DemolishBuilding(id); };
    cb.onToggleFollowVillager = [this] { world_.followVillager = !world_.followVillager; };

    if (auto uiRes{hud_.Initialize(gpuContext_.GetDevicePtr(), gpuContext_.GetPreferredFormat(), std::move(cb))};
        !uiRes) {
        BGL_LOG_WARN("GameHud disabled: {}", uiRes.error());
    } else {
        hudReady_ = true;
    }

    sim::RtsInputState zeroIn{};
    UpdateRtsCamera(1.0f, zeroIn);
    SyncCameraAndListener();
    return {};
}

void MedievalApp::PreloadAllPrefabs() {
    static constexpr auto kPrefabs{std::to_array<std::pair<const char*, const char*>>({
        // Buildings (18)
        {"bakery", "games/medieval/assets/models/gebaeude/bakery.glb"},
        {"windmill", "games/medieval/assets/models/gebaeude/windmill.glb"},
        {"watermill", "games/medieval/assets/models/gebaeude/watermill.glb"},
        {"stonemason", "games/medieval/assets/models/gebaeude/stonemason.glb"},
        {"cottage_thatch", "games/medieval/assets/models/gebaeude/cottage_thatch.glb"},
        {"cottage_tile", "games/medieval/assets/models/gebaeude/cottage_tile.glb"},
        {"manor_house", "games/medieval/assets/models/gebaeude/manor_house.glb"},
        {"woodcutter_shed", "games/medieval/assets/models/gebaeude/woodcutter_shed.glb"},
        {"quarry", "games/medieval/assets/models/gebaeude/quarry.glb"},
        {"blacksmith", "games/medieval/assets/models/gebaeude/blacksmith.glb"},
        {"charcoal_kiln", "games/medieval/assets/models/gebaeude/charcoal_kiln.glb"},
        {"warehouse", "games/medieval/assets/models/gebaeude/warehouse.glb"},
        {"construction_site", "games/medieval/assets/models/gebaeude/construction_site.glb"},
        {"tavern", "games/medieval/assets/models/gebaeude/tavern.glb"},
        {"market_stall", "games/medieval/assets/models/gebaeude/market_stall.glb"},
        {"village_well", "games/medieval/assets/models/gebaeude/village_well.glb"},
        {"wooden_bridge", "games/medieval/assets/models/gebaeude/wooden_bridge.glb"},
        {"stone_bridge", "games/medieval/assets/models/gebaeude/stone_bridge.glb"},
        {"orchard", "games/medieval/assets/models/gebaeude/orchard.glb"},
        {"sheep_pasture", "games/medieval/assets/models/gebaeude/sheep_pasture.glb"},
        {"fishery", "games/medieval/assets/models/gebaeude/fishery.glb"},
        // Crops
        {"wheat_field", "games/medieval/assets/models/natur/wheat_field.glb"},
        {"vegetable_patch", "games/medieval/assets/models/natur/vegetable_patch.glb"},
        // Characters & Animals
        {"villager", "games/medieval/assets/models/charaktere/villager.glb"},
        {"villager_builder", "games/medieval/assets/models/charaktere/villager_builder.glb"},
        {"villager_baker", "games/medieval/assets/models/charaktere/villager_baker.glb"},
        {"villager_farmer", "games/medieval/assets/models/charaktere/villager_farmer.glb"},
        {"villager_woman", "games/medieval/assets/models/charaktere/villager_woman.glb"},
        {"chicken", "games/medieval/assets/models/charaktere/chicken.glb"},
        {"sheep", "games/medieval/assets/models/charaktere/sheep.glb"},
        {"pig", "games/medieval/assets/models/charaktere/pig.glb"},
        // Carry & Deco Props
        {"crate_goods", "games/medieval/assets/models/props/crate_goods.glb"},
        {"wheelbarrow", "games/medieval/assets/models/props/wheelbarrow.glb"},
        {"flour_sack", "games/medieval/assets/models/props/flour_sack.glb"},
        {"log_bundle", "games/medieval/assets/models/props/log_bundle.glb"},
        {"hammer_tool", "games/medieval/assets/models/props/hammer_tool.glb"},
        {"bread_basket", "games/medieval/assets/models/props/bread_basket.glb"},
        {"apple_basket", "games/medieval/assets/models/props/apple_basket.glb"},
        {"cheese_wheel_tray", "games/medieval/assets/models/props/cheese_wheel_tray.glb"},
        {"fish_crate", "games/medieval/assets/models/props/fish_crate.glb"},
        {"pumpkin_crate", "games/medieval/assets/models/props/pumpkin_crate.glb"},
        {"axe_tool", "games/medieval/assets/models/props/axe_tool.glb"},
        {"scythe_tool", "games/medieval/assets/models/props/scythe_tool.glb"},
        {"umbrella_prop", "games/medieval/assets/models/props/umbrella_prop.glb"},
        {"hay_bale", "games/medieval/assets/models/props/hay_bale.glb"},
        {"laundry_line", "games/medieval/assets/models/props/laundry_line.glb"},
        {"flower_bed_box", "games/medieval/assets/models/props/flower_bed_box.glb"},
        {"lantern_post", "games/medieval/assets/models/props/lantern_post.glb"},
        {"fence_segment", "games/medieval/assets/models/props/fence_segment.glb"},
        {"stone_wall_segment", "games/medieval/assets/models/props/stone_wall_segment.glb"},
        {"bench_wood", "games/medieval/assets/models/props/bench_wood.glb"},
        {"notice_board", "games/medieval/assets/models/props/notice_board.glb"},
        // Extra nature
        {"hedge_row", "games/medieval/assets/models/natur/hedge_row.glb"},
        {"tree_stump", "games/medieval/assets/models/natur/tree_stump.glb"},
        {"rock_01", "games/medieval/assets/models/natur/rock_01.glb"},
    })};

    for (const auto& [id, path] : kPrefabs) {
        if (auto res{prefabs_->LoadPrefab(id, path)}; !res) {
            BGL_LOG_WARN("Prefab preload warning: {}", res.error());
        }
    }
}

void MedievalApp::SetupInitialWorld() {
    const std::string bJson{ReadFileText("games/medieval/assets/data/buildings.json")};
    const std::string wJson{ReadFileText("games/medieval/assets/data/world_01.json")};
    if (auto res{world_.InitializeFromJson(bJson, wJson)}; !res) {
        BGL_LOG_ERROR("Failed to initialize world_01: {}", res.error());
    }
    world_.instantBuild = appConfig_.instantBuild;
    // Start directly in the live, interactive settlement view
    world_.screen = sim::GameScreen::Playing;
    RebuildSceneFromWorld();
}

void MedievalApp::RebuildSceneFromWorld() {
    auto masterScene{std::make_shared<bgl::scene::Scene>()};
    prefabs_->Clear();
    PreloadAllPrefabs();
    buildingNodes_.clear();
    buildingVisualModel_.clear();
    syncedVillagers_.clear();
    syncedAnimals_.clear();
    decoNodes_.clear();
    actorAnims_.Clear();
    ghostNode_.reset();
    ClearSelection();

    activeScene_ = masterScene;

    for (const auto& b : world_.GetBuildings()) {
        SpawnBuildingVisual(b);
    }
    for (const auto& p : world_.GetDecoProps()) {
        SpawnDecoVisual(p);
    }

    flora_.PopulateValley(*prefabs_, *activeScene_, world_.GetTerrain(), world_.GetNavGrid());

    // Pre-register carry props & construction site so PrepareScene uploads all textures upfront
    for (const char* id :
         {"construction_site", "crate_goods",  "wheelbarrow", "flour_sack",    "log_bundle", "hammer_tool",
          "bread_basket",      "axe_tool",     "scythe_tool", "umbrella_prop", "hay_bale",   "laundry_line",
          "flower_bed_box",    "cottage_tile", "manor_house", "stone_bridge",  "quarry",     "blacksmith",
          "charcoal_kiln",     "warehouse",    "tavern",      "market_stall"}) {
        (void)prefabs_->RegisterInScene(id, *activeScene_);
    }

    SyncSceneVisuals(0.016f);
    activeScene_->Update();
    pipelineManager_.PrepareScene(*activeScene_);
    CacheSceneMetrics();
    RebuildSpatialIndex();

    // Highlight the starter bakery by default so golden selection ring + outline appear at launch
    if (!world_.selectedBuildingId && !world_.GetBuildings().empty()) {
        uint32_t initialId{world_.GetBuildings().front().id};
        for (const auto& b : world_.GetBuildings()) {
            if (b.typeId == "bakery") {
                initialId = b.id;
                break;
            }
        }
        world_.selectedBuildingId = initialId;
        if (auto it{buildingNodes_.find(initialId)}; it != buildingNodes_.end() && it->second) {
            SelectNode(it->second, it->second->nodeIndex);
        }
    }

    BGL_LOG_INFO("V0.4 world scene ready ({} buildings, {} villagers, {} animals, {} primitives).",
                 world_.GetBuildings().size(), world_.GetVillagers().size(), world_.GetAnimals().size(),
                 totalPrimitives_);
}

void MedievalApp::SpawnBuildingVisual(const sim::BuildingEntity& b) {
    if (!activeScene_)
        return;
    std::string modelId{b.typeId};
    float scale{1.0f};
    if (b.phase == sim::BuildingPhase::Constructing) {
        modelId = "construction_site";
        scale = std::max(0.8f, static_cast<float>(std::max(b.footprint.x, b.footprint.y)) * 0.25f);
    }
    const glm::vec2 wc{sim::NavGrid::GridToWorldCenter(b.gridPos)};
    const float wy{b.worldAabb.minBound.y};
    if (auto inst{prefabs_->InstantiatePrefab(modelId, *activeScene_, {wc.x, wy, wc.y}, b.rotYRad, scale, b.typeId)};
        inst && inst->rootNode) {
        if (b.phase == sim::BuildingPhase::Active &&
            (b.typeId == "woodcutter_shed" || b.typeId == "bakery" || b.typeId == "windmill" ||
             b.typeId == "stonemason" || b.typeId == "warehouse")) {
            const char* stockProp{(b.typeId == "woodcutter_shed")                    ? "log_bundle"
                                  : (b.typeId == "bakery" || b.typeId == "windmill") ? "flour_sack"
                                                                                     : "crate_goods"};
            if (auto st{prefabs_->InstantiatePrefab(stockProp, *activeScene_, glm::vec3{0.0f}, 0.0f, 0.0f)};
                st && st->rootNode) {
                auto& roots{activeScene_->rootNodes};
                roots.erase(std::remove(roots.begin(), roots.end(), st->rootNode), roots.end());
                st->rootNode->name = "DoorwayStockpile";
                st->rootNode->translation = {1.35f, 0.0f, -1.75f};
                st->rootNode->scale = glm::vec3{0.0f};
                st->rootNode->UpdateLocalTransform();
                inst->rootNode->children.push_back(st->rootNode);
            }
        }
        if (b.phase == sim::BuildingPhase::Constructing || !b.rotatingNodeName.empty()) {
            inst->rootNode->isDynamic = true;
        }
        buildingNodes_[b.id] = inst->rootNode;
        buildingVisualModel_[b.id] = modelId;
    }
}

void MedievalApp::SpawnDecoVisual(const sim::DecoPropEntity& p) {
    if (!activeScene_)
        return;
    if (auto inst{prefabs_->InstantiatePrefab(p.typeId, *activeScene_, p.position, p.rotYRad, 1.0f, p.typeId)};
        inst && inst->rootNode) {
        decoNodes_.push_back(inst->rootNode);
        if (p.hasLight) {
            bgl::scene::PunctualLight pl{};
            pl.name = "lantern_light";
            pl.type = bgl::scene::LightType::Point;
            pl.color = {1.0f, 0.65f, 0.26f};
            pl.intensity = 4.5f;
            pl.range = 10.0f;
            const int lightIdx{static_cast<int>(activeScene_->lights.size())};
            activeScene_->lights.push_back(pl);

            auto lNode{std::make_shared<bgl::scene::SceneNode>()};
            lNode->name = "lantern_light_node";
            lNode->translation = {0.0f, 2.0f, -0.48f};
            lNode->UpdateLocalTransform();
            lNode->lightIndex = lightIdx;
            inst->rootNode->children.push_back(lNode);
        }
    }
}

void MedievalApp::SyncSceneVisuals(float dt) {
    if (!activeScene_)
        return;
    bool sceneTopologyChanged{false};

    // Completed / upgraded buildings
    for (const uint32_t id : world_.ConsumeCompletedBuildings()) {
        for (const auto& b : world_.GetBuildings()) {
            if (b.id != id)
                continue;
            if (auto it{buildingNodes_.find(id)}; it != buildingNodes_.end()) {
                auto& roots{activeScene_->rootNodes};
                roots.erase(std::remove(roots.begin(), roots.end(), it->second), roots.end());
                buildingNodes_.erase(it);
            }
            SpawnBuildingVisual(b);
            flora_.EmitDustBurst(b.worldAabb.Center());
            sceneTopologyChanged = true;
            break;
        }
    }

    // Demolished buildings
    for (const uint32_t id : world_.ConsumeDemolishedBuildings()) {
        if (auto it{buildingNodes_.find(id)}; it != buildingNodes_.end()) {
            if (selectedNode_ == it->second)
                ClearSelection();
            auto& roots{activeScene_->rootNodes};
            roots.erase(std::remove(roots.begin(), roots.end(), it->second), roots.end());
            buildingNodes_.erase(it);
            sceneTopologyChanged = true;
        }
    }

    // Newly placed buildings
    for (const auto& b : world_.GetBuildings()) {
        if (!buildingNodes_.contains(b.id)) {
            SpawnBuildingVisual(b);
            sceneTopologyChanged = true;
        } else {
            const bool buildingAnimates{b.phase == sim::BuildingPhase::Constructing || b.bounceTimer > 0.0f ||
                                        !b.rotatingNodeName.empty() ||
                                        (b.phase == sim::BuildingPhase::Active &&
                                         (b.typeId == "wheat_field" || b.typeId == "vegetable_patch"))};
            if (buildingAnimates) {
                render::VillagerAnim::UpdateBuildingVisual(buildingNodes_[b.id], b, dt);
            }
        }
    }

    // Newly spawned villagers & Anim-LOD frustum/distance params
    const bool isRaining{world_.weather == sim::WeatherKind::Rain};
    const glm::vec3 camPos{camera_.GetPosition()};
    const bgl::core::Frustum viewFrustum{bgl::core::Frustum::FromViewProjection(camera_.GetViewProjectionMatrix())};
    for (const auto& v : world_.GetVillagers()) {
        if (!syncedVillagers_.contains(v.id)) {
            const std::string_view pId{PrefabForVillager(v)};
            if (auto inst{prefabs_->InstantiatePrefab(pId, *activeScene_, v.position, v.yawRad, 1.0f, "vil")}; inst) {
                actorAnims_.RegisterVillager(v.id, pId, std::move(*inst), *prefabs_, *activeScene_);
                syncedVillagers_[v.id] = true;
                sceneTopologyChanged = true;
            }
        }
        actorAnims_.UpdateVillager(v.id, v, dt * static_cast<float>(std::max<uint8_t>(1, world_.gameSpeed)), *prefabs_,
                                   *activeScene_, isRaining, &camPos, &viewFrustum);
    }

    // Animals
    for (const auto& a : world_.GetAnimals()) {
        if (!syncedAnimals_.contains(a.id)) {
            const std::string_view pId{(a.kind == sim::AnimalKind::Chicken) ? "chicken"
                                       : (a.kind == sim::AnimalKind::Pig)   ? "pig"
                                                                            : "sheep"};
            if (auto inst{prefabs_->InstantiatePrefab(pId, *activeScene_, a.position, a.yawRad, 1.0f, pId)}; inst) {
                actorAnims_.RegisterAnimal(a.id, pId, std::move(*inst), &*prefabs_);
                syncedAnimals_[a.id] = true;
                sceneTopologyChanged = true;
            }
        }
        actorAnims_.UpdateAnimal(a.id, a, dt * static_cast<float>(std::max<uint8_t>(1, world_.gameSpeed)), *prefabs_,
                                 *activeScene_, &camPos, &viewFrustum);
    }

    // Smoke, watermill spray, morning river mist, and rain streaks
    if (world_.screen != sim::GameScreen::Paused && world_.gameSpeed > 0) {
        const float scaledDt{dt * static_cast<float>(std::max<uint8_t>(1, world_.gameSpeed))};
        for (const auto& b : world_.GetBuildings()) {
            if (b.phase != sim::BuildingPhase::Active || b.paused)
                continue;
            if (b.typeId == "bakery" || b.typeId == "stonemason" || b.typeId == "cottage_thatch" ||
                b.typeId == "cottage_tile" || b.typeId == "manor_house" || b.typeId == "tavern" ||
                b.typeId == "blacksmith" || b.typeId == "charcoal_kiln") {
                if (auto it{buildingNodes_.find(b.id)}; it != buildingNodes_.end()) {
                    if (auto anchor{render::PrefabRegistry::FindNodeByName(it->second, "SmokeAnchor")}) {
                        flora_.EmitSmokeBurst(glm::vec3{anchor->worldTransform[3]}, scaledDt, b.id);
                    }
                }
            }
            if (b.typeId == "watermill") {
                const glm::vec3 c{b.worldAabb.Center()};
                const float wy{sim::TerrainWorld::kWaterLevel + 0.65f};
                flora_.EmitWaterSpray({c.x, wy, c.z + 1.8f}, scaledDt);
            }
        }
        if (world_.timeOfDay >= 5.5f && world_.timeOfDay <= 8.5f) {
            const float wy{sim::TerrainWorld::kWaterLevel + 0.4f};
            flora_.EmitMorningMist({-4.0f, wy, sim::RiverCenterZ(-4.0f)}, scaledDt);
        }
        if (world_.timeOfDay >= 17.5f || world_.timeOfDay <= 5.5f) {
            const float wy{sim::TerrainWorld::kWaterLevel + 0.5f};
            flora_.EmitFireflies({-2.0f, wy, sim::RiverCenterZ(-2.0f)}, dt);
        }
        if (world_.weather == sim::WeatherKind::Rain) {
            flora_.EmitRainDrops(camera_.GetTarget(), dt);
        }
        for (const auto& v : world_.GetVillagers()) {
            if (v.state == sim::VillagerState::WalkToPickup || v.state == sim::VillagerState::WalkToDropoff) {
                world_.GetTerrain().AccumulateDesireHeat(v.position.x, v.position.z, scaledDt * 0.045f);
            }
        }
        for (const auto& pop : world_.ConsumeProductionPopups()) {
            flora_.EmitFireflies(pop.worldPos, 0.25f);
        }
        if (world_.IsFeastActive()) {
            flora_.EmitFireflies({0.0f, world_.GetTerrain().HeightAt(0.0f, 0.0f) + 1.5f, 0.0f}, dt * 3.0f);
        }
        desireFlushAccum_ += dt;
        if (desireFlushAccum_ >= 4.0f) {
            desireFlushAccum_ = 0.0f;
            world_.GetTerrain().FlushDesireWearToSplat();
        }
    }

    UpdateEveningLanterns(*activeScene_, world_.timeOfDay);

    if (sceneTopologyChanged) {
        activeScene_->Update();
        pipelineManager_.PrepareScene(*activeScene_);
        CacheSceneMetrics();
        RebuildSpatialIndex();
    }

    // Rain wetness ramp
    const float targetWet{world_.weather == sim::WeatherKind::Rain ? 1.0f : 0.0f};
    rainWetness_ = std::lerp(rainWetness_, targetWet, std::clamp(dt * 1.5f, 0.0f, 1.0f));
}

void MedievalApp::HandleToolInteraction(const sim::RtsInputState& in) {
    if (world_.screen != sim::GameScreen::Playing || (hudReady_ && hud_.WantsMouse())) {
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        return;
    }

    if (in.rotateBuildingPressed) {
        world_.buildRotDeg = std::fmod(world_.buildRotDeg + 90.0f, 360.0f);
    }

    if (in.rmbClicked && world_.tool != sim::BuildToolKind::Select) {
        world_.tool = sim::BuildToolKind::Select;
        roadDragStart_.reset();
        lastRoadPreviewStart_.reset();
        lastRoadPreviewEnd_.reset();
        roadPreviewPath_.clear();
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        return;
    }

    if (world_.tool == sim::BuildToolKind::Select) {
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        if (in.lmbClicked) {
            const float w{std::max(1.0f, static_cast<float>(gpuContext_.GetWidth()))};
            const float h{std::max(1.0f, static_cast<float>(gpuContext_.GetHeight()))};
            const bgl::core::Ray ray{camera_.ScreenPointToRay(in.mouseScreenPx.x, in.mouseScreenPx.y, w, h)};
            if (auto vId{sim::IntersectRayVillager(ray, world_.GetVillagers())}; vId) {
                world_.selectedVillagerId = vId;
                world_.selectedBuildingId.reset();
                ClearSelection();
            } else if (auto bId{sim::IntersectRayBuilding(ray, world_.GetBuildings())}; bId) {
                world_.selectedBuildingId = bId;
                world_.selectedVillagerId.reset();
                if (auto it{buildingNodes_.find(*bId)}; it != buildingNodes_.end()) {
                    SelectNode(it->second, it->second->nodeIndex);
                }
            } else {
                world_.selectedBuildingId.reset();
                world_.selectedVillagerId.reset();
                ClearSelection();
            }
        } else if (in.rmbClicked) {
            world_.selectedBuildingId.reset();
            world_.selectedVillagerId.reset();
            ClearSelection();
        }
        return;
    }

    const float w{std::max(1.0f, static_cast<float>(gpuContext_.GetWidth()))};
    const float h{std::max(1.0f, static_cast<float>(gpuContext_.GetHeight()))};
    const bgl::core::Ray ray{camera_.ScreenPointToRay(in.mouseScreenPx.x, in.mouseScreenPx.y, w, h)};
    const auto hitTerrain{sim::IntersectRayTerrain(ray, world_.GetTerrain())};
    if (!hitTerrain)
        return;
    hoverGrid_ = sim::NavGrid::WorldToGrid(hitTerrain->x, hitTerrain->z);

    if (world_.tool == sim::BuildToolKind::Demolish) {
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        if (in.lmbClicked) {
            if (auto bId{sim::IntersectRayBuilding(ray, world_.GetBuildings())}; bId) {
                (void)world_.DemolishBuilding(*bId);
            }
        }
        return;
    }

    if (world_.tool == sim::BuildToolKind::RoadDirt || world_.tool == sim::BuildToolKind::RoadCobble) {
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        if (in.lmbDown) {
            if (!roadDragStart_) {
                roadDragStart_ = hoverGrid_;
            }
            if (lastRoadPreviewStart_ != roadDragStart_ || lastRoadPreviewEnd_ != hoverGrid_) {
                lastRoadPreviewStart_ = roadDragStart_;
                lastRoadPreviewEnd_ = hoverGrid_;
                if (auto path{world_.GetNavGrid().FindPath(*roadDragStart_, hoverGrid_)}; path) {
                    roadPreviewPath_ = std::move(*path);
                } else {
                    roadPreviewPath_ = {*roadDragStart_, hoverGrid_};
                }
            }
        } else if (roadDragStart_) {
            const bool cobble{world_.tool == sim::BuildToolKind::RoadCobble};
            for (size_t i{1}; i < roadPreviewPath_.size(); ++i) {
                world_.PaintRoadLine(roadPreviewPath_[i - 1], roadPreviewPath_[i], cobble);
                const glm::vec2 wc{sim::NavGrid::GridToWorldCenter(roadPreviewPath_[i])};
                flora_.ClearRadius(wc, 1.5f, *prefabs_, *activeScene_, world_.GetTerrain());
            }
            if (roadPreviewPath_.size() == 1) {
                world_.PaintRoadLine(roadPreviewPath_[0], roadPreviewPath_[0], cobble);
            }
            roadDragStart_.reset();
            lastRoadPreviewStart_.reset();
            lastRoadPreviewEnd_.reset();
            roadPreviewPath_.clear();
        }
        return;
    }

    if (world_.tool == sim::BuildToolKind::SculptRaise || world_.tool == sim::BuildToolKind::SculptLower ||
        world_.tool == sim::BuildToolKind::SculptFlatten) {
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        if (in.lmbDown) {
            if (world_.tool == sim::BuildToolKind::SculptRaise) {
                world_.GetTerrain().SculptHeight(hoverGrid_.x, hoverGrid_.y, 5, 0.08f);
            } else if (world_.tool == sim::BuildToolKind::SculptLower) {
                world_.GetTerrain().SculptHeight(hoverGrid_.x, hoverGrid_.y, 5, -0.08f);
            } else {
                world_.GetTerrain().FlattenHeight(hoverGrid_.x, hoverGrid_.y, 5);
            }
        }
        return;
    }

    if (world_.tool == sim::BuildToolKind::Fence || world_.tool == sim::BuildToolKind::StoneWall) {
        if (ghostNode_)
            ghostNode_->scale = glm::vec3{0.0f};
        if (in.lmbClicked) {
            world_.AddDecoProp(world_.activeBuildTypeId, hitTerrain->x, hitTerrain->z, world_.buildRotDeg, false);
            SpawnDecoVisual(world_.GetDecoProps().back());
            activeScene_->Update();
            pipelineManager_.PrepareScene(*activeScene_);
            RebuildSpatialIndex();
        }
        return;
    }

    // Building placement + Ghost preview
    const auto check{world_.CanPlaceBuilding(world_.activeBuildTypeId, hoverGrid_.x, hoverGrid_.y, world_.buildRotDeg)};
    ghostValid_ = check.valid;
    ghostReason_ = check.reason;

    if (ghostTypeId_ != world_.activeBuildTypeId) {
        if (ghostNode_) {
            auto& roots{activeScene_->rootNodes};
            roots.erase(std::remove(roots.begin(), roots.end(), ghostNode_), roots.end());
            ghostNode_.reset();
        }
        if (auto inst{prefabs_->InstantiatePrefab(world_.activeBuildTypeId, *activeScene_, *hitTerrain,
                                                  glm::radians(world_.buildRotDeg), 1.0f, "ghost")};
            inst && inst->rootNode) {
            ghostNode_ = inst->rootNode;
            ghostTypeId_ = world_.activeBuildTypeId;
            activeScene_->Update();
            pipelineManager_.PrepareScene(*activeScene_);
        }
    }
    if (ghostNode_) {
        const glm::vec2 wc{sim::NavGrid::GridToWorldCenter(hoverGrid_)};
        ghostNode_->translation = {wc.x, world_.GetTerrain().HeightAt(wc.x, wc.y), wc.y};
        ghostNode_->rotation = glm::angleAxis(glm::radians(world_.buildRotDeg), glm::vec3{0.0f, 1.0f, 0.0f});
        ghostNode_->scale = glm::vec3{1.0f};
        ghostNode_->UpdateLocalTransform();
        ghostNode_->UpdateTransforms(glm::mat4{1.0f});
    }

    if (in.lmbClicked && ghostValid_) {
        if (auto id{world_.PlaceBuilding(world_.activeBuildTypeId, hoverGrid_.x, hoverGrid_.y, world_.buildRotDeg)};
            id) {
            const glm::vec2 wc{sim::NavGrid::GridToWorldCenter(hoverGrid_)};
            flora_.ClearRadius(wc, 3.8f, *prefabs_, *activeScene_, world_.GetTerrain());
        }
    }
}

void MedievalApp::SaveWorldToDisk() {
    std::ofstream ofs("world_save.json");
    if (ofs) {
        ofs << world_.SerializeJson();
        BGL_LOG_INFO("Saved settlement to world_save.json");
    }
}

void MedievalApp::LoadWorldFromDisk() {
    std::ifstream ifs("world_save.json");
    if (!ifs) {
        BGL_LOG_WARN("world_save.json not found");
        return;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (auto res{world_.DeserializeJson(ss.str())}; !res) {
        BGL_LOG_ERROR("Failed to load save: {}", res.error());
        return;
    }
    world_.screen = sim::GameScreen::Playing;
    RebuildSceneFromWorld();
    BGL_LOG_INFO("Loaded settlement from world_save.json");
}

int MedievalApp::Run() {
    using Clock = std::chrono::steady_clock;
    auto prevTime{Clock::now()};

    while (IsRunning()) {
        const auto now{Clock::now()};
        const float rawDt{std::chrono::duration<float>(now - prevTime).count()};
        prevTime = now;
        const float dt{std::isfinite(rawDt) ? std::clamp(rawDt, 0.0005f, 0.1f) : 0.016f};
        fpsSmooth_ = std::lerp(fpsSmooth_, 1.0f / std::max(0.001f, dt), 0.1f);

        sim::RtsInputState input{};
        PollInput(input);

        if (hudReady_) {
            hud_.Update(dt, gpuContext_.GetWidth(), gpuContext_.GetHeight(), uiInput_);
        }

        if (input.escapePressed) {
            if (world_.tool != sim::BuildToolKind::Select) {
                world_.tool = sim::BuildToolKind::Select;
                roadDragStart_.reset();
                roadPreviewPath_.clear();
            } else {
                RequestClose();
                break;
            }
        }
        if (input.debugPressed && hudReady_)
            hud_.ToggleDebug();
        if (input.pausePressed && world_.screen == sim::GameScreen::Playing) {
            world_.gameSpeed = (world_.gameSpeed == 0) ? 1 : 0;
        }
        if (input.buildMenuPressed) {
            world_.tool = (world_.tool == sim::BuildToolKind::Building) ? sim::BuildToolKind::Select
                                                                        : sim::BuildToolKind::Building;
        }

        HandleToolInteraction(input);

        if (world_.followVillager && world_.selectedVillagerId) {
            for (const auto& v : world_.GetVillagers()) {
                if (v.id == *world_.selectedVillagerId) {
                    targetXZ_ = {v.position.x, v.position.z};
                    break;
                }
            }
        }

        if (!hudReady_ || !hud_.IsPhotoMode()) {
            // Normal RTS camera works with unscaled dt
        }
        UpdateRtsCamera(dt, input);

        world_.Step(dt);
        SyncSceneVisuals(dt);
        flora_.UpdateAndSubmitParticles(spriteRenderer_, dt);
        audioAdapter_.ProcessEvents(soundEngine_, world_.ConsumeAudioEvents(), world_.weather, camera_.GetPosition());

        UpdateSimulation(dt);

        if (hudReady_) {
            auto snap{world_.BuildUiSnapshot(fpsSmooth_, dt * 1000.0f,
                                             static_cast<uint32_t>(pipelineManager_.GetVisiblePrimitiveCount()),
                                             static_cast<uint32_t>(pipelineManager_.GetRenderedTriangleCount()))};
            snap.lodCounts = pipelineManager_.GetLodLevelCounts();
            snap.culledPrimitives = static_cast<uint32_t>(pipelineManager_.GetOccludedPrimitiveCount());
            snap.placementValid = ghostValid_;
            snap.placementReason = ghostReason_;
            hud_.Sync(snap, camera_.GetViewProjectionMatrix(), gpuContext_.GetWidth(), gpuContext_.GetHeight());
        }

        Render();

        ++frameCount_;
        if (appConfig_.maxFrames > 0 && frameCount_ >= appConfig_.maxFrames) {
            break;
        }
    }

    if (!appConfig_.screenshotPath.empty()) {
        SaveScreenshotPng(appConfig_.screenshotPath);
    }

    return 0;
}

void MedievalApp::SaveScreenshotPng(std::string_view outPath) {
    auto rgbaRes{gpuContext_.ReadbackHeadlessRGBA8()};
    if (!rgbaRes) {
        BGL_LOG_ERROR("Screenshot readback failed: {}", rgbaRes.error());
        return;
    }

    const uint32_t w{gpuContext_.GetWidth()};
    const uint32_t h{gpuContext_.GetHeight()};
    std::filesystem::path p{outPath};
    if (p.has_parent_path()) {
        std::error_code ec{};
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::FILE* fp{std::fopen(p.string().c_str(), "wb")};
    if (!fp) {
        BGL_LOG_ERROR("Cannot open screenshot output '{}'", p.string());
        return;
    }

    png_structp png{png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr)};
    png_infop info{png ? png_create_info_struct(png) : nullptr};
    if (!png || !info || setjmp(png_jmpbuf(png))) {
        if (png)
            png_destroy_write_struct(&png, info ? &info : nullptr);
        std::fclose(fp);
        BGL_LOG_ERROR("libpng failed writing '{}'", p.string());
        return;
    }

    png_init_io(png, fp);
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);

    std::vector<png_bytep> rows(h);
    const size_t stride{static_cast<size_t>(w) * 4u};
    for (uint32_t y{0}; y < h; ++y) {
        rows[y] = rgbaRes->data() + static_cast<size_t>(y) * stride;
    }
    png_write_image(png, rows.data());
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    std::fclose(fp);
    BGL_LOG_INFO("Saved headless screenshot to '{}' ({}x{})", p.string(), w, h);
}

void MedievalApp::PollInput(sim::RtsInputState& outInput) {
    if (appConfig_.headless)
        return;
    uiInput_.BeginFrame();

    SDL_Event ev{};
    while (SDL_PollEvent(&ev)) {
        if (hudReady_)
            bgl::engine::FeedUiSdlEvent(ev, uiInput_);

        switch (ev.type) {
        case SDL_QUIT:
            RequestClose();
            break;
        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_RESIZED && ev.window.data1 > 0 && ev.window.data2 > 0) {
                gpuContext_.Resize(static_cast<uint32_t>(ev.window.data1), static_cast<uint32_t>(ev.window.data2));
                pipelineManager_.GetPostProcessPass().InvalidateBindGroup();
            }
            break;
        case SDL_MOUSEMOTION:
            outInput.mouseScreenPx = {static_cast<float>(ev.motion.x), static_cast<float>(ev.motion.y)};
            outInput.mouseDeltaPx += glm::vec2{static_cast<float>(ev.motion.xrel), static_cast<float>(ev.motion.yrel)};
            if (lmbDownPrev_ && glm::length(outInput.mouseScreenPx - lmbDownPosPx_) >= 5.0f) {
                lmbDragged_ = true;
            }
            break;
        case SDL_MOUSEWHEEL:
            outInput.wheelDelta += static_cast<float>(ev.wheel.y);
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (ev.button.button == SDL_BUTTON_LEFT) {
                lmbDownPrev_ = true;
                lmbDragged_ = false;
                lmbDownPosPx_ = {static_cast<float>(ev.button.x), static_cast<float>(ev.button.y)};
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if (ev.button.button == SDL_BUTTON_LEFT) {
                if (lmbDownPrev_ && !lmbDragged_ && (!hudReady_ || !hud_.WantsMouse())) {
                    outInput.lmbClicked = true;
                }
                lmbDownPrev_ = false;
            } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                if (!hudReady_ || !hud_.WantsMouse()) {
                    outInput.rmbClicked = true;
                }
            }
            break;
        case SDL_KEYDOWN:
            if (ev.key.repeat == 0) {
                const auto sym{ev.key.keysym.sym};
                if (sym == SDLK_ESCAPE)
                    outInput.escapePressed = true;
                else if (sym == SDLK_r)
                    outInput.rotateBuildingPressed = true;
                else if (sym == SDLK_b)
                    outInput.buildMenuPressed = true;
                else if (sym == SDLK_F3)
                    outInput.debugPressed = true;
                else if (sym == SDLK_SPACE)
                    outInput.pausePressed = true;
                else if (sym == SDLK_h && hudReady_)
                    hud_.TogglePhotoMode();
                else if (sym == SDLK_x)
                    world_.tool = sim::BuildToolKind::Demolish;
                else if (sym == SDLK_f)
                    ToggleFollowVillager(world_);
                else if (sym == SDLK_F5)
                    SaveWorldToDisk();
                else if (sym == SDLK_F9)
                    LoadWorldFromDisk();
            }
            break;
        default:
            break;
        }
    }

    int mouseX{0}, mouseY{0};
    const Uint32 mouseMask{SDL_GetMouseState(&mouseX, &mouseY)};
    outInput.mouseScreenPx = {static_cast<float>(mouseX), static_cast<float>(mouseY)};

    if (!hudReady_ || !hud_.WantsMouse()) {
        outInput.lmbDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        outInput.rmbDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_RIGHT)) != 0;
        outInput.mmbDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_MIDDLE)) != 0;
    } else {
        outInput.wheelDelta = 0.0f;
    }

    const Uint8* keys{SDL_GetKeyboardState(nullptr)};
    if (keys && (!hudReady_ || !hud_.WantsKeyboard())) {
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP])
            outInput.moveAxes.y += 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN])
            outInput.moveAxes.y -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT])
            outInput.moveAxes.x += 1.0f;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT])
            outInput.moveAxes.x -= 1.0f;
        if (keys[SDL_SCANCODE_Q])
            outInput.rotateAxis -= 1.0f;
        if (keys[SDL_SCANCODE_E])
            outInput.rotateAxis += 1.0f;
        outInput.fastPan = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) != 0;
    }

    // PS5 DualSense / Gamepad polling (single poll per frame)
    gamepad_.Update(0.016f);
    const auto& pad{gamepad_.GetState()};
    if (pad.connected) {
        outInput.moveAxes.x += pad.smoothedMove.x;
        outInput.moveAxes.y -= pad.smoothedMove.y;
        outInput.rotateAxis -= pad.smoothedLook.x * 1.4f;
        pitchOffsetDeg_ = std::clamp(pitchOffsetDeg_ + pad.smoothedLook.y * 0.9f, -18.0f, 18.0f);
        outInput.wheelDelta += (pad.rightTrigger - pad.leftTrigger) * 1.6f;
        if (pad.buttonA && !prevPadState_.buttonA) {
            outInput.lmbClicked = true;
            gamepad_.Rumble(0.18f, 0.35f, 45);
        }
        if (pad.buttonB && !prevPadState_.buttonB)
            outInput.rmbClicked = true;
        if (pad.buttonX && !prevPadState_.buttonX)
            outInput.rotateBuildingPressed = true;
        if (pad.buttonY && !prevPadState_.buttonY)
            outInput.buildMenuPressed = true;
        if (pad.buttonStart && !prevPadState_.buttonStart)
            outInput.pausePressed = true;
        if (pad.leftStickBtn && !prevPadState_.leftStickBtn)
            ToggleFollowVillager(world_);
        if (pad.dpadUp && !prevPadState_.dpadUp)
            world_.gameSpeed = std::min<uint8_t>(3, world_.gameSpeed + 1);
        if (pad.dpadDown && !prevPadState_.dpadDown)
            world_.gameSpeed = (world_.gameSpeed > 0) ? (world_.gameSpeed - 1) : 0;
    }
    prevPadState_ = pad;
}

void MedievalApp::UpdateRtsCamera(float dt, const sim::RtsInputState& in) {
    if (in.rotateAxis != 0.0f)
        targetYaw_ += in.rotateAxis * 1.8f * dt;
    if (in.rmbDown || in.mmbDown) {
        targetYaw_ -= in.mouseDeltaPx.x * 0.0055f;
        if (in.mmbDown) {
            pitchOffsetDeg_ = std::clamp(pitchOffsetDeg_ + in.mouseDeltaPx.y * 0.12f, -18.0f, 18.0f);
        }
    }
    if (std::abs(in.wheelDelta) > 1e-4f) {
        targetDistance_ = std::clamp(targetDistance_ * std::exp(-in.wheelDelta * 0.14f), 4.2f, 56.0f);
    }

    float followTargetYOffset{0.0f};
    if (world_.followVillager && world_.selectedVillagerId) {
        for (const auto& v : world_.GetVillagers()) {
            if (v.id == *world_.selectedVillagerId) {
                const float desiredYaw{v.yawRad + 3.14159265f};
                float diff{std::fmod(desiredYaw - targetYaw_ + 3.14159265f, 6.2831853f) - 3.14159265f};
                if (diff < -3.14159265f)
                    diff += 6.2831853f;
                targetYaw_ += diff * std::clamp(dt * 3.5f, 0.0f, 1.0f);
                followTargetYOffset = 1.35f;
                break;
            }
        }
    }

    const glm::vec3 fwd{-std::sin(targetYaw_), 0.0f, -std::cos(targetYaw_)};
    const glm::vec3 right{std::cos(targetYaw_), 0.0f, -std::sin(targetYaw_)};
    const float panSpeed{targetDistance_ * 0.85f * (in.fastPan ? 2.0f : 1.0f)};
    targetXZ_ +=
        glm::vec2{fwd.x * in.moveAxes.y + right.x * in.moveAxes.x, fwd.z * in.moveAxes.y + right.z * in.moveAxes.x} *
        panSpeed * dt;
    targetXZ_ = glm::clamp(targetXZ_, glm::vec2{-115.0f}, glm::vec2{115.0f});

    const float alpha{1.0f - std::exp(-12.0f * dt)};
    smoothDistance_ = glm::mix(smoothDistance_, targetDistance_, alpha);
    smoothYaw_ = glm::mix(smoothYaw_, targetYaw_, alpha);
    const float tZoom{(smoothDistance_ - 4.2f) / (56.0f - 4.2f)};
    const float basePitch{glm::radians(std::clamp(glm::mix(14.0f, 56.0f, tZoom) + pitchOffsetDeg_, 10.0f, 68.0f))};
    const float minSafePitch{std::asin(std::clamp(1.1f / std::max(1.5f, smoothDistance_), 0.05f, 0.85f))};
    const float pitchRad{std::max(basePitch, minSafePitch)};
    const glm::vec3 target3D{targetXZ_.x, world_.GetTerrain().HeightAt(targetXZ_.x, targetXZ_.y) + followTargetYOffset,
                             targetXZ_.y};

    camera_.SetMode(bgl::core::CameraMode::Orbit);
    camera_.SetTarget(target3D);
    camera_.SetDistance(smoothDistance_);
    camera_.SetYawPitch(smoothYaw_, pitchRad);
}

void MedievalApp::OnRenderOpaque(bgl::rhi::RenderPassEncoder& hdrPass, const bgl::gpu::FrameView& frameView) {
    terrainPass_.Render(hdrPass, frameView, pipelineManager_.GetSceneGlobalsBindGroup(), world_.GetTerrain(),
                        pipelineManager_.GetShadowPass().GetLightViewProjMatrix(), sunDir_, rainWetness_, elapsedTime_);
}

void MedievalApp::OnRenderTransparent(bgl::rhi::RenderPassEncoder& transparentPass,
                                      const bgl::gpu::FrameView& frameView) {
    waterPass_.Render(transparentPass, frameView, sunDir_, rainWetness_, elapsedTime_);

    // Selection ring for building or villager
    if (world_.selectedBuildingId) {
        for (const auto& b : world_.GetBuildings()) {
            if (b.id == *world_.selectedBuildingId) {
                const glm::vec3 c{b.worldAabb.Center()};
                const float y{world_.GetTerrain().HeightAt(c.x, c.z) + 0.06f};
                overlay3D_.RenderSelectionRing(transparentPass, frameView, {c.x, y, c.z}, b.selectionRadius,
                                               {1.0f, 0.82f, 0.35f}, elapsedTime_);
                // 3D supply lines to/from matching producers/consumers
                const auto defIt{world_.GetDefs().find(b.typeId)};
                if (defIt != world_.GetDefs().end() && defIt->second.recipe.hasRecipe) {
                    for (const auto& other : world_.GetBuildings()) {
                        if (other.id == b.id)
                            continue;
                        const auto oIt{world_.GetDefs().find(other.typeId)};
                        if (oIt == world_.GetDefs().end() || !oIt->second.recipe.hasRecipe)
                            continue;
                        for (size_t k{0}; k < sim::kItemCount; ++k) {
                            if (defIt->second.recipe.inputs[k] > 0 && oIt->second.recipe.outputs[k] > 0) {
                                pipelineManager_.AppendLineSegment(other.worldAabb.Center() + glm::vec3{0, 1.0f, 0},
                                                                   c + glm::vec3{0, 1.0f, 0},
                                                                   {0.35f, 0.95f, 0.45f, 0.9f});
                            }
                            if (defIt->second.recipe.outputs[k] > 0 && oIt->second.recipe.inputs[k] > 0) {
                                pipelineManager_.AppendLineSegment(c + glm::vec3{0, 1.0f, 0},
                                                                   other.worldAabb.Center() + glm::vec3{0, 1.0f, 0},
                                                                   {1.0f, 0.82f, 0.30f, 0.9f});
                            }
                        }
                    }
                }
                break;
            }
        }
    } else if (world_.selectedVillagerId) {
        for (const auto& v : world_.GetVillagers()) {
            if (v.id == *world_.selectedVillagerId) {
                overlay3D_.RenderSelectionRing(transparentPass, frameView, v.position + glm::vec3{0, 0.05f, 0}, 1.2f,
                                               {0.45f, 0.88f, 1.0f}, elapsedTime_);
                for (size_t i{v.pathIndex + 1}; i < v.path.size(); ++i) {
                    const glm::vec2 p0{sim::NavGrid::GridToWorldCenter(v.path[i - 1])};
                    const glm::vec2 p1{sim::NavGrid::GridToWorldCenter(v.path[i])};
                    pipelineManager_.AppendLineSegment({p0.x, world_.GetTerrain().HeightAt(p0.x, p0.y) + 0.15f, p0.y},
                                                       {p1.x, world_.GetTerrain().HeightAt(p1.x, p1.y) + 0.15f, p1.y},
                                                       {0.45f, 0.88f, 1.0f, 0.95f});
                }
                break;
            }
        }
    }

    // Live A* road preview while dragging
    if (roadPreviewPath_.size() >= 2) {
        const glm::vec4 col{(world_.tool == sim::BuildToolKind::RoadCobble) ? glm::vec4{0.85f, 0.85f, 0.95f, 0.95f}
                                                                            : glm::vec4{0.95f, 0.72f, 0.32f, 0.95f}};
        for (size_t i{1}; i < roadPreviewPath_.size(); ++i) {
            const glm::vec2 p0{sim::NavGrid::GridToWorldCenter(roadPreviewPath_[i - 1])};
            const glm::vec2 p1{sim::NavGrid::GridToWorldCenter(roadPreviewPath_[i])};
            pipelineManager_.AppendLineSegment({p0.x, world_.GetTerrain().HeightAt(p0.x, p0.y) + 0.18f, p0.y},
                                               {p1.x, world_.GetTerrain().HeightAt(p1.x, p1.y) + 0.18f, p1.y}, col);
        }
    }

    // Ghost placement box
    if (ghostNode_ && ghostNode_->scale.x > 0.5f && world_.tool == sim::BuildToolKind::Building) {
        const glm::vec3 gp{ghostNode_->translation};
        const bgl::core::AABB box{.minBound = gp + glm::vec3{-2.2f, 0.05f, -2.2f},
                                  .maxBound = gp + glm::vec3{2.2f, 2.5f, 2.2f}};
        pipelineManager_.AppendAABBLines(box, ghostValid_ ? glm::vec4{0.35f, 1.0f, 0.45f, 0.95f}
                                                          : glm::vec4{1.0f, 0.30f, 0.30f, 0.95f});
    }

    pipelineManager_.FlushAABBLines(transparentPass, frameView.viewProj);
}

void MedievalApp::OnPrepareOverlay() {
    if (hudReady_)
        hud_.SetBackdropTextureView(pipelineManager_.GetUiBackdropView());
}

void MedievalApp::OnRenderOverlay(bgl::rhi::RenderPassEncoder& swapchainPass) {
    if (hudReady_)
        hud_.Render(swapchainPass, gpuContext_.GetWidth(), gpuContext_.GetHeight());
}

void MedievalApp::Shutdown() {
    flora_.Shutdown();
    actorAnims_.Clear();
    overlay3D_.Shutdown();
    waterPass_.Shutdown();
    terrainPass_.Shutdown();
    prefabs_.reset();
    if (hudReady_) {
        hud_.Shutdown();
        hudReady_ = false;
    }
    EngineCore::Shutdown();
}

} // namespace medieval
