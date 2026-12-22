/**
 * @file FloraSystem.cpp
 * @brief Implementation of 3-layer GPU-instanced biome forests, river rocks, tree clearing, and weather/water
 * particles.
 */
#include "render/FloraSystem.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include "scene/TextureDecoder.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <random>

namespace medieval::render {

namespace {

std::shared_ptr<const bgl::core::SpriteTexture> LoadSpritePng(const char* relPath) {
    const std::string path{ResolveAssetPath(relPath)};
    auto bytes{bgl::core::NetworkFetcher::FetchSync(path)};
    if (!bytes) {
        return {};
    }
    auto img{bgl::scene::TextureDecoder::DecodePNG(*bytes)};
    if (!img) {
        return {};
    }
    auto tex{bgl::core::SpriteTexture::FromRGBA8(img->rgbaData, img->width, img->height, false, true)};
    return (tex && tex->IsValid()) ? tex : std::shared_ptr<const bgl::core::SpriteTexture>{};
}

void CollectMeshNodes(const std::shared_ptr<bgl::scene::SceneNode>& node,
                      std::vector<std::shared_ptr<bgl::scene::SceneNode>>& out) {
    if (!node) {
        return;
    }
    if (!node->GetPrimitives().empty()) {
        out.push_back(node);
    }
    for (const auto& child : node->children) {
        CollectMeshNodes(child, out);
    }
}

void SyncGroupTransforms(const std::shared_ptr<bgl::scene::SceneNode>& rootNode,
                         const std::vector<std::shared_ptr<bgl::scene::SceneNode>>& meshNodes,
                         const std::vector<glm::mat4>& transforms) {
    std::vector<glm::vec4> customData{};
    customData.reserve(transforms.size());
    for (const glm::mat4& m : transforms) {
        const float px{m[3][0]};
        const float pz{m[3][2]};
        const float s1{std::sin(px * 12.9898f + pz * 78.233f) * 43758.5453f};
        const float s2{std::sin(px * 39.346f - pz * 11.135f) * 24634.6345f};
        const float h1{s1 - std::floor(s1)};
        const float h2{s2 - std::floor(s2)};
        const float warm{0.88f + h1 * 0.24f};
        const float green{0.90f + h2 * 0.20f};
        const float blue{0.86f + (1.0f - h1) * 0.18f};
        const float phase{h1 * 6.283185f};
        customData.emplace_back(warm, green, blue, phase);
    }
    for (const auto& mn : meshNodes) {
        mn->instanceTransforms = transforms;
        mn->instanceCustomData = customData;
    }
    if (rootNode) {
        rootNode->UpdateTransforms(glm::mat4{1.0f});
    }
}

bool IsNaturModel(std::string_view id) noexcept {
    return id == "tree_stump" || id == "rock_01" || id == "rock_cluster" || id == "cliff_slab" ||
           id == "mossy_boulder_large" || id == "river_pebbles_cluster" || id == "iron_vein" || id == "hedge_row" ||
           id == "oak_tree" || id == "oak_tree_tall" || id == "pine_tree" || id == "birch_tree" || id == "apple_tree" ||
           id == "berry_bush" || id == "forest_fern" || id == "river_reeds" || id == "sunflower_clump" ||
           id == "wildflower_cluster" || id == "grass_billboard_clump" || id == "flower_billboard_clump";
}

} // namespace

void FloraSystem::AddGroupInstance(std::string_view id, const glm::vec3& pos, float rotY, float scale,
                                   PrefabRegistry& prefabs, bgl::scene::Scene& scene, float tiltX, float tiltZ) {
    // Finer 16m sectoring inside the village/creek for crisp Frustum+Hi-Z culling, 24m in outer valley hills
    const bool isInner{std::abs(pos.x) <= 36.0f && std::abs(pos.z) <= 36.0f};
    const float sectorSize{isInner ? 16.0f : 24.0f};
    const int sectorX{static_cast<int>(std::floor(pos.x / sectorSize))};
    const int sectorZ{static_cast<int>(std::floor(pos.z / sectorSize))};
    const std::string idStr{id};
    const std::string key{idStr + "#" + (isInner ? "i" : "o") + std::to_string(sectorX) + "_" +
                          std::to_string(sectorZ)};

    auto it{groups_.find(key)};
    if (it == groups_.end()) {
        const std::string relPath{IsNaturModel(id) ? ("games/medieval/assets/models/natur/" + idStr + ".glb")
                                                   : ("games/medieval/assets/models/props/" + idStr + ".glb")};
        if (auto res{prefabs.LoadPrefab(id, relPath)}; !res) {
            return;
        }
        auto inst{prefabs.InstantiatePrefab(id, scene, glm::vec3{0.0f}, 0.0f, 1.0f, "flora_" + key)};
        if (!inst || !inst->rootNode) {
            return;
        }
        InstancedGroup grp{};
        grp.prefabId = idStr;
        grp.rootNode = inst->rootNode;
        CollectMeshNodes(grp.rootNode, grp.meshNodes);
        if (grp.meshNodes.empty()) {
            return;
        }
        const bool isTinyGround{id == "grass_billboard_clump" || id == "flower_billboard_clump" ||
                                id == "forest_fern" || id == "wildflower_cluster" || id == "river_pebbles_cluster"};
        const bool isMidShrub{id == "berry_bush" || id == "sunflower_clump" || id == "river_reeds"};
        for (const auto& mn : grp.meshNodes) {
            if (isTinyGround) {
                mn->castsShadow = false;
                mn->maxRenderDistance = 52.0f;
            } else if (isMidShrub) {
                mn->maxRenderDistance = 68.0f;
            }
        }
        it = groups_.emplace(key, std::move(grp)).first;
    }

    glm::mat4 m{1.0f};
    m = glm::translate(m, pos);
    m = glm::rotate(m, rotY, glm::vec3{0.0f, 1.0f, 0.0f});
    if (std::abs(tiltX) > 1e-4f) {
        m = glm::rotate(m, tiltX, glm::vec3{1.0f, 0.0f, 0.0f});
    }
    if (std::abs(tiltZ) > 1e-4f) {
        m = glm::rotate(m, tiltZ, glm::vec3{0.0f, 0.0f, 1.0f});
    }
    m = glm::scale(m, glm::vec3{scale});

    it->second.positions.push_back(pos);
    it->second.transforms.push_back(m);
}

void FloraSystem::PopulateValley(PrefabRegistry& prefabs, bgl::scene::Scene& scene, sim::TerrainWorld& terrain,
                                 const sim::NavGrid& navGrid) {
    groups_.clear();
    std::mt19937 rng{42019};
    auto randF = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };

