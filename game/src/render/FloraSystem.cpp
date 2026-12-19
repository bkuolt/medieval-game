/**
 * @file FloraSystem.cpp
 * @brief Implementation of GPU-instanced valley flora, tree clearing, and smoke/dust particle billboards.
 */
#include "render/FloraSystem.hpp"
#include "core/Log.hpp"
#include "core/NetworkFetcher.hpp"
#include "scene/TextureDecoder.hpp"
#include <algorithm>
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

} // namespace

void FloraSystem::AddGroupInstance(std::string_view id, const glm::vec3& pos, float rotY, float scale,
                                   PrefabRegistry& prefabs, bgl::scene::Scene& scene) {
    const std::string key{id};
    auto it{groups_.find(key)};
    if (it == groups_.end()) {
        const std::string relPath{
            (id == "tree_stump" || id == "rock_01" || id == "rock_cluster" || id == "iron_vein" ||
             id == "hedge_row" || id == "oak_tree" || id == "pine_tree" || id == "birch_tree" ||
             id == "apple_tree" || id == "berry_bush" || id == "forest_fern" || id == "river_reeds" ||
             id == "sunflower_clump" || id == "grass_billboard_clump" || id == "flower_billboard_clump")
                ? ("game/assets/models/natur/" + key + ".glb")
                : ("game/assets/models/props/" + key + ".glb")};
        if (auto res{prefabs.LoadPrefab(id, relPath)}; !res) {
            return;
        }
        auto inst{prefabs.InstantiatePrefab(id, scene, glm::vec3{0.0f}, 0.0f, 1.0f, "flora_" + key)};
        if (!inst || !inst->rootNode) {
            return;
        }
        InstancedGroup grp{};
        grp.node = inst->rootNode;
        it = groups_.emplace(key, std::move(grp)).first;
    }

    glm::mat4 m{1.0f};
    m = glm::translate(m, pos);
    m = glm::rotate(m, rotY, glm::vec3{0.0f, 1.0f, 0.0f});
    m = glm::scale(m, glm::vec3{scale});

    it->second.positions.push_back(pos);
    it->second.transforms.push_back(m);
    it->second.node->instanceTransforms = it->second.transforms;
}

void FloraSystem::PopulateValley(PrefabRegistry& prefabs, bgl::scene::Scene& scene, const sim::TerrainWorld& terrain,
                                 const sim::NavGrid& navGrid) {
    groups_.clear();
    std::mt19937 rng{42019};
    auto randF = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };

    // 1. Dense grass & wildflower billboards (36 tris each -> super cheap!)
    for (int i{0}; i < 340; ++i) {
        const float wx{randF(-68.0f, 68.0f)};
        const float wz{randF(-68.0f, 68.0f)};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.2f) {
            continue;
        }
        const char* id{(i % 3 == 0) ? "flower_billboard_clump" : "grass_billboard_clump"};
        AddGroupInstance(id, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.8f, 1.3f), prefabs, scene);
    }

    // 1b. Sunflowers & wildflower clusters in sunny village gardens & edges
    for (int i{0}; i < 36; ++i) {
        const float wx{randF(-34.0f, 34.0f)};
        const float wz{randF(-30.0f, 36.0f)};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        if (wy < sim::TerrainWorld::kWaterLevel + 0.25f) {
            continue;
        }
        AddGroupInstance((i % 3 == 0) ? "sunflower_clump" : "wildflower_cluster", {wx, wy, wz}, randF(0.0f, 6.28f),
                         randF(0.85f, 1.15f), prefabs, scene);
    }

    // 1c. Cozy orchard & garden trees / bushes inside open village lawns (avoid buildings & roads)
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
    const std::array<const char*, 3> villageTreeIds{"apple_tree", "birch_tree", "oak_tree"};
    for (int i{0}; i < 28; ++i) {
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
        AddGroupInstance(tId, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.82f, 1.08f), prefabs, scene);
        if (isClearGrassPatch(g.x + 1, g.y, 1)) {
            AddGroupInstance("berry_bush", {wx + 1.4f, terrain.HeightAt(wx + 1.4f, wz), wz}, randF(0.0f, 6.28f),
                             randF(0.8f, 1.05f), prefabs, scene);
        }
    }

    // 2. Perimeter valley trees, bushes & forest ferns
    const std::array<const char*, 4> treeIds{"oak_tree", "pine_tree", "birch_tree", "apple_tree"};
    for (int i{0}; i < 64; ++i) {
        const float ang{randF(0.0f, 6.283f)};
        const float dist{randF(28.0f, 70.0f)};
        const float wx{std::cos(ang) * dist};
        const float wz{std::sin(ang) * dist};
        const glm::ivec2 g{sim::NavGrid::WorldToGrid(wx, wz)};
        if (navGrid.GetCell(g.x, g.y) != sim::CellKind::Grass) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        const char* tId{treeIds[static_cast<size_t>(i) % treeIds.size()]};
        AddGroupInstance(tId, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.85f, 1.18f), prefabs, scene);
        if (i % 2 == 0) {
            AddGroupInstance("berry_bush", {wx + randF(-2.2f, 2.2f), wy, wz + randF(-2.2f, 2.2f)}, randF(0.0f, 6.28f),
                             randF(0.8f, 1.1f), prefabs, scene);
        }
        if (i % 3 == 0) {
            AddGroupInstance("forest_fern", {wx + randF(-2.4f, 2.4f), wy, wz + randF(-2.4f, 2.4f)}, randF(0.0f, 6.28f),
                             randF(0.8f, 1.1f), prefabs, scene);
        }
    }

    // 3. River reeds along creek banks
    for (int i{0}; i < 18; ++i) {
        const float wx{-42.0f + static_cast<float>(i) * 4.8f};
        const float side{(i % 2 == 0) ? -2.7f : 2.7f};
        const float wz{sim::RiverCenterZ(wx) + side};
        if (std::abs(wx) < 4.5f) {
            continue;
        }
        const float wy{terrain.HeightAt(wx, wz)};
        AddGroupInstance("river_reeds", {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.85f, 1.15f), prefabs, scene);
    }

    // 4. Rocks & iron veins near NW quarry slope
    for (int i{0}; i < 6; ++i) {
        const float wx{randF(-68.0f, -34.0f)};
        const float wz{randF(-62.0f, -24.0f)};
        const float wy{terrain.HeightAt(wx, wz)};
        const char* rId{(i % 2 == 0) ? "iron_vein" : "rock_cluster"};
        AddGroupInstance(rId, {wx, wy, wz}, randF(0.0f, 6.28f), randF(0.85f, 1.15f), prefabs, scene);
    }

    BGL_LOG_INFO("FloraSystem populated {} GPU-instanced groups.", groups_.size());
}

