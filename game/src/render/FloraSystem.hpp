/**
 * @file FloraSystem.hpp
 * @brief GPU-instanced valley flora, rocks, iron veins, automatic clearing on build, and smoke/dust billboards.
 */
#ifndef MEDIEVAL_RENDER_FLORASYSTEM_HPP
#define MEDIEVAL_RENDER_FLORASYSTEM_HPP

#include "gpu/SpriteRenderer.hpp"
#include "render/PrefabRegistry.hpp"
#include "scene/Scene.hpp"
#include "sim/NavGrid.hpp"
#include "sim/TerrainWorld.hpp"
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace medieval::render {

class FloraSystem {
public:
    void PopulateValley(PrefabRegistry& prefabs, bgl::scene::Scene& scene, const sim::TerrainWorld& terrain,
                        const sim::NavGrid& navGrid);

    void ClearRadius(const glm::vec2& centerXZ, float radiusMeters, PrefabRegistry& prefabs, bgl::scene::Scene& scene,
                     const sim::TerrainWorld& terrain);

    void InitializeParticles(bgl::gpu::SpriteRenderer& sprites);
    void EmitSmokeBurst(const glm::vec3& worldPos, float dt);
    void EmitDustBurst(const glm::vec3& worldPos);
    void UpdateAndSubmitParticles(bgl::gpu::SpriteRenderer& sprites, float dt);

    void Shutdown() noexcept;

private:
    struct InstancedGroup {
        std::shared_ptr<bgl::scene::SceneNode> node{};
        std::vector<glm::vec3> positions{};
        std::vector<glm::mat4> transforms{};
    };

    struct Particle {
        glm::vec3 pos{0.0f};
        glm::vec3 vel{0.0f};
        float age{0.0f};
        float life{2.0f};
        float startSize{0.4f};
        float endSize{1.4f};
        bool isDust{false};
    };

    void AddGroupInstance(std::string_view id, const glm::vec3& pos, float rotY, float scale, PrefabRegistry& prefabs,
                          bgl::scene::Scene& scene);

    std::unordered_map<std::string, InstancedGroup> groups_{};
    std::shared_ptr<const bgl::core::SpriteTexture> smokeTex_{};
    std::shared_ptr<const bgl::core::SpriteTexture> dustTex_{};
    std::vector<Particle> particles_{};
    float smokeEmitAccum_{0.0f};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_FLORASYSTEM_HPP