    auto isClearGrassPatch = [&](int gx, int gz, int radius) {
        for (int dz{-radius}; dz <= radius; ++dz) {
            for (int dx{-radius}; dx <= radius; ++dx) {
                if (navGrid.GetCell(gx + dx, gz + dz) != sim::CellKind::Grass) {
                    return false;
                }
            }
        }
        return true;
    };

    // 1. Groundcover layer: lush grass & wildflower tufts around lawns, paths, and woods
    for (int i{0}; i < 340; ++i) {
        const float wx{randF(-74.0f, 74.0f)};
        const float wz{randF(-74.0f, 74.0f)};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.22f) {
            continue;
        }
        const char* id{(i % 4 == 0) ? "flower_billboard_clump" : "grass_billboard_clump"};
        AddGroupInstance(id, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.75f, 1.12f), prefabs, scene);
    }

    // 1b. Sunflowers & 3D wildflower clusters in sunny village gardens & meadow edges
    for (int i{0}; i < 40; ++i) {
        const float wx{randF(-36.0f, 36.0f)};
        const float wz{randF(-32.0f, 36.0f)};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.25f) {
            continue;
        }
        AddGroupInstance((i % 3 == 0) ? "sunflower_clump" : "wildflower_cluster", {wx, wy, wz}, randF(0.0f, 6.28f),
                         randF(0.82f, 1.12f), prefabs, scene);
    }

    // 1c. Cozy orchard & garden trees inside open village lawns (avoiding buildings & roads)
    const std::array<const char*, 3> villageTreeIds{"apple_tree", "birch_tree", "oak_tree"};
    for (int i{0}; i < 32; ++i) {
        const float ang{randF(0.0f, 6.283f)};
        const float dist{randF(9.5f, 27.5f)};
        const float wx{std::cos(ang) * dist};
        const float wz{std::sin(ang) * dist};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (!isClearGrassPatch(g.x, g.y, 2)) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.35f) {
            continue;
        }
        const char* tId{villageTreeIds[static_cast<size_t>(i) % villageTreeIds.size()]};
        AddGroupInstance(tId, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.85f, 1.12f), prefabs, scene);
        terrain.BakeContactAoCircle(wx, wz, 1.45f, 0.22f);
        AddGroupInstance("grass_billboard_clump", {wx + 0.85f, wy, wz + 0.55f}, randF(0.0f, 6.28f), 0.92f, prefabs,
                         scene);
        if (i % 2 == 0 && isClearGrassPatch(g.x + 1, g.y, 1)) {
            AddGroupInstance("berry_bush", {wx + 1.45f, terrain.HeightAt(wx + 1.45f, wz), wz}, randF(0.0f, 6.28f),
                             randF(0.82f, 1.08f), prefabs, scene);
        }
    }

    // 2. Dense 3-Layer Biome Forest across the enclosing valley hills (280 tree attempts)
    for (int i{0}; i < 280; ++i) {
        const float ang{randF(0.0f, 6.283f)};
        const float dist{randF(28.0f, 96.0f)};
        const float wx{std::cos(ang) * dist};
        const float wz{std::sin(ang) * dist};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.38f) {
            continue;
        }

        const float biomeNoise{std::sin(wx * 0.045f) * std::cos(wz * 0.040f) + 0.35f * std::sin((wx + wz) * 0.06f)};
        const float distToRiver{std::abs(wz - sim::RiverCenterZ(wx))};
        const char* tId{"oak_tree"};
        if (distToRiver < 14.0f) {
            tId = (i % 5 == 0) ? "apple_tree" : ((i % 3 == 0) ? "oak_tree" : "birch_tree");
        } else if ((wx < -18.0f && wz < 4.0f) || biomeNoise < -0.22f) {
            tId = (i % 4 == 0) ? "oak_tree_tall" : "pine_tree";
        } else {
            tId = (i % 3 == 0) ? "oak_tree_tall" : ((i % 5 == 0) ? "birch_tree" : "oak_tree");
        }

        AddGroupInstance(tId, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.84f, 1.32f), prefabs, scene,
                         randF(-0.05f, 0.05f), randF(-0.05f, 0.05f));
        terrain.BakeContactAoCircle(wx, wz, 1.65f, 0.24f);

        // Understory layer (bushes, ferns, tree stumps, ground tufts)
        if (i % 2 == 0) {
            const float bx{wx + randF(-2.3f, 2.3f)};
            const float bz{wz + randF(-2.3f, 2.3f)};
            AddGroupInstance((i % 6 == 0) ? "tree_stump" : "berry_bush", {bx, terrain.HeightAt(bx, bz), bz},
                             randF(0.0f, 6.28f), randF(0.82f, 1.12f), prefabs, scene);
        }
        if (i % 2 == 1) {
            const float fx{wx + randF(-2.5f, 2.5f)};
            const float fz{wz + randF(-2.5f, 2.5f)};
            AddGroupInstance("forest_fern", {fx, terrain.HeightAt(fx, fz), fz}, randF(0.0f, 6.28f), randF(0.82f, 1.22f),
                             prefabs, scene);
        }
    }

    // 3. Prominent Rivers, Pond & Tributary Stream: reeds, pebbles & river boulders
    for (int i{0}; i < 46; ++i) {
        const float wx{-68.0f + static_cast<float>(i) * 3.0f};
        if (std::abs(wx) < 4.5f) {
            continue;
        }
        const float side{(i % 2 == 0) ? -2.9f : 2.9f};
        const float wz{sim::RiverCenterZ(wx) + side};
        AddGroupInstance("river_reeds", {wx, terrain.HeightAt(wx, wz), wz}, randF(0.0f, 6.28f), randF(0.85f, 1.22f),
                         prefabs, scene);

        // Pebbles & rocks hugging the banks and shallow water edge
        const float px{wx + randF(-0.9f, 0.9f)};
        const float pz{sim::RiverCenterZ(px) + side * randF(0.65f, 1.05f)};
        AddGroupInstance((i % 3 == 0) ? "rock_01" : "river_pebbles_cluster", {px, terrain.HeightAt(px, pz), pz},
                         randF(0.0f, 6.28f), randF(0.70f, 1.08f), prefabs, scene);
    }

    // Millpond (-28, 8) shore framing
    for (int i{0}; i < 12; ++i) {
        const float ang{static_cast<float>(i) * (6.283f / 12.0f)};
        const float wx{-28.0f + std::cos(ang) * 7.8f};
        const float wz{8.0f + std::sin(ang) * 6.8f};
        AddGroupInstance((i % 2 == 0) ? "river_reeds" : "river_pebbles_cluster", {wx, terrain.HeightAt(wx, wz), wz},
                         ang + 1.1f, randF(0.85f, 1.15f), prefabs, scene);
    }

    // NW Mountain Stream (-63 .. -29) reeds & cascade boulders
    for (int i{0}; i < 14; ++i) {
        const float wx{-62.0f + static_cast<float>(i) * 2.5f};
        const float side{(i % 2 == 0) ? -1.45f : 1.45f};
        const float wz{sim::TributaryCenterZ(wx) + side};
        AddGroupInstance((i % 2 == 0) ? "river_reeds" : "rock_01", {wx, terrain.HeightAt(wx, wz), wz},
                         randF(0.0f, 6.28f), randF(0.65f, 1.02f), prefabs, scene);
        if (i % 3 == 0) {
            const float pwx{wx + 0.6f};
            const float pwz{sim::TributaryCenterZ(pwx) - side * 0.7f};
            AddGroupInstance("river_pebbles_cluster", {pwx, terrain.HeightAt(pwx, pwz), pwz}, randF(0.0f, 6.28f), 0.88f,
                             prefabs, scene);
        }
    }

    // 4. Geological Rock Formations, Quarry Cliffs & Mossy Boulder Micro-Biotopes
    for (int i{0}; i < 10; ++i) {
        const float wx{randF(-74.0f, -34.0f)};
        const float wz{randF(-64.0f, -20.0f)};
        const float wy{terrain.HeightAt(wx, wz)};
        AddGroupInstance((i % 2 == 0) ? "cliff_slab" : "rock_cluster", {wx, wy, wz}, randF(0.0f, 6.28f),
                         randF(0.85f, 1.25f), prefabs, scene);
        terrain.BakeContactAoCircle(wx, wz, 2.2f, 0.25f);
    }
    for (int i{0}; i < 8; ++i) {
        const float wx{randF(-68.0f, -36.0f)};
        const float wz{randF(-60.0f, -24.0f)};
        AddGroupInstance("iron_vein", {wx, terrain.HeightAt(wx, wz), wz}, randF(0.0f, 6.28f), randF(0.85f, 1.15f),
                         prefabs, scene);
    }
    for (int i{0}; i < 22; ++i) {
        const float ang{randF(0.0f, 6.283f)};
        const float dist{randF(24.0f, 78.0f)};
        const float wx{std::cos(ang) * dist};
        const float wz{std::sin(ang) * dist};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.3f) {
            continue;
        }
        AddGroupInstance("mossy_boulder_large", {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.75f, 1.20f), prefabs, scene);
        terrain.BakeContactAoCircle(wx, wz, 1.85f, 0.24f);
        // Micro-biotope ferns & grass around boulder
        for (int k{0}; k < 2; ++k) {
            const float fa{randF(0.0f, 6.283f)};
            const float fx{wx + std::cos(fa) * 1.45f};
            const float fz{wz + std::sin(fa) * 1.45f};
            AddGroupInstance("forest_fern", {fx, terrain.HeightAt(fx, fz), fz}, fa, randF(0.85f, 1.15f), prefabs,
                             scene);
        }
        AddGroupInstance("grass_billboard_clump", {wx - 1.2f, terrain.HeightAt(wx - 1.2f, wz + 0.8f), wz + 0.8f},
                         randF(0.0f, 6.28f), 1.0f, prefabs, scene);
    }

    for (const auto& [_, grp] : groups_) {
        SyncGroupTransforms(grp.rootNode, grp.meshNodes, grp.transforms);
    }

    BGL_LOG_INFO("FloraSystem populated {} GPU-instanced sector groups.", groups_.size());
}

