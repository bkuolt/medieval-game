/**
 * @file test_prefab_library.cpp
 * @brief Unit tests for scene::PrefabLibrary (remapping, skin cloning, clustering) and scene::SubtreeAnimator.
 */
#include "scene/AssetManager.hpp"
#include "scene/PrefabLibrary.hpp"
#include "scene/SubtreeAnimator.hpp"
#include <gtest/gtest.h>

using namespace bgl::scene;

namespace {

std::shared_ptr<Scene> BuildSyntheticSkinnedPrefab() {
    auto src{std::make_shared<Scene>()};
    src->cpuImages.resize(2);
    Material mat{};
    mat.name = "BodyPaint";
    mat.baseColorTextureIndex = 0;
    mat.emissiveTextureIndex = 1;
    mat.baseColorFactor = {1.0f, 0.2f, 0.2f, 1.0f};
    src->materials.push_back(mat);

    auto mesh{std::make_shared<Mesh>()};
    mesh->name = "ActorMesh";
    MeshPrimitive prim{};
    prim.materialIndex = 0;
    prim.boundingBox.minBound = glm::vec3{-0.5f, 0.0f, -0.5f};
    prim.boundingBox.maxBound = glm::vec3{0.5f, 2.0f, 0.5f};
    mesh->primitives.push_back(std::move(prim));
    src->meshes.push_back(mesh);

    auto root{std::make_shared<SceneNode>()};
    root->name = "ActorRoot";
    root->nodeIndex = 0;
    root->mesh = mesh;
    root->skinIndex = 0;

    auto joint{std::make_shared<SceneNode>()};
    joint->name = "Spine";
    joint->nodeIndex = 1;
    joint->translation = {0.0f, 1.0f, 0.0f};
    joint->UpdateLocalTransform();
    joint->parent = root;
    root->children.push_back(joint);

    src->allNodes = {root, joint};
    src->rootNodes = {root};

    Skin skin{};
    skin.name = "ActorSkin";
    skin.joints = {1};
    skin.skeletonRootNodeIndex = 0;
    skin.inverseBindMatrices = {glm::mat4{1.0f}};
    src->skins.push_back(skin);

    Animation idle{};
    idle.name = "Idle";
    idle.duration = 1.0f;
    AnimationSampler sIdle{};
    sIdle.timestamps = {0.0f, 1.0f};
    sIdle.values = {0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f};
    sIdle.interpolation = AnimationInterpolation::Linear;
    idle.samplers.push_back(sIdle);
    idle.channels.push_back(AnimationChannel{.samplerIndex = 0, .targetNodeIndex = 1, .path = AnimationPath::Translation});

    Animation walk{};
    walk.name = "Walk";
    walk.duration = 1.0f;
    AnimationSampler sWalk{};
    sWalk.timestamps = {0.0f, 1.0f};
    sWalk.values = {0.0f, 3.0f, 0.0f, 0.0f, 3.0f, 0.0f};
    sWalk.interpolation = AnimationInterpolation::Linear;
    walk.samplers.push_back(sWalk);
    walk.channels.push_back(AnimationChannel{.samplerIndex = 0, .targetNodeIndex = 1, .path = AnimationPath::Translation});

    src->animations = {idle, walk};
    return src;
}

TEST(PrefabLibraryTest, RemapsImagesMaterialsSkinsAndOverrides) {
    AssetManager mgr;
    PrefabLibrary lib{mgr};
    ASSERT_TRUE(lib.RegisterSourceScene("actor", BuildSyntheticSkinnedPrefab(), "synthetic://actor").has_value());

    Scene target;
    target.cpuImages.resize(3);
    target.gpuTextures.resize(3);
    target.materials.resize(2);

    MaterialOverrideRule tintRule{
        .predicate = [](const Material& m) { return m.name == "BodyPaint"; },
        .mutate = [](Material& m) { m.baseColorFactor = {0.1f, 0.9f, 0.3f, 1.0f}; },
    };
    const std::array<MaterialOverrideRule, 1> rules{tintRule};

    auto instA{lib.Instantiate("actor", target, InstantiateOptions{.position = {1.0f, 0.0f, 0.0f}, .instanceName = "A"})};
    auto instB{lib.Instantiate("actor", target,
                               InstantiateOptions{.position = {5.0f, 0.0f, 0.0f},
                                                  .instanceName = "B",
                                                  .materialRules = rules})};
    ASSERT_TRUE(instA.has_value()) << instA.error();
    ASSERT_TRUE(instB.has_value()) << instB.error();

    EXPECT_EQ(target.cpuImages.size(), 5u);
    EXPECT_EQ(target.gpuTextures.size(), 5u);
    ASSERT_GE(target.materials.size(), 4u);
    EXPECT_EQ(target.materials[2].baseColorTextureIndex, 3);
    EXPECT_EQ(target.materials[2].emissiveTextureIndex, 4);
    EXPECT_FLOAT_EQ(target.materials[3].baseColorFactor.g, 0.9f);

    // Independent skins
    ASSERT_EQ(instA->clonedSkinIndices.size(), 1u);
    ASSERT_EQ(instB->clonedSkinIndices.size(), 1u);
    EXPECT_NE(instA->clonedSkinIndices[0], instB->clonedSkinIndices[0]);
    const int jointA{target.skins[instA->clonedSkinIndices[0]].joints[0]};
    const int jointB{target.skins[instB->clonedSkinIndices[0]].joints[0]};
    EXPECT_NE(jointA, jointB);
}

TEST(PrefabLibraryTest, SpatiallyClusteredInstancing) {
    AssetManager mgr;
    PrefabLibrary lib{mgr};
    ASSERT_TRUE(lib.RegisterSourceScene("tree", BuildSyntheticSkinnedPrefab()).has_value());

    Scene target;
    const std::array<ClusterInstance, 3> items{{
        {.position = {2.0f, 0.0f, 2.0f}, .yawRad = 0.2f, .scale = 1.0f},
        {.position = {4.0f, 0.0f, 3.0f}, .yawRad = 1.1f, .scale = 1.2f},
        {.position = {60.0f, 0.0f, 50.0f}, .yawRad = 0.5f, .scale = 0.9f},
    }};
    auto clusters{lib.InstantiateClustered("tree", target, items,
                                           ClusterOptions{.cellSizeM = 24.0f,
                                                          .innerRadiusM = 16.0f,
                                                          .innerCellSizeM = 16.0f,
                                                          .maxRenderDistance = 50.0f,
                                                          .castsShadow = false,
                                                          .generateTintAndWindPhase = true,
                                                          .namePrefix = "Flora"})};
    ASSERT_TRUE(clusters.has_value()) << clusters.error();
    EXPECT_EQ(clusters->size(), 2u);
    EXPECT_FALSE((*clusters)[0]->canOcclude);
    EXPECT_FALSE((*clusters)[0]->castsShadow);
}

TEST(SubtreeAnimatorTest, IndependentPlaybackCrossfadeAndLodSkip) {
    AssetManager mgr;
    PrefabLibrary lib{mgr};
    ASSERT_TRUE(lib.RegisterSourceScene("actor", BuildSyntheticSkinnedPrefab()).has_value());
    const PrefabEntry* entry{lib.Find("actor")};
    ASSERT_NE(entry, nullptr);

    Scene target;
    auto instA{lib.Instantiate("actor", target)};
    auto instB{lib.Instantiate("actor", target)};
    ASSERT_TRUE(instA.has_value() && instB.has_value());

    SubtreeAnimator anim;
    const uint32_t aId{anim.RegisterActor(entry, *instA, target)};
    const uint32_t bId{anim.RegisterActor(entry, *instB, target)};
    anim.PlayClip(aId, "Idle", 0.0f);
    anim.PlayClip(bId, "Walk", 0.0f);

    EXPECT_TRUE(anim.UpdateActor(aId, 0.016f, target, {0.0f, 0.0f, 0.0f}));
    EXPECT_TRUE(anim.UpdateActor(bId, 0.016f, target, {0.0f, 0.0f, 0.0f}));

    const int jointA{instA->sourceToTargetNodeIndex.at(1)};
    const int jointB{instB->sourceToTargetNodeIndex.at(1)};
    EXPECT_NEAR(target.allNodes[jointA]->translation.y, 1.0f, 1e-3f);
    EXPECT_NEAR(target.allNodes[jointB]->translation.y, 3.0f, 1e-3f);

    // Crossfade A from Idle (y=1) to Walk (y=3) halfway -> ~2.0
    anim.PlayClip(aId, "Walk", 0.2f);
    EXPECT_TRUE(anim.UpdateActor(aId, 0.1f, target, {0.0f, 0.0f, 0.0f}));
    EXPECT_NEAR(target.allNodes[jointA]->translation.y, 2.0f, 0.15f);

    // LOD skip beyond maxAnimDistM
    const glm::vec3 farCam{200.0f, 0.0f, 0.0f};
    AnimationLodPolicy lod{.maxAnimDistM = 50.0f};
    EXPECT_FALSE(anim.UpdateActor(aId, 0.016f, target, {0.0f, 0.0f, 0.0f}, lod, &farCam));
}

} // namespace
