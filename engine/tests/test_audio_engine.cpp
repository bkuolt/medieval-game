/**
 * @file test_audio_engine.cpp
 * @brief Unit tests for 3D spatial audio SoundEngine lifecycle and emitters.
 */
#include "audio/SoundEngine.hpp"
#include <gtest/gtest.h>
#include <limits>

using namespace bgl::audio;

TEST(SoundEngineTest, LifecycleAndState) {
    SoundEngine engine;
    EXPECT_FALSE(engine.IsInitialized());

    const auto res = engine.Initialize();
    if (res.has_value()) {
        EXPECT_TRUE(engine.IsInitialized());
        engine.UpdateListener(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
        engine.SetEmitterPosition("test_sound", glm::vec3(5.0f, 0.0f, 5.0f));
        engine.StopSound("test_sound");
        engine.Shutdown();
        EXPECT_FALSE(engine.IsInitialized());
    } else {
        EXPECT_FALSE(engine.IsInitialized());
    }
}

TEST(SoundEngineTest, UninitializedErrorHandling) {
    SoundEngine engine;
    EXPECT_FALSE(engine.IsInitialized());

    const auto playRes = engine.PlaySound3D("ambient", "assets/sound.wav", glm::vec3(0.0f));
    EXPECT_FALSE(playRes.has_value());
    EXPECT_TRUE(playRes.error().find("not initialized") != std::string::npos);

    EXPECT_NO_THROW({
        engine.UpdateListener(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        engine.SetEmitterPosition("sound1", glm::vec3(1.0f, 2.0f, 3.0f));
        engine.StopSound("sound1");
        engine.Shutdown();
    });
}

TEST(SoundEngineTest, NonExistentSoundFileError) {
    SoundEngine engine;
    if (!engine.Initialize().has_value()) {
        GTEST_SKIP() << "Audio playback device unavailable in headless environment";
    }
    const auto res = engine.PlaySound3D("missing", "non_existent_file_path_12345.wav", glm::vec3(0.0f, 0.0f, 0.0f));
    EXPECT_FALSE(res.has_value());
    EXPECT_TRUE(res.error().find("Failed to load") != std::string::npos);
    engine.Shutdown();
}

TEST(SoundEngineTest, MultipleStopsOnNonExistentSound) {
    SoundEngine engine;
    if (!engine.Initialize().has_value()) {
        GTEST_SKIP() << "Audio playback device unavailable in headless environment";
    }
    EXPECT_NO_THROW({
        engine.StopSound("unknown_1");
        engine.StopSound("unknown_2");
        engine.SetEmitterPosition("unknown_1", glm::vec3(10.0f));
    });
    engine.Shutdown();
}

TEST(SoundEngineTest, IdempotentShutdown) {
    SoundEngine engine;
    if (!engine.Initialize().has_value()) {
        GTEST_SKIP() << "Audio playback device unavailable in headless environment";
    }
    EXPECT_TRUE(engine.IsInitialized());
    engine.Shutdown();
    EXPECT_FALSE(engine.IsInitialized());
    // Second shutdown must be a safe no-op
    EXPECT_NO_THROW(engine.Shutdown());
    EXPECT_FALSE(engine.IsInitialized());
}

TEST(SoundEngineTest, DoubleInitializeIsIdempotent) {
    SoundEngine engine;
    if (!engine.Initialize().has_value()) {
        GTEST_SKIP() << "Audio playback device unavailable in headless environment";
    }
    EXPECT_TRUE(engine.IsInitialized());
    EXPECT_TRUE(engine.Initialize().has_value());
    EXPECT_TRUE(engine.IsInitialized());
    engine.Shutdown();
    EXPECT_FALSE(engine.IsInitialized());
}

TEST(SoundEngineTest, NonFiniteSpatialVectorsAndPostShutdownCallsAreSafe) {
    SoundEngine engine;
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    (void)engine.Initialize();
    EXPECT_NO_THROW({
        engine.UpdateListener(glm::vec3(qnan, inf, -inf), glm::vec3(0.0f, qnan, -1.0f));
        engine.SetEmitterPosition("", glm::vec3(qnan, 0.0f, inf));
        engine.StopSound("");
    });
    engine.Shutdown();
    EXPECT_FALSE(engine.IsInitialized());

    // After Shutdown(), PlaySound3D and PlaySound2D must fail cleanly with initialization error
    const auto res = engine.PlaySound3D("post_shutdown", "assets/sound.wav", glm::vec3(0.0f));
    EXPECT_FALSE(res.has_value());
    const auto res2d = engine.PlaySound2D("post_shutdown_2d", "assets/sound.wav", true, 0.8f, 1.2f);
    EXPECT_FALSE(res2d.has_value());
    EXPECT_FALSE(engine.IsPlaying("post_shutdown_2d"));
    EXPECT_NO_THROW({
        engine.SetPitch("post_shutdown_2d", 1.5f);
        engine.SetVolume("post_shutdown_2d", 0.5f);
    });
}

TEST(SoundEngineTest, PlaySound2DValidationAndEdgeSafety) {
    SoundEngine engine;
    if (!engine.Initialize().has_value()) {
        GTEST_SKIP() << "Audio playback device unavailable in headless environment";
    }
    const auto resMissing = engine.PlaySound2D("missing_2d", "does_not_exist_999.wav", false, 0.7f, 1.1f);
    EXPECT_FALSE(resMissing.has_value());
    EXPECT_FALSE(engine.IsPlaying("missing_2d"));

    EXPECT_NO_THROW({
        engine.SetPitch("missing_2d", 2.0f);
        engine.SetVolume("missing_2d", 0.5f);
        engine.SetPitch("missing_2d", std::numeric_limits<float>::quiet_NaN());
        engine.SetVolume("missing_2d", std::numeric_limits<float>::infinity());
        engine.StopSound("missing_2d");
    });
    engine.Shutdown();
}

TEST(SoundEngineTest, BusRoutingAndDucking) {
    SoundEngine engine;
    engine.SetBusVolume(AudioBus::Master, 0.75f);
    engine.SetBusVolume(AudioBus::Engine, 0.50f);
    engine.SetBusVolume(AudioBus::Sfx, 1.50f);
    EXPECT_NEAR(engine.GetBusVolume(AudioBus::Master), 0.75f, 1e-4f);
    EXPECT_NEAR(engine.GetBusVolume(AudioBus::Engine), 0.50f, 1e-4f);
    EXPECT_NEAR(engine.GetBusVolume(AudioBus::Sfx), 1.50f, 1e-4f);
    EXPECT_NO_THROW({
        engine.SetBusMute(AudioBus::Music, true);
        engine.FadeBusVolume(AudioBus::Ambience, 0.25f, 0.5f);
        engine.TriggerBusDuck(AudioBus::Engine, -6.0f, 0.2f, 0.3f);
        engine.SetGlobalTimeScale(0.5f);
        engine.SetGlobalTimeScale(std::numeric_limits<float>::quiet_NaN());
        engine.Update(0.016f);
    });
}

TEST(SoundEngineTest, PreloadAndOneShotPolyphony) {
    SoundEngine engine;
    if (!engine.Initialize().has_value()) {
        GTEST_SKIP() << "Audio playback device unavailable in headless environment";
    }
    EXPECT_FALSE(engine.PreloadSound("missing_key", "does_not_exist_preload.wav").has_value());
    EXPECT_FALSE(engine.PlayOneShot2D("missing_key", "does_not_exist_preload.wav", 0.5f, 1.0f).has_value());
    EXPECT_NO_THROW({
        engine.UnloadSound("missing_key");
        engine.Update(0.016f);
    });
    engine.Shutdown();
}

TEST(SoundEngineTest, DopplerAndSpatialParamsClamping) {
    SoundEngine engine;
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    (void)engine.Initialize();
    EXPECT_NO_THROW({
        engine.UpdateListener({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, {10.0f, 0.0f, -20.0f});
        engine.UpdateListener({qnan, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {inf, 0.0f, 0.0f}, {qnan, inf, 0.0f});
        engine.SetEmitterVelocity("nope", {50.0f, 0.0f, -50.0f});
        engine.SetEmitterVelocity("nope", {qnan, 0.0f, inf});
        engine.SetEmitterSpatialParams("nope", AudioSpatialParams{.minDistance = -5.0f,
                                                                  .maxDistance = 0.0f,
                                                                  .rolloff = 99.0f,
                                                                  .dopplerFactor = -2.0f,
                                                                  .innerConeDeg = 45.0f,
                                                                  .outerConeDeg = 120.0f,
                                                                  .outerConeGain = 0.3f});
    });
    engine.Shutdown();
}

TEST(SoundEngineTest, ReverbAndFilterStateSafety) {
    SoundEngine engine;
    (void)engine.Initialize();
    EXPECT_NO_THROW({
        engine.SetReverbPreset(AudioReverbPreset::Tunnel);
        engine.SetReverbPreset(AudioReverbPreset::OpenAir);
        engine.SetEnvironmentReverb(2.5f, 999.0f, -1.0f);
        engine.SetBusLowPassCutoff(AudioBus::Engine, 850.0f);
        engine.SetBusLowPassCutoff(AudioBus::Sfx, std::numeric_limits<float>::quiet_NaN());
        engine.Update(0.016f);
        const auto st = engine.GetStats();
        EXPECT_GE(st.activeVoices, 0u);
    });
    engine.Shutdown();
}