void FloraSystem::ClearRadius(const glm::vec2& centerXZ, float radiusMeters, PrefabRegistry& prefabs,
                              bgl::scene::Scene& scene, const sim::TerrainWorld& terrain) {
    const float rSq{radiusMeters * radiusMeters};
    std::vector<glm::vec3> stumpPositions{};

    for (auto it{groups_.begin()}; it != groups_.end();) {
        auto& grp{it->second};
        if (grp.prefabId == "tree_stump") {
            ++it;
            continue;
        }
        const bool isTree{(grp.prefabId == "oak_tree" || grp.prefabId == "oak_tree_tall" ||
                           grp.prefabId == "pine_tree" || grp.prefabId == "birch_tree" ||
                           grp.prefabId == "apple_tree")};
        bool changed{false};
        for (size_t i{0}; i < grp.positions.size();) {
            const glm::vec2 d{grp.positions[i].x - centerXZ.x, grp.positions[i].z - centerXZ.y};
            if (glm::dot(d, d) <= rSq) {
                if (isTree) {
                    stumpPositions.push_back(grp.positions[i]);
                }
                grp.positions[i] = grp.positions.back();
                grp.transforms[i] = grp.transforms.back();
                grp.positions.pop_back();
                grp.transforms.pop_back();
                changed = true;
            } else {
                ++i;
            }
        }
        if (changed) {
            if (grp.transforms.empty() && grp.rootNode) {
                auto& roots{scene.rootNodes};
                roots.erase(std::remove(roots.begin(), roots.end(), grp.rootNode), roots.end());
                it = groups_.erase(it);
                continue;
            }
            SyncGroupTransforms(grp.rootNode, grp.meshNodes, grp.transforms);
        }
        ++it;
    }

    for (const auto& sp : stumpPositions) {
        AddGroupInstance("tree_stump", {sp.x, terrain.HeightAt(sp.x, sp.z), sp.z}, 0.0f, 1.0f, prefabs, scene);
    }
    for (const auto& [_, grp] : groups_) {
        if (grp.prefabId == "tree_stump") {
            SyncGroupTransforms(grp.rootNode, grp.meshNodes, grp.transforms);
        }
    }
}

