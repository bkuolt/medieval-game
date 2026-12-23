/**
 * @file FloraSystem.hpp
 * @brief GPU-instanced valley flora, rocks, iron veins, automatic clearing on build, and smoke/dust billboards.
 */
#ifndef MEDIEVAL_RENDER_FLORASYSTEM_HPP
#define MEDIEVAL_RENDER_FLORASYSTEM_HPP

#include "engine/EngineCore.hpp"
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

/**
 * @class FloraSystem
 * @brief Populates GPU-instanced biome forests, rocks, and props, clears flora under buildings,
 *        and drives billboard atmospheric particles (smoke, dust, spray, mist, fireflies, rain).
 */
class FloraSystem {
public:
    /** @brief Generates instanced valley trees, bushes, boulders, flowers, and ore veins respecting roads and water. */
    void PopulateValley(PrefabRegistry& prefabs, bgl::scene::Scene& scene, sim::TerrainWorld& terrain,
                        const sim::NavGrid& navGrid);

    /** @brief Removes instanced flora within `radiusMeters` of `centerXZ` when placing buildings or roads. */
    void ClearRadius(const glm::vec2& centerXZ, float radiusMeters, PrefabRegistry& prefabs, bgl::scene::Scene& scene,
                     const sim::TerrainWorld& terrain);

    /** @brief Loads particle billboard textures via `EngineCore::LoadSpriteTexture`. */
    void InitializeParticles(bgl::engine::EngineCore& engine);
    /** @brief Emits rising chimney smoke puffs keyed per building emitter. */
    void EmitSmokeBurst(const glm::vec3& worldPos, float dt, uint32_t emitterKey = 0);
    /** @brief Emits a short burst of construction/demolition dust at `worldPos`. */
    void EmitDustBurst(const glm::vec3& worldPos);
    /** @brief Emits fine water spray droplets near the mill wheel or stream cascade. */
    void EmitWaterSpray(const glm::vec3& worldPos, float dt);
    /** @brief Emits soft drifting morning mist patches over low terrain and water. */
    void EmitMorningMist(const glm::vec3& worldPos, float dt);
    /** @brief Emits glowing HDR evening fireflies drifting around `centerPos`. */
    void EmitFireflies(const glm::vec3& centerPos, float dt);
    /** @brief Emits falling rain streaks around the camera focus point. */
    void EmitRainDrops(const glm::vec3& focusPos, float dt);
    /** @brief Integrates active particles and submits visible billboards to `sprites`. */
    void UpdateAndSubmitParticles(bgl::gpu::SpriteRenderer& sprites, float dt);

    /** @brief Releases instanced node references and cached particle textures. */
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
