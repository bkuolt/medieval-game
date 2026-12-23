/**
 * @file RacerHud.cpp
 * @brief Arcade racing HUD implementation with RPM/slip/boost bars, rival gap tower, game modes, and medals.
 */
#include "render/RacerHud.hpp"
#include "core/Log.hpp"
#include "render/RacerPaths.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>

namespace racer::render {

namespace {

std::string FormatRaceTime(double sec) {
    const double clamped{std::max(0.0, sec)};
    const int totalCs{static_cast<int>(std::floor(clamped * 100.0 + 1e-6))};
    const int mins{totalCs / 6000};
    const int secs{(totalCs / 100) % 60};
    const int cs{totalCs % 100};
    return std::format("{}:{:02d}.{:02d}", mins, secs, cs);
}

const char* DriftStateName(sim::DriftState s) noexcept {
    switch (s) {
    case sim::DriftState::NormalGrip:
        return "Grip";
    case sim::DriftState::DriftInitiation:
        return "Init";
    case sim::DriftState::ActiveDrift:
        return "DRIFT";
    case sim::DriftState::DriftExitBoost:
        return "ExitBoost";
    case sim::DriftState::WallSlide:
        return "WallSlide";
    case sim::DriftState::Airborne:
        return "Airborne";
    }
    return "Grip";
}

const char* GameModeName(sim::GameMode m) noexcept {
    switch (m) {
    case sim::GameMode::ArcadeRace:
        return "Arcade Race";
    case sim::GameMode::TimeTrial:
        return "Time Trial";
    case sim::GameMode::DriftAttack:
        return "Drift Attack";
    case sim::GameMode::GrandPrix:
        return "Grand Prix";
    case sim::GameMode::Eliminator:
        return "Eliminator";
    }
    return "Arcade Race";
}

const char* ComputeMedalLabel(sim::GameMode mode, double totalTimeSec, int32_t driftPts,
                              const sim::TrackMedalsDef* medals) noexcept {
    if (!medals) {
        return "FINISH";
    }
    if (mode == sim::GameMode::DriftAttack) {
        if (driftPts >= medals->driftGold) return "GOLD";
        if (driftPts >= medals->driftSilver) return "SILVER";
        if (driftPts >= medals->driftBronze) return "BRONZE";
        return "FINISH";
    }
    if (totalTimeSec <= medals->platinumSec) return "PLATINUM";
    if (totalTimeSec <= medals->goldSec) return "GOLD";
    if (totalTimeSec <= medals->silverSec) return "SILVER";
    if (totalTimeSec <= medals->bronzeSec) return "BRONZE";
    return "FINISH";
}

std::string ResolveHudFontPath() {
    namespace fs = std::filesystem;
    const std::array<std::string, 5> candidates{
        ResolveGamePath("assets/fonts/Exo2-ExtraBoldItalic.ttf"),
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBoldOblique.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-BoldOblique.ttf",
    };
    for (const auto& c : candidates) {
        if (fs::is_regular_file(c)) {
            return c;
        }
    }
    return {};
}

} // namespace

bgl::core::Result<void> RacerHud::Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                             const sim::CarConfig& initialCarCfg, RacerHudCallbacks callbacks) {
    cb_ = std::move(callbacks);
    liveTuningCfg_ = initialCarCfg;

    if (auto res{ui_.Initialize(device, swapchainFormat, 1u)}; !res) {
        return res;
    }
    const std::string fontPath{ResolveHudFontPath()};
    if (!fontPath.empty()) {
        (void)ui_.SetDefaultFont(fontPath, 28.0f);
    }
    ready_ = true;

    auto& st{ui_.Style()};
    st.accent = {0.10f, 0.88f, 0.98f, 1.0f};
    st.windowBg = {0.06f, 0.09f, 0.14f, 0.86f};
    st.panelBg = {0.06f, 0.09f, 0.14f, 0.78f};

    const bgl::ui::TextStyle outlinedTag{
        .tabularDigits = true,
        .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
        .outlineWidth = 2.6f,
    };
    const bgl::ui::TextStyle outlinedBig{
        .tabularDigits = true,
        .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
        .outlineWidth = 3.2f,
    };
    const bgl::ui::TextStyle outlinedGap{
        .wordWrap = false,
        .tabularDigits = true,
        .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
        .outlineWidth = 2.1f,
    };
    const bgl::ui::WidgetStyle transparentCard{
        .backgroundColor = glm::vec4{0.0f, 0.0f, 0.0f, 0.0f},
        .borderColor = glm::vec4{0.0f, 0.0f, 0.0f, 0.0f},
        .borderWidth = 0.0f,
    };

    // 1. Top-Left: Transparent floating POS / LAP / TIME + 3-line Rival Gap Tower
    topLeftPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .x = 22.0f,
        .y = 18.0f,
        .width = 290.0f,
        .anchor = bgl::ui::Anchor::TopLeft,
        .frosted = false,
        .showShadow = false,
        .hoverable = false,
        .accentBar = false,
    });
    topLeftPanel_.SetStyle(transparentCard);
    posValLbl_ = topLeftPanel_.AddLabel({.text = "POS 6/6", .color = {1.0f, 0.88f, 0.24f, 1.0f}, .style = outlinedBig});
    lapTagLbl_ = topLeftPanel_.AddLabel({.text = "LAP", .color = {0.90f, 0.95f, 1.0f, 0.95f}, .style = outlinedTag});
    lapValLbl_ = topLeftPanel_.AddLabel({.text = "1/3", .color = {1.0f, 1.0f, 1.0f, 1.0f}, .style = outlinedBig});
    timeTagLbl_ = topLeftPanel_.AddLabel({.text = "TIME", .color = {0.90f, 0.95f, 1.0f, 0.95f}, .style = outlinedTag});
    timeValLbl_ = topLeftPanel_.AddLabel({.text = "0:00.00", .color = {1.0f, 1.0f, 1.0f, 1.0f}, .style = outlinedBig});
    gapTowerLbl_ = topLeftPanel_.AddLabel({.text = "", .color = {0.86f, 0.94f, 1.0f, 0.95f}, .style = outlinedGap});

    // 2. Bottom-Right: Speed / Gear + RPM Bar + Slip Angle Bar + -12 deg skewed cyan BOOST/OVERDRIVE bar
    bottomRightPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .x = 24.0f,
        .y = 20.0f,
        .width = 276.0f,
        .anchor = bgl::ui::Anchor::BottomRight,
        .frosted = false,
        .showShadow = false,
        .hoverable = false,
        .accentBar = false,
    });
    bottomRightPanel_.SetStyle(transparentCard);
    speedValLbl_ = bottomRightPanel_.AddLabel({
        .text = "000 KM/H",
        .color = {1.0f, 1.0f, 1.0f, 1.0f},
        .style = bgl::ui::TextStyle{.align = bgl::ui::TextAlign::Right,
                                    .tabularDigits = true,
                                    .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
                                    .outlineWidth = 3.2f},
    });
    gearLbl_ = bottomRightPanel_.AddLabel({
        .text = "GEAR 1",
        .color = {0.82f, 0.94f, 1.0f, 1.0f},
        .style = bgl::ui::TextStyle{.align = bgl::ui::TextAlign::Right,
                                    .tabularDigits = true,
                                    .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
                                    .outlineWidth = 2.6f},
    });
    rpmBar_ = bottomRightPanel_.AddProgress(bgl::ui::ProgressDesc{
        .fraction = 0.0f,
        .label = "",
        .height = 12.0f,
        .smoothAnimation = false,
        .fillColor = {0.20f, 0.94f, 0.45f, 1.0f},
    });
    rpmBar_.SetStyle(bgl::ui::WidgetStyle{.skewX = -0.212f});
    slipBar_ = bottomRightPanel_.AddProgress(bgl::ui::ProgressDesc{
        .fraction = 0.0f,
        .label = "",
        .height = 10.0f,
        .smoothAnimation = false,
        .fillColor = {1.0f, 0.72f, 0.18f, 1.0f},
    });
    slipBar_.SetStyle(bgl::ui::WidgetStyle{.skewX = -0.212f});
    boostBar_ = bottomRightPanel_.AddProgress(bgl::ui::ProgressDesc{
        .fraction = 0.0f,
        .label = "",
        .height = 16.0f,
        .smoothAnimation = true,
        .fillColor = {0.14f, 0.92f, 1.0f, 1.0f},
    });
    boostBar_.SetStyle(bgl::ui::WidgetStyle{.skewX = -0.212f});

    // 3. World-Space Floating DRIFT +1,250 PTS next to rear right quarter
    driftWorldPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .x = 760.0f,
        .y = 500.0f,
        .width = 260.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = false,
        .showShadow = false,
        .hoverable = false,
        .accentBar = false,
        .visible = false,
    });
    driftWorldPanel_.SetStyle(transparentCard);
    driftWorldLbl_ = driftWorldPanel_.AddLabel({
        .text = "DRIFT +0 PTS",
        .color = {1.0f, 0.86f, 0.26f, 1.0f},
        .style = outlinedBig,
    });

    // 4. Dynamic Action Popup
    actionPopupPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .x = 0.0f,
        .y = 110.0f,
        .width = 360.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = false,
        .showShadow = false,
        .hoverable = false,
        .accentBar = false,
        .visible = false,
    });
    actionPopupPanel_.SetStyle(transparentCard);
    actionPopupLbl_ = actionPopupPanel_.AddLabel({
        .text = "",
        .color = {0.20f, 0.96f, 1.0f, 1.0f},
        .style = bgl::ui::TextStyle{.align = bgl::ui::TextAlign::Center,
                                    .tabularDigits = true,
                                    .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
                                    .outlineWidth = 3.0f},
    });

    // 5. Top-Center Banner (Countdown / GO! / Wrong Way / Split Delta / Photo Hint)
    centerBannerPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .x = 0.0f,
        .y = 26.0f,
        .width = 480.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = false,
        .showShadow = false,
        .hoverable = false,
        .accentBar = false,
        .visible = false,
    });
    centerBannerPanel_.SetStyle(transparentCard);
    centerBannerLbl_ = centerBannerPanel_.AddLabel({
        .text = "READY",
        .color = {1.0f, 0.90f, 0.25f, 1.0f},
        .style = bgl::ui::TextStyle{.align = bgl::ui::TextAlign::Center,
                                    .tabularDigits = true,
                                    .outlineColor = {0.0f, 0.0f, 0.0f, 0.95f},
                                    .outlineWidth = 3.6f},
    });

    // 6. Finish Summary Card
    finishPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .title = "RACE COMPLETE!",
        .x = 0.0f,
        .y = 0.0f,
        .width = 400.0f,
        .anchor = bgl::ui::Anchor::Center,
        .frosted = true,
        .accentBar = true,
        .visible = false,
    });
    finishBodyLbl_ = finishPanel_.AddLabel({
        .text = "",
        .color = {0.95f, 0.98f, 1.0f, 1.0f},
        .style = bgl::ui::TextStyle{.wordWrap = true, .tabularDigits = true},
    });
    finishPanel_.AddButton("Instant Restart [R]", [this]() {
        if (cb_.onRestart) {
            cb_.onRestart();
        }
    });

    // 7. F3 Telemetry Overlay (Top-Right below Minimap)
    telemetryPanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .title = "Telemetry [F3]",
        .x = 18.0f,
        .y = 228.0f,
        .width = 270.0f,
        .anchor = bgl::ui::Anchor::TopRight,
        .frosted = true,
        .accentBar = true,
        .visible = false,
    });
    telemetryLbl_ = telemetryPanel_.AddLabel({
        .text = "FPS: 60.0",
        .color = {0.86f, 0.95f, 1.0f, 1.0f},
        .style = bgl::ui::TextStyle{.wordWrap = true, .tabularDigits = true},
    });

    // 8. F4 Live Tuning Drawer
    tuningPanel_ = ui_.CreateWindow("Live Tuning [F4]", 18.0f, 165.0f, 290.0f);
    tuningPanel_.SetVisible(false);
    auto applyTuning = [this](float) {
        if (cb_.onTuningChanged) {
            cb_.onTuningChanged(liveTuningCfg_);
        }
    };
    tuningPanel_.AddSlider({.label = "Top Speed (km/h)",
                            .min = 160.0f,
                            .max = 320.0f,
                            .step = 5.0f,
                            .value = liveTuningCfg_.physics.topSpeedNormalKmh,
                            .bind = &liveTuningCfg_.physics.topSpeedNormalKmh,
                            .format = "{:.0f}",
                            .onChange = applyTuning});
    tuningPanel_.AddSlider({.label = "Base Accel (m/s2)",
                            .min = 10.0f,
                            .max = 36.0f,
                            .step = 0.5f,
                            .value = liveTuningCfg_.physics.baseAccelMs2,
                            .bind = &liveTuningCfg_.physics.baseAccelMs2,
                            .format = "{:.1f}",
                            .onChange = applyTuning});
    tuningPanel_.AddSlider({.label = "Drift Retention",
                            .min = 0.75f,
                            .max = 1.0f,
                            .step = 0.01f,
                            .value = liveTuningCfg_.drift.speedRetention,
                            .bind = &liveTuningCfg_.drift.speedRetention,
                            .format = "{:.2f}",
                            .onChange = applyTuning});
    tuningPanel_.AddSlider({.label = "Chase Dist (m)",
                            .min = 3.5f,
                            .max = 9.0f,
                            .step = 0.1f,
                            .value = liveTuningCfg_.camera.chaseDistM,
                            .bind = &liveTuningCfg_.camera.chaseDistM,
                            .format = "{:.1f}",
                            .onChange = applyTuning});
    tuningPanel_.AddSlider({.label = "FOV Base (deg)",
                            .min = 45.0f,
                            .max = 80.0f,
                            .step = 1.0f,
                            .value = liveTuningCfg_.camera.fovBaseDeg,
                            .bind = &liveTuningCfg_.camera.fovBaseDeg,
                            .format = "{:.0f}",
                            .onChange = applyTuning});
    tuningPanel_.AddButton("Save coupe.json", [this]() {
        if (cb_.onSaveCarConfig && cb_.onSaveCarConfig(liveTuningCfg_)) {
            ui_.ShowToast("Saved coupe.json", bgl::ui::MessageBoxType::Confirm, 2.2f);
        } else {
            ui_.ShowToast("Failed to save coupe.json", bgl::ui::MessageBoxType::Error, 2.5f);
        }
    });

    // 9. Pause / Track / Car / Mode / Weather / Time / Ghost Menu
    pausePanel_ = ui_.CreatePanel(bgl::ui::PanelDesc{
        .title = "RACE MENU [TAB / P]",
        .x = 0.0f,
        .y = 0.0f,
        .width = 340.0f,
        .anchor = bgl::ui::Anchor::Center,
        .frosted = true,
        .accentBar = true,
        .visible = false,
    });
    pausePanel_.AddButton("Resume [Tab / P]", [this]() {
        if (cb_.onResume) cb_.onResume();
    });
    pausePanel_.AddButton("Restart [R]", [this]() {
        if (cb_.onRestart) cb_.onRestart();
    });
    gameModeBtn_ = pausePanel_.AddButton("Mode: Arcade Race", [this]() {
        if (cb_.onCycleGameMode) cb_.onCycleGameMode();
    });
    pausePanel_.AddButton("Track: Coral Coast (Beach)", [this]() {
        if (cb_.onSelectTrack) cb_.onSelectTrack("data/tracks/coral_coast.json");
    });
    pausePanel_.AddButton("Track: Alpine Ridge (Mountain)", [this]() {
        if (cb_.onSelectTrack) cb_.onSelectTrack("data/tracks/alpine_ridge.json");
    });
    pausePanel_.AddButton("Track: Red Rock (Canyon)", [this]() {
        if (cb_.onSelectTrack) cb_.onSelectTrack("data/tracks/red_rock_arch.json");
    });
    pausePanel_.AddButton("Track: Bay Bridge Metro (City)", [this]() {
        if (cb_.onSelectTrack) cb_.onSelectTrack("data/tracks/bay_bridge_metro.json");
    });
    pausePanel_.AddButton("Car: Azure GT Coupe", [this]() {
        if (cb_.onSelectCar) cb_.onSelectCar("data/cars/coupe.json");
    });
    pausePanel_.AddButton("Car: Apex S Drift Spec", [this]() {
        if (cb_.onSelectCar) cb_.onSelectCar("data/cars/apex_s.json");
    });
    pausePanel_.AddButton("Car: Phantom R Prototype", [this]() {
        if (cb_.onSelectCar) cb_.onSelectCar("data/cars/phantom_r.json");
    });
    pausePanel_.AddButton("Cycle Time: Day / Sunset / Night [F6]", [this]() {
        if (cb_.onCycleTimeOfDay) cb_.onCycleTimeOfDay();
    });
    pausePanel_.AddButton("Toggle Weather: Clear / Rain [F7]", [this]() {
        if (cb_.onToggleWeather) cb_.onToggleWeather();
    });
    pausePanel_.AddButton("Toggle Best-Lap Ghost", [this]() {
        if (cb_.onToggleGhost) cb_.onToggleGhost();
    });
    pausePanel_.AddButton("AI Difficulty: Easy/Normal/Pro/Ace", [this]() {
        if (cb_.onCycleAiDifficulty) cb_.onCycleAiDifficulty();
    });
    pausePanel_.AddButton("Cycle Car Livery Paint [L]", [this]() {
        if (cb_.onCycleLivery) cb_.onCycleLivery();
    });
    pausePanel_.AddButton("Units: KM/H / MPH [U]", [this]() {
        if (cb_.onToggleUnits) cb_.onToggleUnits();
    });
    pausePanel_.AddButton("Colorblind Palette [C]", [this]() {
        if (cb_.onCycleColorblind) cb_.onCycleColorblind();
    });
    pausePanel_.AddButton("Instant Replay [I]", [this]() {
        if (cb_.onToggleReplay) cb_.onToggleReplay();
    });
    pausePanel_.AddButton("Quit Game [Esc]", [this]() {
        if (cb_.onQuit) cb_.onQuit();
    });

    return {};
}