void FloraSystem::InitializeParticles(bgl::gpu::SpriteRenderer& /*sprites*/) {
    smokeTex_ = LoadSpritePng("games/medieval/assets/textures/particle_smoke.png");
    dustTex_ = LoadSpritePng("games/medieval/assets/textures/particle_dust.png");
    rainTex_ = LoadSpritePng("games/medieval/assets/textures/particle_rain_drop.png");
    glowTex_ = bgl::core::SpriteTexture::CreateRadialGlow(32, glm::vec4{1.0f, 1.0f, 1.0f, 1.0f}, false);
    particles_.reserve(384);
}

void FloraSystem::EmitSmokeBurst(const glm::vec3& worldPos, float dt, uint32_t emitterKey) {
    float& accum{emitterKey != 0 ? smokeAccumByKey_[emitterKey] : smokeEmitAccum_};
    accum += dt;
    if (accum < 0.32f || particles_.size() > 260) {
        return;
    }
    accum = 0.0f;
    particles_.push_back(Particle{
        .pos = worldPos,
        .vel = {0.22f, 0.95f, -0.14f},
        .age = 0.0f,
        .life = 2.6f,
        .startSize = 0.42f,
        .endSize = 1.55f,
        .kind = ParticleKind::Smoke,
    });
}

void FloraSystem::EmitDustBurst(const glm::vec3& worldPos) {
    for (int i{0}; i < 8; ++i) {
        const float ang{static_cast<float>(i) * (6.283f / 8.0f)};
        particles_.push_back(Particle{
            .pos = worldPos + glm::vec3{std::cos(ang) * 0.9f, 0.35f, std::sin(ang) * 0.9f},
            .vel = {std::cos(ang) * 1.1f, 0.75f, std::sin(ang) * 1.1f},
            .age = 0.0f,
            .life = 0.85f,
            .startSize = 0.6f,
            .endSize = 1.8f,
            .kind = ParticleKind::Dust,
        });
    }
}