void FloraSystem::ClearRadius(const glm::vec2& centerXZ, float radiusMeters, PrefabRegistry& prefabs,
                              bgl::scene::Scene& scene, const sim::TerrainWorld& terrain) {
    const float rSq{radiusMeters * radiusMeters};
    std::vector<glm::vec3> stumpPositions{};

    for (auto& [id, grp] : groups_) {
        if (id == "tree_stump") {
            continue;
        }
        const bool isTree{(id == "oak_tree" || id == "pine_tree" || id == "birch_tree" || id == "apple_tree")};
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
        if (changed && grp.node) {
            grp.node->instanceTransforms = grp.transforms;
            grp.node->UpdateTransforms(glm::mat4{1.0f});
        }
    }

    for (const auto& sp : stumpPositions) {
        AddGroupInstance("tree_stump", {sp.x, terrain.HeightAt(sp.x, sp.z), sp.z}, 0.0f, 1.0f, prefabs, scene);
    }
}

void FloraSystem::InitializeParticles(bgl::gpu::SpriteRenderer& /*sprites*/) {
    smokeTex_ = LoadSpritePng("game/assets/textures/particle_smoke.png");
    dustTex_ = LoadSpritePng("game/assets/textures/particle_dust.png");
}

void FloraSystem::EmitSmokeBurst(const glm::vec3& worldPos, float dt) {
    smokeEmitAccum_ += dt;
    if (smokeEmitAccum_ < 0.28f || particles_.size() > 160) {
        return;
    }
    smokeEmitAccum_ = 0.0f;
    particles_.push_back(Particle{
        .pos = worldPos,
        .vel = {0.22f, 0.95f, -0.14f},
        .age = 0.0f,
        .life = 2.6f,
        .startSize = 0.42f,
        .endSize = 1.55f,
        .isDust = false,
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
            .isDust = true,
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
        p.pos += p.vel * dt;
        const float t{p.age / p.life};
        const float size{std::lerp(p.startSize, p.endSize, t)};
        const float alpha{(1.0f - t) * (p.isDust ? 0.65f : 0.48f)};
        const auto& tex{p.isDust ? dustTex_ : smokeTex_};
        if (tex && tex->IsValid()) {
            bgl::core::Billboard bb{};
            bb.position = p.pos;
            bb.size = {size, size};
            bb.color = p.isDust ? glm::vec4{0.92f, 0.86f, 0.76f, alpha} : glm::vec4{0.90f, 0.90f, 0.92f, alpha};
            bb.texture = tex;
            bb.depthTest = true;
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
}

} // namespace medieval::render
