/**
 * @file GameHud.cpp
 * @brief Implementation of retained SDF HUD using bgl::ui::UiContext.
 */
#include "render/GameHud.hpp"
#include <algorithm>
#include <format>

namespace medieval::render {

bgl::core::Result<void> GameHud::Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                            HudCallbacks callbacks) {
    cb_ = std::move(callbacks);
    if (auto res{ui_.Initialize(device, swapchainFormat, 1)}; !res) {
        return res;
    }
    ui_.SetAccentColor(glm::vec3{0.85f, 0.62f, 0.22f});

    // 1. Title Screen
    titlePanel_ = ui_.CreatePanel({
        .title = "Dorf & Stein — Lebendige Siedlung v0.2",
        .x = 420.0f,
        .y = 240.0f,
        .width = 440.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = true,
        .accentBar = true,
    });
    titlePanel_.AddLabel("52 Assets · 5 Produktionsketten · Baustellen · A*-Logistik");
    titlePanel_.AddButton({.label = "Siedlung betreten", .onClick = [this] {
                               if (cb_.onStartGame)
                                   cb_.onStartGame();
                           }});

    // 2. Top-Left Resource & Quest Bar
    topPanel_ = ui_.CreatePanel({
        .title = "Dorf-Schatzkammer & Meilensteine",
        .x = 14.0f,
        .y = 14.0f,
        .width = 660.0f,
        .anchor = bgl::ui::Anchor::TopLeft,
        .frosted = true,
        .accentBar = true,
    });
    resLabel1_ = topPanel_.AddLabel("Holz: 0 | Bretter: 0 | Rohstein: 0 | Quader: 0 | Erz: 0 | Kohle: 0");
    resLabel2_ = topPanel_.AddLabel("Werkzeug: 0 | Weizen: 0 | Mehl: 0 | Brot: 0 | Äpfel: 0");
    popLabel_ = topPanel_.AddLabel("Siedler: 0/0 (Frei: 0) | Zufriedenheit: 80% | Tiere: 0");
    questLabel_ = topPanel_.AddLabel("Aufträge: ...");

    // 3. Top-Right Controls & F3 Debug
    ctrlPanel_ = ui_.CreatePanel({
        .title = "Welt, Zeit & Save",
        .x = 14.0f,
        .y = 14.0f,
        .width = 330.0f,
        .anchor = bgl::ui::Anchor::TopRight,
        .frosted = true,
    });
    auto speedRow{ctrlPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    speedRow.AddButton("Pause", [this] {
        if (cb_.onSetSpeed)
            cb_.onSetSpeed(0);
    });
    speedRow.AddButton("1x", [this] {
        if (cb_.onSetSpeed)
            cb_.onSetSpeed(1);
    });
    speedRow.AddButton("2x", [this] {
        if (cb_.onSetSpeed)
            cb_.onSetSpeed(2);
    });
    speedRow.AddButton("3x", [this] {
        if (cb_.onSetSpeed)
            cb_.onSetSpeed(3);
    });

    auto envRow{ctrlPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    weatherBtn_ = envRow.AddButton("Wetter: Sonne", [this] {
        if (cb_.onToggleWeather)
            cb_.onToggleWeather();
    });
    instantBtn_ = envRow.AddButton("Sofortbau: AUS", [this] {
        if (cb_.onToggleInstantBuild)
            cb_.onToggleInstantBuild();
    });

    timeSlider_ = ctrlPanel_.AddSlider({
        .label = "Tageszeit",
        .min = 0.0f,
        .max = 24.0f,
        .step = 0.25f,
        .value = 13.5f,
        .format = "{:.1f}h",
        .onChange =
            [this](float h) {
                if (cb_.onSetTimeOfDay)
                    cb_.onSetTimeOfDay(h);
            },
    });

    auto saveRow{ctrlPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    saveRow.AddButton("Speichern (F5)", [this] {
        if (cb_.onSave)
            cb_.onSave();
    });
    saveRow.AddButton("Laden (F9)", [this] {
        if (cb_.onLoad)
            cb_.onLoad();
    });

    debugPanel_ = ui_.CreatePanel({
        .title = "F3 Telemetry",
        .x = 14.0f,
        .y = 220.0f,
        .width = 340.0f,
        .anchor = bgl::ui::Anchor::TopRight,
        .frosted = true,
        .visible = false,
    });
    debugStats_ = debugPanel_.AddLabel("FPS: 60 | 16.6 ms | DC: 0 | Culled: 0");
    debugLodStats_ = debugPanel_.AddLabel("Tris: 0 | LOD0-3: 0/0/0/0 | NPCs: 0");
    debugSpark_ = debugPanel_.AddSparkline({.label = "Frame ms", .minValue = 0.0f, .maxValue = 33.3f, .height = 38.0f});

    // 4. Bottom Build Dock with 4 Tabs
    dockPanel_ = ui_.CreatePanel({
        .title = "Baumenü [B] · [R] Drehen · [H] Foto",
        .x = 14.0f,
        .y = 14.0f,
        .width = 760.0f,
        .anchor = bgl::ui::Anchor::BottomLeft,
        .frosted = true,
        .accentBar = true,
    });
    auto tabs{dockPanel_.AddTabs({.activeTab = 0, .onChange = [this](size_t idx) {
                                      activeTab_ = idx;
                                      for (size_t i{0}; i < tabContainers_.size(); ++i) {
                                          tabContainers_[i].SetVisible(i == idx);
                                      }
                                  }})};
    tabs.SetOptions(std::array<std::string_view, 4>{"Wohnen & Dorf", "Nahrung", "Handwerk", "Wege & Deko"});

    for (size_t i{0}; i < 4; ++i) {
        tabContainers_[i] = dockPanel_.AddContainer({.horizontal = true, .spacing = 6.0f, .visible = (i == 0)});
    }

    auto addBuildBtn = [&](size_t tab, std::string_view label, std::string_view typeId, std::string_view tip) {
        tabContainers_[tab].AddButton({
            .label = std::string{label},
            .onClick =
                [this, id = std::string{typeId}] {
                    if (cb_.onSelectTool)
                        cb_.onSelectTool(sim::BuildToolKind::Building, id);
                },
            .tooltip = std::string{tip},
        });
    };

    // Tab 0: Housing & Village
    addBuildBtn(0, "Strohhaus", "cottage_thatch", "+4 Siedler (6 Holz, 2 Bretter)");
    addBuildBtn(0, "Ziegelhaus", "cottage_tile", "+6 Siedler (6 Holz, 6 Bretter, 4 Quader)");
    addBuildBtn(0, "Vogthaus", "manor_house", "+10 Siedler, +10% Moral");
    addBuildBtn(0, "Brunnen", "village_well", "+15% Zufriedenheit");
    addBuildBtn(0, "Markt", "market_stall", "Verteil-Hub");
    addBuildBtn(0, "Taverne", "tavern", "+25% Moral");
    addBuildBtn(0, "Holzbrücke", "wooden_bridge", "Über Bach bauen");

    // Tab 1: Food
    addBuildBtn(1, "Weizenfeld", "wheat_field", "Erzeugt Weizen (2 Holz)");
    addBuildBtn(1, "Gemüsebeet", "vegetable_patch", "Erzeugt Äpfel/Gemüse (2 Holz)");
    addBuildBtn(1, "Windmühle", "windmill", "Weizen -> Mehl");
    addBuildBtn(1, "Bäckerei", "bakery", "Mehl + Holz -> Brot");

    // Tab 2: Industry
    addBuildBtn(2, "Holzfäller", "woodcutter_shed", "Erzeugt Holzstämme");
    addBuildBtn(2, "Wassermühle", "watermill", "Holz -> Bretter (am Bach)");
    addBuildBtn(2, "Steinbruch", "quarry", "Rohstein + Erz (NW-Hang)");
    addBuildBtn(2, "Steinmetz", "stonemason", "Rohstein -> Quaderstein");
    addBuildBtn(2, "Köhler", "charcoal_kiln", "Holz -> Holzkohle");
    addBuildBtn(2, "Schmiede", "blacksmith", "Erz + Kohle -> Werkzeug (+25% Tempo)");
    addBuildBtn(2, "Lagerhaus", "warehouse", "Logistik-Puffer");

    // Tab 3: Roads, Sculpting, Deco & Demolish
    tabContainers_[3].AddButton("Auswahl", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::Select, "");
    });
    tabContainers_[3].AddButton("Erdweg", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::RoadDirt, "");
    });
    tabContainers_[3].AddButton("Kopfstein", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::RoadCobble, "");
    });
    tabContainers_[3].AddButton("Hügel +", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::SculptRaise, "");
    });
    tabContainers_[3].AddButton("Tal -", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::SculptLower, "");
    });
    tabContainers_[3].AddButton("Ebnen", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::SculptFlatten, "");
    });
    tabContainers_[3].AddButton("Zaun", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::Fence, "fence_segment");
    });
    tabContainers_[3].AddButton("Mauer", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::StoneWall, "stone_wall_segment");
    });
    addBuildBtn(3, "Laterne", "lantern_post", "Warmes Licht bei Nacht/Regen");
    tabContainers_[3].AddButton("Abriss [X]", [this] {
        if (cb_.onSelectTool)
            cb_.onSelectTool(sim::BuildToolKind::Demolish, "");
    });

    modeBadge_ = ui_.CreateBadge({.x = 14.0f, .y = 14.0f, .text = "Auswahl", .visible = false});

    // 5. Bottom-Right Context Inspector
    inspectorPanel_ = ui_.CreatePanel({
        .title = "Inspektor",
        .x = 14.0f,
        .y = 14.0f,
        .width = 330.0f,
        .anchor = bgl::ui::Anchor::BottomRight,
        .frosted = true,
        .accentBar = true,
        .visible = false,
    });
    inspTitle_ = inspectorPanel_.AddLabel("-");
    inspStatus_ = inspectorPanel_.AddLabel("-");
    inspProgress_ = inspectorPanel_.AddProgress({.fraction = 0.0f, .label = "Fortschritt"});
    inspStorage_ = inspectorPanel_.AddLabel("-");
    inspWorkers_ = inspectorPanel_.AddLabel("-");

    auto inspRow1{inspectorPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    workerMinusBtn_ = inspRow1.AddButton("- Arbeiter", [this] {
        if (cb_.onAdjustWorkers && selectedEntityId_ != 0)
            cb_.onAdjustWorkers(selectedEntityId_, -1);
    });
    workerPlusBtn_ = inspRow1.AddButton("+ Arbeiter", [this] {
        if (cb_.onAdjustWorkers && selectedEntityId_ != 0)
            cb_.onAdjustWorkers(selectedEntityId_, 1);
    });

    auto inspRow2{inspectorPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    pauseBtn_ = inspRow2.AddButton("Pause", [this] {
        if (cb_.onTogglePause && selectedEntityId_ != 0)
            cb_.onTogglePause(selectedEntityId_);
    });
    upgradeBtn_ = inspRow2.AddButton("Ausbauen", [this] {
        if (cb_.onUpgradeBuilding && selectedEntityId_ != 0)
            cb_.onUpgradeBuilding(selectedEntityId_);
    });
    demolishBtn_ = inspRow2.AddButton("Abriss", [this] {
        if (cb_.onDemolishBuilding && selectedEntityId_ != 0)
            cb_.onDemolishBuilding(selectedEntityId_);
    });

    followBtn_ = inspectorPanel_.AddButton("Kamera folgt Siedler", [this] {
        if (cb_.onToggleFollowVillager)
            cb_.onToggleFollowVillager();
    });

    for (auto& wb : warningBadges_) {
        wb = ui_.CreateBadge({
            .x = 0.0f,
            .y = 0.0f,
            .text = "!",
            .accentColor = glm::vec4{0.92f, 0.35f, 0.22f, 1.0f},
            .visible = false,
        });
    }

    initialized_ = true;
    return {};
}

void GameHud::Update(float dt, uint32_t width, uint32_t height, const bgl::ui::UiInputState& input) {
    if (!initialized_)
        return;
    ui_.Update(dt, width, height, input);
}

void GameHud::Sync(const sim::UiSnapshot& snap, const glm::mat4& viewProj, uint32_t width, uint32_t height) {
    if (!initialized_)
        return;

    const bool isTitle{snap.screen == sim::GameScreen::Title};
    titlePanel_.SetVisible(isTitle && !photoMode_);
    topPanel_.SetVisible(!isTitle && !photoMode_);
    ctrlPanel_.SetVisible(!isTitle && !photoMode_);
    dockPanel_.SetVisible(!isTitle && !photoMode_);
    debugPanel_.SetVisible(!isTitle && showDebug_ && !photoMode_);

    if (isTitle || photoMode_) {
        inspectorPanel_.SetVisible(false);
        modeBadge_.SetVisible(false);
        for (auto& wb : warningBadges_)
            wb.SetVisible(false);
        return;
    }

    resLabel1_.SetText(
        std::format("Holz: {} | Bretter: {} | Rohstein: {} | Quader: {} | Erz: {} | Kohle: {}",
                    snap.resources.Get(sim::ItemKind::Logs), snap.resources.Get(sim::ItemKind::Planks),
                    snap.resources.Get(sim::ItemKind::RawStone), snap.resources.Get(sim::ItemKind::CutStone),
                    snap.resources.Get(sim::ItemKind::IronOre), snap.resources.Get(sim::ItemKind::Coal)));
    resLabel2_.SetText(std::format("Werkzeug: {} | Weizen: {} | Mehl: {} | Brot: {} | Äpfel: {}",
                                   snap.resources.Get(sim::ItemKind::Tools), snap.resources.Get(sim::ItemKind::Wheat),
                                   snap.resources.Get(sim::ItemKind::Flour), snap.resources.Get(sim::ItemKind::Bread),
                                   snap.resources.Get(sim::ItemKind::Apples)));
    popLabel_.SetText(std::format("Siedler: {}/{} (Frei: {}) | Moral: {}% | Tiere: {} | Tempo: {}x", snap.popTotal,
                                  snap.popCap, snap.popIdle, static_cast<int>(snap.happiness01 * 100.0f),
                                  snap.animalCount, snap.gameSpeed));

    std::string qStr{};
    for (const auto& q : snap.quests) {
        if (!qStr.empty())
            qStr += "  ·  ";
        qStr += (q.completed ? "[OK] " : "[ ] ");
        qStr += q.title;
    }
    questLabel_.SetText(qStr);

    weatherBtn_.SetText(snap.weather == sim::WeatherKind::Rain ? "Wetter: Regen" : "Wetter: Sonne");
    instantBtn_.SetText(snap.instantBuild ? "Sofortbau: AN" : "Sofortbau: AUS");
    timeSlider_.SetFloat(snap.timeOfDay);

    if (showDebug_) {
        debugStats_.SetText(std::format("FPS: {:.0f} | {:.2f} ms | DC: {} | Culled: {}", snap.fps, snap.frameMs,
                                        snap.drawCalls, snap.culledPrimitives));
        debugLodStats_.SetText(std::format("Tris: {} | LOD0-3: {}/{}/{}/{} | NPCs: {} Animals: {}", snap.triangles,
                                           snap.lodCounts[0], snap.lodCounts[1], snap.lodCounts[2], snap.lodCounts[3],
                                           snap.villagerCount, snap.animalCount));
        frameMsHistory_.push_back(snap.frameMs);
        if (frameMsHistory_.size() > 60)
            frameMsHistory_.erase(frameMsHistory_.begin());
        debugSpark_.SetValues(frameMsHistory_);
    }

    if (snap.tool != sim::BuildToolKind::Select) {
        modeBadge_.SetVisible(true);
        modeBadge_.SetPosition(14.0f, static_cast<float>(height) - 185.0f);
        if (snap.tool == sim::BuildToolKind::Building) {
            modeBadge_.SetText(snap.placementValid ? ("Bauen: " + snap.buildTypeId + " [R] Drehen · [LMB]")
                                                   : ("Blockiert: " + snap.placementReason));
        } else if (snap.tool == sim::BuildToolKind::RoadDirt) {
            modeBadge_.SetText("Erdweg ziehen [LMB-Drag] · [RMB] Abbruch");
        } else if (snap.tool == sim::BuildToolKind::RoadCobble) {
            modeBadge_.SetText("Kopfstein ziehen [LMB-Drag] · [RMB] Abbruch");
        } else if (snap.tool == sim::BuildToolKind::Demolish) {
            modeBadge_.SetText("Abriss-Modus: Gebäude anklicken [RMB] Abbruch");
        } else if (snap.tool == sim::BuildToolKind::SculptRaise || snap.tool == sim::BuildToolKind::SculptLower ||
                   snap.tool == sim::BuildToolKind::SculptFlatten) {
            modeBadge_.SetText("Landschaft formen [LMB] · Speichern mit [F5] · [RMB] Abbruch");
        } else {
            modeBadge_.SetText("Ziehen [LMB-Drag] · [RMB] Abbruch");
        }
    } else {
        modeBadge_.SetVisible(false);
    }

    if (snap.selectedBuilding) {
        const auto& b{*snap.selectedBuilding};
        selectedEntityId_ = b.entityId;
        inspectorPanel_.SetVisible(true);
        inspTitle_.SetText(b.displayName);
        inspStatus_.SetText(b.phase == sim::BuildingPhase::Constructing ? "Baustelle (Material/Bau)"
                                                                        : (b.paused ? "Pausiert" : "Aktiv"));
        inspProgress_.SetVisible(true);
        inspProgress_.SetProgress(b.progress01);
        inspWorkers_.SetVisible(true);
        inspWorkers_.SetText(std::format("Arbeiter: {}/{}", b.workersAssigned, b.workersRequired));
        inspStorage_.SetText(
            std::format("In: H{} M{} W{} S{}  |  Out: B{} Br{} Q{}", b.inputs[size_t(sim::ItemKind::Logs)],
                        b.inputs[size_t(sim::ItemKind::Flour)], b.inputs[size_t(sim::ItemKind::Wheat)],
                        b.inputs[size_t(sim::ItemKind::RawStone)], b.outputs[size_t(sim::ItemKind::Bread)],
                        b.outputs[size_t(sim::ItemKind::Planks)], b.outputs[size_t(sim::ItemKind::CutStone)]));
        pauseBtn_.SetVisible(true);
        pauseBtn_.SetText(b.paused ? "Fortsetzen" : "Pausieren");
        demolishBtn_.SetVisible(true);
        workerMinusBtn_.SetVisible(b.workersRequired > 0);
        workerPlusBtn_.SetVisible(b.workersRequired > 0);
        upgradeBtn_.SetVisible(!b.upgradeTo.empty());
        upgradeBtn_.SetEnabled(b.canAffordUpgrade);
        followBtn_.SetVisible(false);
    } else if (snap.selectedVillager) {
        const auto& v{*snap.selectedVillager};
        selectedEntityId_ = v.entityId;
        inspectorPanel_.SetVisible(true);
        inspTitle_.SetText(std::format("Siedler #{}", v.entityId));
        inspStatus_.SetText(v.carrying ? std::format("Trägt {} -> {}", sim::ItemDisplayName(v.item), v.targetName)
                                       : "Unterwegs / Frei");
        inspProgress_.SetVisible(false);
        inspWorkers_.SetVisible(false);
        inspStorage_.SetText(v.targetName.empty() ? "Kein Ziel" : ("Ziel: " + v.targetName));
        pauseBtn_.SetVisible(false);
        upgradeBtn_.SetVisible(false);
        demolishBtn_.SetVisible(false);
        workerMinusBtn_.SetVisible(false);
        workerPlusBtn_.SetVisible(false);
        followBtn_.SetVisible(true);
        followBtn_.SetText(snap.followVillager ? "Folgen: AN" : "Kamera folgt Siedler");
    } else {
        selectedEntityId_ = 0;
        inspectorPanel_.SetVisible(false);
    }

    // Project up to 6 world warning badges
    for (size_t i{0}; i < warningBadges_.size(); ++i) {
        if (i >= snap.warnings.size()) {
            warningBadges_[i].SetVisible(false);
            continue;
        }
        const auto& w{snap.warnings[i]};
        const glm::vec4 clip{viewProj * glm::vec4{w.worldPos, 1.0f}};
        if (clip.w <= 0.1f) {
            warningBadges_[i].SetVisible(false);
            continue;
        }
        const glm::vec3 ndc{glm::vec3{clip} / clip.w};
        if (ndc.x < -0.95f || ndc.x > 0.95f || ndc.y < -0.95f || ndc.y > 0.95f) {
            warningBadges_[i].SetVisible(false);
            continue;
        }
        const float sx{(ndc.x * 0.5f + 0.5f) * static_cast<float>(width)};
        const float sy{(1.0f - (ndc.y * 0.5f + 0.5f)) * static_cast<float>(height)};
        warningBadges_[i].SetVisible(true);
        warningBadges_[i].SetPosition(sx - 35.0f, sy - 16.0f);
        warningBadges_[i].SetText(w.label);
    }
}

void GameHud::SetBackdropTextureView(bgl::rhi::TextureViewHandle view) {
    if (initialized_)
        ui_.SetBackdropTextureView(view);
}

void GameHud::Render(bgl::rhi::RenderPassEncoder& pass, uint32_t width, uint32_t height) {
    if (initialized_)
        ui_.Render(pass, width, height);
}

void GameHud::Shutdown() {
    if (initialized_) {
        ui_.Shutdown();
        initialized_ = false;
    }
}

bool GameHud::WantsMouse() const noexcept {
    return initialized_ && ui_.WantsMouse();
}

bool GameHud::WantsKeyboard() const noexcept {
    return initialized_ && ui_.WantsKeyboard();
}

} // namespace medieval::render