void FloraSystem::EmitWaterSpray(const glm::vec3& worldPos, float dt) {
    sprayEmitAccum_ += dt;
    if (sprayEmitAccum_ < 0.14f || particles_.size() > 280) {
        return;
    }
    sprayEmitAccum_ = 0.0f;
    static uint32_t sSeq{0};
    const float jitter{static_cast<float>((++sSeq % 7) - 3) * 0.14f};
    particles_.push_back(Particle{
        .pos = worldPos + glm::vec3{jitter, 0.15f, jitter * 0.7f},
        .vel = {0.35f + jitter, 1.35f, 0.25f},
        .age = 0.0f,
        .life = 0.95f,
        .startSize = 0.36f,
        .endSize = 1.05f,
        .kind = ParticleKind::WaterSpray,
    });
}

void FloraSystem::EmitMorningMist(const glm::vec3& worldPos, float dt) {
    mistEmitAccum_ += dt;
    if (mistEmitAccum_ < 0.55f || particles_.size() > 280) {
        return;
    }
    mistEmitAccum_ = 0.0f;
    static uint32_t mSeq{0};
    const float offX{static_cast<float>((++mSeq % 13) - 6) * 2.2f};
    particles_.push_back(Particle{
        .pos = worldPos + glm::vec3{offX, 0.45f, 0.0f},
        .vel = {0.35f, 0.08f, 0.12f},
        .age = 0.0f,
        .life = 4.2f,
        .startSize = 2.6f,
        .endSize = 4.8f,
        .kind = ParticleKind::Mist,
    });
}

