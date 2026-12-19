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
    void PopulateValley(PrefabRegistry& prefabs, bgl::scene::Scene& scene, sim::TerrainWorld& terrain,
                        const sim::NavGrid& navGrid);

    void ClearRadius(const glm::vec2& centerXZ, float radiusMeters, PrefabRegistry& prefabs, bgl::scene::Scene& scene,
                     const sim::TerrainWorld& terrain);

    void InitializeParticles(bgl::gpu::SpriteRenderer& sprites);
    void EmitSmokeBurst(const glm::vec3& worldPos, float dt, uint32_t emitterKey = 0);
    void EmitDustBurst(const glm::vec3& worldPos);
    void EmitWaterSpray(const glm::vec3& worldPos, float dt);
    void EmitMorningMist(const glm::vec3& worldPos, float dt);
    void EmitFireflies(const glm::vec3& centerPos, float dt);
    void EmitRainDrops(const glm::vec3& focusPos, float dt);
    void UpdateAndSubmitParticles(bgl::gpu::SpriteRenderer& sprites, float dt);

    void Shutdown() noexcept;

private:
    enum class ParticleKind : uint8_t { Smoke, Dust, WaterSpray, Mist, Firefly, Rain };

    struct InstancedGroup {
        std::string prefabId{};
        std::shared_ptr<bgl::scene::SceneNode> rootNode{};
        std::vector<std::shared_ptr<bgl::scene::SceneNode>> meshNodes{};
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
        ParticleKind kind{ParticleKind::Smoke};
    };

    void AddGroupInstance(std::string_view id, const glm::vec3& pos, float rotY, float scale, PrefabRegistry& prefabs,
                          bgl::scene::Scene& scene, float tiltX = 0.0f, float tiltZ = 0.0f);

    std::unordered_map<std::string, InstancedGroup> groups_{};
    std::shared_ptr<const bgl::core::SpriteTexture> smokeTex_{};
    std::shared_ptr<const bgl::core::SpriteTexture> dustTex_{};
    std::shared_ptr<const bgl::core::SpriteTexture> rainTex_{};
    std::shared_ptr<const bgl::core::SpriteTexture> glowTex_{};
    std::vector<Particle> particles_{};
    std::unordered_map<uint32_t, float> smokeAccumByKey_{};
    float smokeEmitAccum_{0.0f};
    float sprayEmitAccum_{0.0f};
    float mistEmitAccum_{0.0f};
    float fireflyEmitAccum_{0.0f};
    float rainEmitAccum_{0.0f};
};

} // namespace medieval::render

#endif // MEDIEVAL_RENDER_FLORASYSTEM_HPP
