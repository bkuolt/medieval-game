/**
 * @file test_core_arch.cpp
 * @brief Unit tests for core::SlotPool, core::EventBus, core::Vfs, and engine::IEngineModule.
 */
#include "core/EventBus.hpp"
#include "core/NetworkFetcher.hpp"
#include "core/SlotPool.hpp"
#include "core/Vfs.hpp"
#include "engine/EngineCore.hpp"
#include <filesystem>
#include <gtest/gtest.h>
#include <string>

namespace {

struct TestPayloadTag {};
using TestPayloadHandle = bgl::core::Handle<TestPayloadTag>;

struct PingEvent {
    int value{0};
};

TEST(CoreSlotPoolTest, EmplaceLookupRemoveAndAbaProtection) {
    bgl::core::SlotPool<std::string, TestPayloadTag> pool;
    const TestPayloadHandle h1{pool.Emplace("first")};
    const TestPayloadHandle h2{pool.Emplace("second")};

    EXPECT_TRUE(pool.IsValid(h1));
    EXPECT_TRUE(pool.IsValid(h2));
    ASSERT_NE(pool.Get(h1), nullptr);
    EXPECT_EQ(*pool.Get(h1), "first");
    EXPECT_EQ(pool.ActiveCount(), 2u);

    auto removed{pool.Remove(h1)};
    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, "first");
    EXPECT_FALSE(pool.IsValid(h1));
    EXPECT_EQ(pool.Get(h1), nullptr);
    EXPECT_EQ(pool.ActiveCount(), 1u);

    // Reusing slot 0 increments generation, so stale handle h1 remains invalid (ABA protection)
    const TestPayloadHandle h3{pool.Emplace("third")};
    EXPECT_EQ(h3.index, h1.index);
    EXPECT_NE(h3.generation, h1.generation);
    EXPECT_FALSE(pool.IsValid(h1));
    EXPECT_TRUE(pool.IsValid(h3));
    EXPECT_EQ(*pool.Get(h3), "third");
}

TEST(EventBusTest, EmitQueuedDispatchAndScopedUnsubscribe) {
    bgl::core::EventBus bus;
    int sum{0};

    {
        bgl::core::ScopedSubscription sub{bus, bus.Subscribe<PingEvent>([&](const PingEvent& ev) {
                                              sum += ev.value;
                                              if (ev.value == 10) {
                                                  bus.Enqueue(PingEvent{5});
                                              }
                                          })};
        EXPECT_EQ(bus.ListenerCount(), 1u);

        bus.Emit(PingEvent{3});
        EXPECT_EQ(sum, 3);

        bus.Enqueue(PingEvent{10});
        bus.DispatchQueued();
        EXPECT_EQ(sum, 13);

        // Event enqueued during DispatchQueued() arrives on next DispatchQueued()
        bus.DispatchQueued();
        EXPECT_EQ(sum, 18);
    }

    EXPECT_EQ(bus.ListenerCount(), 0u);
    bus.Emit(PingEvent{100});
    EXPECT_EQ(sum, 18);
}

TEST(VfsTest, MountPriorityTraversalGuardAndNetworkFetcherIntegration) {
    auto& vfs{bgl::core::Vfs::Instance()};
    vfs.Clear();

    const auto root{std::filesystem::path(BGL_SOURCE_DIR) / "assets"};
    vfs.Mount("assets://", root, 10);

    EXPECT_TRUE(vfs.Exists("assets://ToyCar.glb"));
    EXPECT_FALSE(vfs.Exists("assets://../CMakeLists.txt"));
    EXPECT_FALSE(vfs.Resolve("assets://../../etc/passwd").has_value());

    auto bytes{bgl::core::NetworkFetcher::FetchSync("assets://ToyCar.glb")};
    ASSERT_TRUE(bytes.has_value()) << bytes.error();
    EXPECT_GT(bytes->size(), 1024u);

    vfs.Clear();
}

class CountingModule final : public bgl::engine::IEngineModule {
public:
    [[nodiscard]] std::string_view Name() const noexcept override { return "CountingModule"; }
    bgl::core::Result<void> OnAttach(bgl::engine::EngineCore&) override {
        ++attaches;
        return {};
    }
    void OnFixedUpdate(bgl::engine::EngineCore&, float) override { ++fixedTicks; }
    void OnUpdate(bgl::engine::EngineCore&, float) override { ++updates; }
    void OnDetach(bgl::engine::EngineCore&) override { ++detaches; }

    int attaches{0};
    int fixedTicks{0};
    int updates{0};
    int detaches{0};
};

TEST(EngineModuleTest, RegisterFixedTimestepAndLifecycle) {
    bgl::engine::EngineCore core;
    auto mod{std::make_shared<CountingModule>()};
    ASSERT_TRUE(core.RegisterModule(mod).has_value());
    EXPECT_FALSE(core.RegisterModule(mod).has_value());

    core.SetFixedTimestepHz(100.0f);
    EXPECT_NEAR(core.GetFixedStepSec(), 0.01f, 1e-5f);

    bgl::engine::EngineCoreConfig cfg{};
    cfg.headless = true;
    cfg.width = 160;
    cfg.height = 120;
    auto initRes{core.Initialize(cfg)};
    if (!initRes) {
        GTEST_SKIP() << "Skipping headless GPU EngineCore module test: " << initRes.error();
    }

    EXPECT_EQ(mod->attaches, 1);
    core.UpdateSimulation(0.025f);
    EXPECT_EQ(mod->fixedTicks, 2);
    EXPECT_EQ(mod->updates, 1);

    core.Shutdown();
    EXPECT_EQ(mod->detaches, 1);
}

} // namespace