void FloraSystem::EmitFireflies(const glm::vec3& centerPos, float dt) {
    fireflyEmitAccum_ += dt;
    if (fireflyEmitAccum_ < 0.22f || particles_.size() > 340) {
        return;
    }
    fireflyEmitAccum_ = 0.0f;
    static uint32_t fSeq{37};
    fSeq = fSeq * 1664525u + 1013904223u;
    const float rx{(static_cast<float>((fSeq >> 8) & 0xFFu) / 255.0f - 0.5f) * 26.0f};
    fSeq = fSeq * 1664525u + 1013904223u;
    const float rz{(static_cast<float>((fSeq >> 8) & 0xFFu) / 255.0f - 0.5f) * 22.0f};
    fSeq = fSeq * 1664525u + 1013904223u;
    const float ry{0.6f + static_cast<float>((fSeq >> 8) & 0xFFu) / 255.0f * 1.9f};
    particles_.push_back(Particle{
        .pos = centerPos + glm::vec3{rx, ry, rz},
        .vel = {std::sin(rx) * 0.28f, 0.14f, std::cos(rz) * 0.28f},
        .age = 0.0f,
        .life = 2.8f,
        .startSize = 0.16f,
        .endSize = 0.26f,
        .kind = ParticleKind::Firefly,
    });
}