void RacerHud::ShowLoading(const std::string& title, const std::string& status, float progress01) {
    if (ready_) {
        ui_.ShowLoadingScreen(title, progress01, status);
    }
}

void RacerHud::UpdateLoading(float progress01, const std::string& status) {
    if (ready_) {
        ui_.UpdateLoadingProgress(progress01, status);
    }
}

void RacerHud::HideLoading(bool immediate) {
    if (ready_) {
        ui_.HideLoadingScreen(immediate);
    }
}

void RacerHud::Update(float dt, uint32_t vpW, uint32_t vpH, bgl::ui::UiInputState& uiInput,
                      const sim::ArcadeCarState& car, const sim::RaceSessionState& session,
                      std::span<const sim::SimEvent> events, const glm::mat4& viewProj,
                      const RacerHudTelemetry& telemetry, bool paused, bool showTelemetry, bool showTuning,
                      bool newRecordAchieved, const app::TrackRecord* trackRecord, const RacerHudExtra& extra) {
    if (!ready_) {
        return;
    }

    if (extra.photoMode && !paused) {
        topLeftPanel_.SetVisible(false);
        bottomRightPanel_.SetVisible(false);
        driftWorldPanel_.SetVisible(false);
        actionPopupPanel_.SetVisible(false);
        finishPanel_.SetVisible(false);
        telemetryPanel_.SetVisible(showTelemetry);
        tuningPanel_.SetVisible(false);
        pausePanel_.SetVisible(false);
        const float bannerX{std::max(0.0f, (static_cast<float>(vpW) - 480.0f) * 0.5f)};
        centerBannerPanel_.SetPosition(bannerX, static_cast<float>(vpH) - 68.0f);
        centerBannerLbl_.SetText(
            std::format("PHOTO MODE [H]  [/] DoF  [G] {}  [F12] Shot", extra.photoGradeName));
        centerBannerLbl_.SetColor({0.88f, 0.96f, 1.0f, 1.0f});
        centerBannerPanel_.SetVisible(true);
        ui_.Update(dt, vpW, vpH, uiInput);
        uiInput.BeginFrame();
        return;
    }

    topLeftPanel_.SetVisible(true);
    bottomRightPanel_.SetVisible(true);

    const int speedInt{
        static_cast<int>(std::lround(extra.useMph ? (car.speedKmh * 0.621371f) : car.speedKmh))};
    if (extra.gameMode == sim::GameMode::DriftAttack) {
        posValLbl_.SetText(std::format("DRIFT {} PTS", car.totalDriftPts));
    } else if (extra.gameMode == sim::GameMode::TimeTrial) {
        posValLbl_.SetText("TIME TRIAL");
    } else if (extra.gameMode == sim::GameMode::Eliminator) {
        posValLbl_.SetText(std::format("ELIM {}/{}  {:.0f}s", extra.eliminatorActiveCount, session.totalRacers,
                                       std::max(0.0f, extra.eliminatorTimerSec)));
    } else {
        posValLbl_.SetText(std::format("POS {}/{}", session.racePosition, session.totalRacers));
    }
    lapValLbl_.SetText(std::format("{}/{}", session.currentLap, session.totalLaps));
    timeValLbl_.SetText(FormatRaceTime(session.totalRaceTimeSec));

    // Compact 3-line Rival Gap Tower
    if (!extra.gaps.empty() && extra.gameMode != sim::GameMode::TimeTrial &&
        extra.gameMode != sim::GameMode::DriftAttack) {
        std::string tower{};
        const size_t n{std::min<size_t>(extra.gaps.size(), 3u)};
        for (size_t i{0}; i < n; ++i) {
            const auto& g{extra.gaps[i]};
            if (i > 0) tower.push_back('\n');
            tower += std::format("{} {} {:+.1f}s", g.ahead ? "^" : "v", g.name, g.ahead ? g.gapSec : -g.gapSec);
        }
        gapTowerLbl_.SetText(tower);
        gapTowerLbl_.SetVisible(true);
    } else {
        gapTowerLbl_.SetVisible(false);
    }

    speedValLbl_.SetText(std::format("{:03d} {}", speedInt, extra.useMph ? "MPH" : "KM/H"));
    if (car.isReversing) {
        gearLbl_.SetText("GEAR R");
        gearLbl_.SetColor({1.0f, 0.45f, 0.35f, 1.0f});
    } else if (car.rpm01 > 0.92f && car.gear < 6) {
        gearLbl_.SetText(std::format("GEAR {}  SHIFT!", car.gear));
        gearLbl_.SetColor({1.0f, 0.32f, 0.24f, 1.0f});
    } else {
        gearLbl_.SetText(std::format("GEAR {}", car.gear));
        gearLbl_.SetColor({0.82f, 0.94f, 1.0f, 1.0f});
    }

    // RPM progress bar with dynamic color ramp (green -> cyan -> yellow -> red)
    const float rpmClamped{std::clamp(car.rpm01, 0.0f, 1.0f)};
    glm::vec4 rpmCol{0.20f, 0.92f, 0.42f, 1.0f};
    if (rpmClamped > 0.90f) {
        rpmCol = {1.0f, 0.24f, 0.20f, 1.0f};
    } else if (rpmClamped > 0.72f) {
        rpmCol = {1.0f, 0.84f, 0.16f, 1.0f};
    } else if (rpmClamped > 0.48f) {
        rpmCol = {0.16f, 0.90f, 1.0f, 1.0f};
    }
    rpmBar_.SetColor(rpmCol);
    rpmBar_.SetProgress(rpmClamped, rpmClamped > 0.92f ? "SHIFT!" : std::format("RPM {:3.0f}%", rpmClamped * 100.0f));

    // Drift Slip Angle bar
    const float slip01{std::clamp(std::abs(car.slipAngleDeg) / 40.0f, 0.0f, 1.0f)};
    const bool activeDrift{car.driftState == sim::DriftState::ActiveDrift};
    slipBar_.SetColor(activeDrift ? glm::vec4{1.0f, 0.76f, 0.18f, 1.0f} : glm::vec4{0.46f, 0.72f, 0.95f, 0.85f});
    slipBar_.SetProgress(slip01, activeDrift ? std::format("SLIP {:.0f} deg", std::abs(car.slipAngleDeg)) : "SLIP");

    // Colorblind-safe accent palette (Beta-17)
    glm::vec4 cbAccent{0.10f, 0.88f, 0.98f, 1.0f};
    glm::vec4 cbGood{0.25f, 0.95f, 0.45f, 1.0f};
    glm::vec4 cbBad{1.0f, 0.30f, 0.25f, 1.0f};
    if (extra.colorblindMode == 1u || extra.colorblindMode == 2u) {
        // Deuteranopia / Protanopia: Blue vs Amber
        cbAccent = {0.22f, 0.68f, 1.0f, 1.0f};
        cbGood = {0.22f, 0.68f, 1.0f, 1.0f};
        cbBad = {1.0f, 0.70f, 0.14f, 1.0f};
    } else if (extra.colorblindMode == 3u) {
        // Tritanopia: Cyan vs Coral
        cbAccent = {0.10f, 0.92f, 0.92f, 1.0f};
        cbGood = {0.16f, 0.94f, 0.94f, 1.0f};
        cbBad = {1.0f, 0.34f, 0.42f, 1.0f};
    }
    ui_.Style().accent = cbAccent;

    // Boost / Overdrive bar
    const bool boostReady{car.boostPercent >= 33.3f};
    if (car.isOverdrive) {
        boostBar_.SetColor({0.72f, 0.28f, 1.0f, 1.0f});
        boostBar_.SetProgress(std::clamp(car.boostPercent / 100.0f, 0.0f, 1.0f), "OVERDRIVE!");
    } else {
        boostBar_.SetColor(cbAccent);
        const std::string boostStatus{car.boostActive ? "NITRO!" : (boostReady ? "BOOST READY" : "BOOST")};
        boostBar_.SetProgress(std::clamp(car.boostPercent / 100.0f, 0.0f, 1.0f), boostStatus);
    }

    gameModeBtn_.SetText(std::format("Mode: {}", GameModeName(extra.gameMode)));

    // Event popups & tweens
    for (const auto& ev : events) {
        switch (ev.type) {
        case sim::SimEventType::DriftBank:
            driftWorldLbl_.PulseScale(1.25f, 0.28f);
            break;
        case sim::SimEventType::ComboLost:
            driftWorldLbl_.Shake(7.0f, 0.35f);
            actionPopupLbl_.SetText("COMBO LOST!");
            actionPopupLbl_.SetColor({1.0f, 0.30f, 0.26f, 1.0f});
            actionPopupTimer_ = 1.1f;
            break;
        case sim::SimEventType::DriftSwitch:
            actionPopupLbl_.SetText(std::format("DRIFT SWITCH x{}!", ev.intVal));
            actionPopupLbl_.SetColor({0.20f, 0.96f, 1.0f, 1.0f});
            actionPopupTimer_ = 1.1f;
            break;
        case sim::SimEventType::CloseWallBonus:
            actionPopupLbl_.SetText("CLOSE! +350");
            actionPopupLbl_.SetColor({1.0f, 0.88f, 0.25f, 1.0f});
            actionPopupTimer_ = 1.0f;
            break;
        case sim::SimEventType::CurbBonus:
            actionPopupLbl_.SetText("CURB! +150");
            actionPopupLbl_.SetColor({1.0f, 0.65f, 0.22f, 1.0f});
            actionPopupTimer_ = 0.9f;
            break;
        case sim::SimEventType::ApexHit:
            actionPopupLbl_.SetText("APEX! +200");
            actionPopupLbl_.SetColor({0.30f, 1.0f, 0.56f, 1.0f});
            actionPopupTimer_ = 1.0f;
            break;
        case sim::SimEventType::NearMiss:
            actionPopupLbl_.SetText("NEAR MISS! +350");
            actionPopupLbl_.SetColor({1.0f, 0.92f, 0.28f, 1.0f});
            actionPopupTimer_ = 1.05f;
            break;
        case sim::SimEventType::OverdriveIgnite:
            actionPopupLbl_.SetText("OVERDRIVE!!");
            actionPopupLbl_.SetColor({0.78f, 0.36f, 1.0f, 1.0f});
            actionPopupTimer_ = 1.2f;
            break;
        case sim::SimEventType::PuddleSplash:
            actionPopupLbl_.SetText("AQUAPLANE!");
            actionPopupLbl_.SetColor({0.35f, 0.85f, 1.0f, 1.0f});
            actionPopupTimer_ = 0.7f;
            break;
        case sim::SimEventType::ExitBoost: {
            const char* tierName{(ev.intVal >= 3) ? "ULTRA EXIT BOOST!"
                                                  : ((ev.intVal == 2) ? "SUPER EXIT BOOST!" : "MINI EXIT BOOST!")};
            actionPopupLbl_.SetText(tierName);
            actionPopupLbl_.SetColor({0.18f, 0.95f, 1.0f, 1.0f});
            actionPopupTimer_ = 1.0f;
            break;
        }
        case sim::SimEventType::BoostPad:
            actionPopupLbl_.SetText("BOOST PAD +20%!");
            actionPopupLbl_.SetColor({0.15f, 0.98f, 1.0f, 1.0f});
            actionPopupTimer_ = 0.9f;
            break;
        case sim::SimEventType::SlipstreamActive:
            actionPopupLbl_.SetText("SLIPSTREAM!");
            actionPopupLbl_.SetColor({0.35f, 0.95f, 1.0f, 1.0f});
            actionPopupTimer_ = 1.0f;
            break;
        case sim::SimEventType::AirborneLand:
            actionPopupLbl_.SetText(std::format("AIR TIME +{} PTS!", ev.intVal));
            actionPopupLbl_.SetColor({1.0f, 0.88f, 0.25f, 1.0f});
            actionPopupTimer_ = 1.2f;
            break;
        default:
            break;
        }
    }

    if (actionPopupTimer_ > 0.0f) {
        actionPopupTimer_ = std::max(0.0f, actionPopupTimer_ - dt);
        const float px{std::max(0.0f, (static_cast<float>(vpW) - 360.0f) * 0.5f)};
        actionPopupPanel_.SetPosition(px, 108.0f);
        actionPopupPanel_.SetVisible(true);
    } else {
        actionPopupPanel_.SetVisible(false);
    }

    // World-to-screen floating DRIFT +1,250 PTS next to rear-right of coupe
    const int32_t pendingPts{static_cast<int32_t>(std::lround(car.pendingDriftPts * car.comboMult))};
    if (pendingPts > 0 || car.driftState == sim::DriftState::ActiveDrift) {
        const glm::vec3 carRight{std::cos(car.yawRad), 0.0f, std::sin(car.yawRad)};
        const glm::vec3 anchorWorld{car.worldPos + carRight * 2.25f + glm::vec3{0.0f, 0.55f, 0.0f}};
        const glm::vec4 clip{viewProj * glm::vec4{anchorWorld, 1.0f}};
        if (clip.w > 0.1f) {
            const glm::vec3 ndc{glm::vec3{clip} / clip.w};
            const float sx{std::clamp((ndc.x * 0.5f + 0.5f) * static_cast<float>(vpW), 24.0f,
                                      std::max(24.0f, static_cast<float>(vpW) - 270.0f))};
            const float sy{std::clamp((0.5f - ndc.y * 0.5f) * static_cast<float>(vpH), 90.0f,
                                      std::max(90.0f, static_cast<float>(vpH) - 110.0f))};
            driftWorldPanel_.SetPosition(sx, sy);
        }
        if (car.comboMult > 1) {
            driftWorldLbl_.SetText(std::format("DRIFT +{} PTS  x{}", pendingPts, car.comboMult));
        } else {
            driftWorldLbl_.SetText(std::format("DRIFT +{} PTS", pendingPts));
        }
        driftWorldPanel_.SetVisible(true);
    } else {
        driftWorldPanel_.SetVisible(false);
    }

    // Center Banner (Countdown / GO! / Wrong Way / Split)
    const float bannerX{std::max(0.0f, (static_cast<float>(vpW) - 480.0f) * 0.5f)};
    std::string bannerText{};
    glm::vec4 bannerCol{1.0f, 0.90f, 0.25f, 1.0f};
    if (extra.replayActive) {
        bannerText = "INSTANT REPLAY  [I] EXIT";
        bannerCol = cbAccent;
    } else if (session.phase == sim::RacePhase::Countdown) {
        const int tick{std::clamp(static_cast<int>(std::ceil(session.countdownTimer / 0.9f)), 1, 3)};
        bannerText = std::format("{}", tick);
    } else if (session.totalRaceTimeSec < 0.85 && session.phase == sim::RacePhase::Racing) {
        bannerText = session.startBoostAwarded ? "GO! START BOOST!" : "GO!";
        bannerCol =
            session.startBoostAwarded ? glm::vec4{0.15f, 0.95f, 1.0f, 1.0f} : glm::vec4{0.35f, 1.0f, 0.45f, 1.0f};
    } else if (extra.playerEliminated) {
        bannerText = "ELIMINATED!";
        bannerCol = {1.0f, 0.22f, 0.20f, 1.0f};
    } else if (session.wrongWay) {
        bannerText = "WRONG WAY!";
        bannerCol = {1.0f, 0.25f, 0.25f, 1.0f};
    } else if (session.phase == sim::RacePhase::Racing && session.totalRaceTimeSec > 6.0 && car.speedKmh < 8.0f) {
        bannerText = "STUCK? PRESS [R] TO RESET";
        bannerCol = {1.0f, 0.82f, 0.28f, 1.0f};
    } else if (session.cutPenaltyTimerSec > 0.0f) {
        bannerText = std::format("CUT PENALTY {:.1f}s", session.cutPenaltyTimerSec);
        bannerCol = {1.0f, 0.35f, 0.20f, 1.0f};
    } else if (session.currentLapInvalidated) {
        bannerText = "LAP INVALIDATED (TRACK CUT)";
        bannerCol = {1.0f, 0.30f, 0.25f, 1.0f};
    } else if (session.cutWarningActive) {
        bannerText = "TRACK LIMIT WARNING";
        bannerCol = {1.0f, 0.78f, 0.20f, 1.0f};
    } else if (session.splitBannerTimerSec > 0.0f) {
        bannerText = std::format("SPLIT {:+.2f}s", session.lastSplitDeltaSec);
        bannerCol = (session.lastSplitDeltaSec <= 0.0) ? cbGood : cbBad;
    } else if (extra.liveDeltaSec.has_value() && session.phase == sim::RacePhase::Racing && car.s > 25.0f) {
        const float d{*extra.liveDeltaSec};
        bannerText = std::format("PB {:+.2f}s", d);
        bannerCol = (d <= 0.0f) ? cbGood : cbBad;
    }
    if (bannerText.empty()) {
        centerBannerPanel_.SetVisible(false);
    } else {
        centerBannerPanel_.SetPosition(bannerX, 24.0f);
        centerBannerLbl_.SetText(bannerText);
        centerBannerLbl_.SetColor(bannerCol);
        centerBannerPanel_.SetVisible(true);
    }

    // Finish Summary Card with Medal + NearMiss + Apex + GP Points
    if (session.phase == sim::RacePhase::Finished && !paused) {
        const std::string bestStr{(trackRecord && trackRecord->bestTotalTimeSec > 0.0)
                                      ? FormatRaceTime(trackRecord->bestTotalTimeSec)
                                      : FormatRaceTime(session.totalRaceTimeSec)};
        const char* medal{ComputeMedalLabel(extra.gameMode, session.totalRaceTimeSec, car.totalDriftPts, extra.medals)};
        std::string extraLine{};
        if (extra.gameMode == sim::GameMode::GrandPrix) {
            extraLine = std::format("\nGrand Prix Round {}  |  Total GP Points: {}", extra.grandPrixRound,
                                    extra.grandPrixPts);
        }
        if (!extra.standings.empty()) {
            extraLine += "\n";
            for (size_t i{0}; i < std::min<size_t>(6u, extra.standings.size()); ++i) {
                const auto& st{extra.standings[i]};
                if (extra.gameMode == sim::GameMode::GrandPrix) {
                    extraLine += std::format("P{} {} ({} pts)  ", st.position, st.name, st.gpPoints);
                } else {
                    extraLine += std::format("P{} {} (+{:.1f}s)  ", st.position, st.name, st.gapSec);
                }
                if (i == 2u) extraLine += "\n";
            }
        }
        finishBodyLbl_.SetText(std::format(
            "{}  [{}]\nTotal Time: {}\nLap 1: {}   Lap 2: {}   Lap 3: {}\nBest Time: {}\nDrift: {} PTS  |  Apex: {}  |  "
            "Near Miss: {}{}",
            newRecordAchieved ? "NEW RECORD!" : trackName_, medal, FormatRaceTime(session.totalRaceTimeSec),
            FormatRaceTime(session.lapTimesSec[0]), FormatRaceTime(session.lapTimesSec[1]),
            FormatRaceTime(session.lapTimesSec[2]), bestStr, car.totalDriftPts, car.apexCount, car.nearMissCount,
            extraLine));
        finishPanel_.SetVisible(true);
    } else {
        finishPanel_.SetVisible(false);
    }

    telemetryPanel_.SetVisible(showTelemetry);
    if (showTelemetry) {
        std::string gpuLine{};
        if (!telemetry.gpuTimingsSummary.empty()) {
            gpuLine = std::format("\n{}", telemetry.gpuTimingsSummary);
        }
        telemetryLbl_.SetText(std::format(
            "FPS: {:.1f} ({:.2f} ms)\nState: {}  Slip: {:+.1f} deg\nTrack s: {:.1f} m  d: {:+.2f} m\nVisible: {}  "
            "Occluded: {}\nTracked Heap: {:.2f} MB{}",
            telemetry.fps, 1000.0f / std::max(telemetry.fps, 1.0f), DriftStateName(car.driftState), car.slipAngleDeg,
            car.s, car.d, telemetry.visiblePrimitives, telemetry.occludedPrimitives,
            static_cast<double>(telemetry.trackedHeapBytes) / (1024.0 * 1024.0), gpuLine));
    }

    tuningPanel_.SetVisible(showTuning);
    pausePanel_.SetVisible(paused);

    ui_.Update(dt, vpW, vpH, uiInput);
    uiInput.BeginFrame();
}

void RacerHud::Shutdown() noexcept {
    if (ready_) {
        ui_.Shutdown();
        ready_ = false;
    }
}

} // namespace racer::render