void FloraSystem::EmitRainDrops(const glm::vec3& focusPos, float dt) {
    rainEmitAccum_ += dt;
    if (rainEmitAccum_ < 0.03f || particles_.size() > 360) {
        return;
    }
    rainEmitAccum_ = 0.0f;
    static uint32_t rSeq{17};
    for (int k{0}; k < 6; ++k) {
        rSeq = rSeq * 1664525u + 1013904223u;
        const float rx{(static_cast<float>((rSeq >> 8) & 0xFFu) / 255.0f - 0.5f) * 28.0f};
        rSeq = rSeq * 1664525u + 1013904223u;
        const float rz{(static_cast<float>((rSeq >> 8) & 0xFFu) / 255.0f - 0.5f) * 28.0f};
        particles_.push_back(Particle{
            .pos = focusPos + glm::vec3{rx, 13.0f, rz},
            .vel = {-1.8f, -19.5f, 0.9f},
            .age = 0.0f,
            .life = 0.68f,
            .startSize = 0.85f,
            .endSize = 0.85f,
            .kind = ParticleKind::Rain,
        });
    }
}

void FloraSystem::UpdateAndSubmitParticles(bgl::gpu::SpriteRenderer& sprites, float dt) {
    for (size_t i{0}; i < particles_.size();) {
        Particle& p{particles_[i]};
        p.age += dt;
        if (p.age >= p.life) {
            particles_[i] = particles_.back();
            particles_.pop_back();
            continue;
        }
        if (p.kind == ParticleKind::WaterSpray) {
            p.vel.y -= 3.6f * dt;
        }
        p.pos += p.vel * dt;
        const float t{p.age / p.life};
        const float size{std::lerp(p.startSize, p.endSize, t)};

        bgl::core::Billboard bb{};
        bb.position = p.pos;
        bb.depthTest = true;

        switch (p.kind) {
        case ParticleKind::Dust:
            bb.size = {size, size};
            bb.color = {0.92f, 0.86f, 0.76f, (1.0f - t) * 0.65f};
            bb.texture = dustTex_;
            break;
        case ParticleKind::WaterSpray:
            bb.size = {size, size};
            bb.color = {0.88f, 0.96f, 1.0f, (1.0f - t) * 0.45f};
            bb.texture = smokeTex_;
            break;
        case ParticleKind::Mist:
            bb.size = {size, size * 0.45f};
            bb.color = {0.86f, 0.91f, 0.95f, std::sin(t * 3.14159f) * 0.18f};
            bb.texture = smokeTex_;
            break;
        case ParticleKind::Firefly: {
            const float pulse{std::sin(t * 3.14159f)};
            bb.size = {size, size};
            bb.color = {3.2f * pulse, 2.8f * pulse, 0.75f * pulse, pulse * 0.95f};
            bb.blend = bgl::core::SpriteBlendMode::Additive;
            bb.texture = glowTex_;
            break;
        }
        case ParticleKind::Rain:
            bb.size = {size * 0.18f, size};
            bb.color = {0.82f, 0.90f, 1.0f, 0.55f};
            bb.texture = rainTex_;
            break;
        default:
            bb.size = {size, size};
            bb.color = {0.90f, 0.90f, 0.92f, (1.0f - t) * 0.48f};
            bb.texture = smokeTex_;
            break;
        }

        if (bb.texture && bb.texture->IsValid()) {
            sprites.SubmitBillboard(bb);
        }
        ++i;
    }
}

void FloraSystem::Shutdown() noexcept {
    particles_.clear();
    groups_.clear();
    smokeTex_ = {};
    dustTex_ = {};
    rainTex_ = {};
}

} // namespace medieval::render
