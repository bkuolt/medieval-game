/**
 * @file GameHud.cpp
 * @brief Implementation of Parchment & Oak retained SDF HUD with icon atlas and live FPS pill.
 */
#include "render/GameHud.hpp"
#include "core/NetworkFetcher.hpp"
#include "render/PrefabRegistry.hpp"
#include "scene/TextureDecoder.hpp"
#include <algorithm>
#include <format>

namespace medieval::render {

namespace {

constexpr glm::vec4 IconUv(uint32_t idx) noexcept {
    constexpr float kInvCols{1.0f / 8.0f};
    const float col{static_cast<float>(idx % 8u)};
    const float row{static_cast<float>(idx / 8u)};
    constexpr float kPad{0.002f};
    return {col * kInvCols + kPad, row * kInvCols + kPad, (col + 1.0f) * kInvCols - kPad,
            (row + 1.0f) * kInvCols - kPad};
inline glm::vec4 IconUv(uint32_t idx) noexcept {
    return bgl::ui::UiContext::ComputeGridIconUv(idx, 8u, 8u, 0.002f);
}

constexpr uint32_t IconForItem(sim::ItemKind k) noexcept {
    switch (k) {
    case sim::ItemKind::Logs:
        return 0;
    case sim::ItemKind::Planks:
        return 1;
    case sim::ItemKind::RawStone:
        return 2;
    case sim::ItemKind::CutStone:
        return 3;
    case sim::ItemKind::IronOre:
        return 4;
    case sim::ItemKind::Coal:
        return 5;
    case sim::ItemKind::Tools:
        return 6;
    case sim::ItemKind::Wheat:
        return 7;
    case sim::ItemKind::Flour:
        return 8;
    case sim::ItemKind::Bread:
        return 9;
    case sim::ItemKind::Apples:
        return 10;
    case sim::ItemKind::Vegetables:
        return 11;
    case sim::ItemKind::Cheese:
        return 12;
    case sim::ItemKind::Fish:
        return 13;
    default:
        return 0;
    }
}

} // namespace

bgl::core::Result<void> GameHud::Initialize(bgl::rhi::Device* device, bgl::rhi::Format swapchainFormat,
                                            HudCallbacks callbacks) {
    cb_ = std::move(callbacks);
    if (auto res{ui_.Initialize(device, swapchainFormat, 1)}; !res) {
        return res;
    }

    // Parchment & Oak Palette
    auto& st{ui_.Style()};
    st.windowBg = {0.145f, 0.112f, 0.082f, 0.92f};
    st.groupBg = {0.19f, 0.148f, 0.106f, 0.86f};
    st.headerBg = {0.22f, 0.168f, 0.118f, 0.96f};
    st.windowBorder = {0.46f, 0.34f, 0.20f, 0.95f};
    st.widgetBg = {0.24f, 0.185f, 0.132f, 0.94f};
    st.widgetHover = {0.34f, 0.26f, 0.18f, 0.98f};
    st.textPrimary = {0.96f, 0.92f, 0.83f, 1.0f};
    st.textMuted = {0.78f, 0.71f, 0.58f, 1.0f};
    ui_.SetAccentColor(glm::vec3{0.84f, 0.63f, 0.23f});
    ui_.ApplyThemePreset(bgl::ui::UiThemePreset::ParchmentOak);

    // Load 1024x1024 UI Icon Atlas
    if (auto bytes{bgl::core::NetworkFetcher::FetchSync(
            ResolveAssetPath("games/medieval/assets/textures/ui_icons_atlas.png"))};
        bytes) {
        if (auto img{bgl::scene::TextureDecoder::DecodePNG(*bytes)}; img && !img->rgbaData.empty()) {
            ui_.SetIconAtlasPixels(img->rgbaData, img->width, img->height);
        }
    }

    // 1. Title Screen
    titlePanel_ = ui_.CreatePanel({
        .title = "Dorf & Stein v0.4",
        .x = 420.0f,
        .y = 240.0f,
        .width = 420.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = true,
        .accentBar = true,
    });
    titlePanel_.AddLabel(
        {.text = "5 Nahrungsmittel · Fluss & Hügel · Festmahl", .iconUvRect = IconUv(46), .iconSize = 20.0f});
    titlePanel_.AddButton(
        {.label = "Siedlung betreten", .iconUvRect = IconUv(18), .iconSize = 18.0f, .onClick = [this] {
             if (cb_.onStartGame)
                 cb_.onStartGame();
         }});

    // 2. Compact Top-Left Icon Resource Bar
    topPanel_ = ui_.CreatePanel({
        .x = 12.0f,
        .y = 10.0f,
        .width = 790.0f,
        .anchor = bgl::ui::Anchor::TopLeft,
        .frosted = true,
        .accentBar = true,
    });

    auto row1{topPanel_.AddContainer({.horizontal = true, .columns = 11, .spacing = 6.0f})};
    popLabel_ = row1.AddLabel({.text = "0/0", .iconUvRect = IconUv(14), .iconSize = 18.0f});
    moralLabel_ = row1.AddLabel({.text = "80%", .iconUvRect = IconUv(15), .iconSize = 18.0f});
    for (sim::ItemKind k : {sim::ItemKind::Logs, sim::ItemKind::Planks, sim::ItemKind::RawStone,
                            sim::ItemKind::CutStone, sim::ItemKind::IronOre, sim::ItemKind::Coal, sim::ItemKind::Tools,
                            sim::ItemKind::Wheat, sim::ItemKind::Flour}) {
        resItemLabels_[size_t(k)] =
            row1.AddLabel({.text = "0", .iconUvRect = IconUv(IconForItem(k)), .iconSize = 18.0f});
    }

    auto row2{topPanel_.AddContainer({.horizontal = true, .columns = 6, .spacing = 6.0f})};
    for (sim::ItemKind k : {sim::ItemKind::Bread, sim::ItemKind::Apples, sim::ItemKind::Vegetables,
                            sim::ItemKind::Cheese, sim::ItemKind::Fish}) {
        resItemLabels_[size_t(k)] =
            row2.AddLabel({.text = "0", .iconUvRect = IconUv(IconForItem(k)), .iconSize = 18.0f});
    }
    feastBtn_ = row2.AddButton({.label = "Fest 0/5",
                                .iconUvRect = IconUv(46),
                                .iconSize = 18.0f,
                                .onClick =
                                    [this] {
                                        if (cb_.onTriggerFeast)
                                            cb_.onTriggerFeast();
                                    },
                                .tooltip = "Dorffest feiern (benötigt alle 5 Speisen, +Moral)"});
    questLabel_ = topPanel_.AddLabel("Ziele: ...");

    // 3. Always-visible Live FPS Counter (top-right, left of ctrlPanel_, click toggles F3 telemetry)
    fpsPanel_ = ui_.CreatePanel({
        .x = 820.0f,
        .y = 10.0f,
        .width = 148.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = true,
    });
    fpsBtn_ = fpsPanel_.AddButton({
        .label = "60 FPS · 16 ms",
        .onClick = [this] { showDebug_ = !showDebug_; },
        .tooltip = "Klick / [F3]: Telemetrie",
    });

    // 4. Compact Top-Right Controls
    ctrlPanel_ = ui_.CreatePanel({
        .x = 12.0f,
        .y = 10.0f,
        .width = 288.0f,
        .anchor = bgl::ui::Anchor::TopRight,
        .frosted = true,
    });
    auto speedRow{ctrlPanel_.AddContainer({.horizontal = true, .columns = 4, .spacing = 4.0f})};
    speedRow.AddButton("||", [this] {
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

    auto envRow{ctrlPanel_.AddContainer({.horizontal = true, .columns = 4, .spacing = 4.0f})};
    weatherBtn_ = envRow.AddButton("Sonne", [this] {
        if (cb_.onToggleWeather)
            cb_.onToggleWeather();
    });
    instantBtn_ = envRow.AddButton("Sofort", [this] {
        if (cb_.onToggleInstantBuild)
            cb_.onToggleInstantBuild();
    });
    envRow.AddButton("Save", [this] {
        if (cb_.onSave)
            cb_.onSave();
    });
    envRow.AddButton("Load", [this] {
        if (cb_.onLoad)
            cb_.onLoad();
    });
    timeSlider_ = ctrlPanel_.AddSlider({
        .label = "Zeit",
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

    // F3 Telemetry Panel (Anchor::Custom placed cleanly below ctrlPanel_ in Sync!)
    debugPanel_ = ui_.CreatePanel({
        .title = "F3 Telemetrie",
        .x = 920.0f,
        .y = 148.0f,
        .width = 330.0f,
        .anchor = bgl::ui::Anchor::Custom,
        .frosted = true,
        .visible = false,
    });
    debugStats_ = debugPanel_.AddLabel("FPS: 60 | 16.6 ms | DC: 0 | Culled: 0");
    debugLodStats_ = debugPanel_.AddLabel("Tris: 0 | LOD0-3: 0/0/0/0 | NPCs: 0");
    debugSpark_ = debugPanel_.AddSparkline({.label = "Frame ms", .minValue = 0.0f, .maxValue = 33.3f, .height = 36.0f});

    // 5. Bottom Build Dock with 4 Tabs & Icon Cards
    dockPanel_ = ui_.CreatePanel({
        .x = 12.0f,
        .y = 12.0f,
        .width = 910.0f,
        .anchor = bgl::ui::Anchor::BottomLeft,
        .frosted = true,
        .accentBar = true,
    });
    auto tabRow{dockPanel_.AddContainer({.horizontal = true, .columns = 4, .spacing = 6.0f})};
    const std::array<std::pair<const char*, uint32_t>, 4> tabDefs{{
        {"Dorf", 16},
        {"Nahrung", 29},
        {"Handwerk", 33},
        {"Wege & Werkzeuge", 38},
    }};
    for (size_t i{0}; i < 4; ++i) {
        tabRow.AddButton({
            .label = tabDefs[i].first,
            .iconUvRect = IconUv(tabDefs[i].second),
            .iconSize = 18.0f,
            .onClick =
                [this, i] {
                    activeTab_ = i;
                    for (size_t j{0}; j < tabContainers_.size(); ++j) {
                        tabContainers_[j].SetVisible(j == i);
                    }
                },
        });
    }

    const std::array<uint32_t, 4> tabCols{7u, 7u, 7u, 5u};
    for (size_t i{0}; i < 4; ++i) {
        tabContainers_[i] =
            dockPanel_.AddContainer({.horizontal = true, .columns = tabCols[i], .spacing = 5.0f, .visible = (i == 0)});
    }

    auto addBuildBtn = [&](size_t tab, std::string_view label, uint32_t iconIdx, std::string_view typeId,
                           std::string_view tip) {
        tabContainers_[tab].AddButton({
            .label = std::string{label},
            .iconUvRect = IconUv(iconIdx),
            .iconSize = 18.0f,
            .onClick =
                [this, id = std::string{typeId}] {
                    if (cb_.onSelectTool)
                        cb_.onSelectTool(sim::BuildToolKind::Building, id);
                },
            .tooltip = std::string{tip},
        });
    };

    // Tab 0: Housing & Village
    addBuildBtn(0, "Strohhaus", 16, "cottage_thatch", "+4 Siedler (6 Holz, 2 Bretter)");
    addBuildBtn(0, "Ziegelhaus", 17, "cottage_tile", "+6 Siedler (6 Holz, 6 Bretter, 4 Quader)");
    addBuildBtn(0, "Vogthaus", 18, "manor_house", "+10 Siedler, +10% Moral");
    addBuildBtn(0, "Brunnen", 19, "village_well", "+15% Moral");
    addBuildBtn(0, "Markt", 20, "market_stall", "Verteil-Hub");
    addBuildBtn(0, "Taverne", 21, "tavern", "+25% Moral");
    addBuildBtn(0, "Brücke", 22, "wooden_bridge", "Über Bach bauen");

    // Tab 1: Food (7 buildings -> 5 edible foods!)
    addBuildBtn(1, "Weizen", 23, "wheat_field", "Weizen (2 Holz)");
    addBuildBtn(1, "Gemüse", 24, "vegetable_patch", "Gemüse (2 Holz)");
    addBuildBtn(1, "Obstgarten", 25, "orchard", "Äpfel (4 Holz)");
    addBuildBtn(1, "Schafweide", 26, "sheep_pasture", "Käse (4 Holz, 2 Bretter)");
    addBuildBtn(1, "Fischerei", 27, "fishery", "Fisch am Wasser (4 Holz, 2 Bretter)");
    addBuildBtn(1, "Mühle", 28, "windmill", "Weizen -> Mehl");
    addBuildBtn(1, "Bäckerei", 29, "bakery", "Mehl + Holz -> Brot");

    // Tab 2: Industry
    addBuildBtn(2, "Holzfäller", 30, "woodcutter_shed", "Holzstämme");
    addBuildBtn(2, "Sägewerk", 31, "watermill", "Holz -> Bretter (am Bach)");
    addBuildBtn(2, "Steinbruch", 32, "quarry", "Rohstein + Erz (NW-Hang)");
    addBuildBtn(2, "Steinmetz", 33, "stonemason", "Rohstein -> Quaderstein");
    addBuildBtn(2, "Köhler", 34, "charcoal_kiln", "Holz -> Kohle");
    addBuildBtn(2, "Schmiede", 35, "blacksmith", "Erz + Kohle -> Werkzeug");
    addBuildBtn(2, "Lager", 36, "warehouse", "Logistik-Puffer");

    // Tab 3: Roads, Sculpting, Deco & Demolish
    tabContainers_[3].AddButton({.label = "Wahl", .iconUvRect = IconUv(37), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::Select, "");
                                 }});
    tabContainers_[3].AddButton({.label = "Erdweg", .iconUvRect = IconUv(38), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::RoadDirt, "");
                                 }});
    tabContainers_[3].AddButton({.label = "Kopfstein", .iconUvRect = IconUv(39), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::RoadCobble, "");
                                 }});
    tabContainers_[3].AddButton({.label = "Hügel+", .iconUvRect = IconUv(40), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::SculptRaise, "");
                                 }});
    tabContainers_[3].AddButton({.label = "Tal-", .iconUvRect = IconUv(41), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::SculptLower, "");
                                 }});
    tabContainers_[3].AddButton({.label = "Ebnen", .iconUvRect = IconUv(42), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::SculptFlatten, "");
                                 }});
    tabContainers_[3].AddButton({.label = "Zaun", .iconUvRect = IconUv(43), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::Fence, "fence_segment");
                                 }});
    tabContainers_[3].AddButton({.label = "Mauer", .iconUvRect = IconUv(43), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::StoneWall, "stone_wall_segment");
                                 }});
    addBuildBtn(3, "Laterne", 44, "lantern_post", "Warmes Licht bei Nacht/Regen");
    tabContainers_[3].AddButton({.label = "Abriss", .iconUvRect = IconUv(45), .iconSize = 18.0f, .onClick = [this] {
                                     if (cb_.onSelectTool)
                                         cb_.onSelectTool(sim::BuildToolKind::Demolish, "");
                                 }});

    modeBadge_ = ui_.CreateBadge({.x = 12.0f, .y = 14.0f, .text = "Auswahl", .visible = false});

    // 6. Bottom-Right Context Inspector
    inspectorPanel_ = ui_.CreatePanel({
        .title = "Inspektor",
        .x = 12.0f,
        .y = 12.0f,
        .width = 310.0f,
        .anchor = bgl::ui::Anchor::BottomRight,
        .frosted = true,
        .accentBar = true,
        .visible = false,
    });
    inspTitle_ = inspectorPanel_.AddLabel("-");
    inspStatus_ = inspectorPanel_.AddLabel("-");
    inspProgress_ = inspectorPanel_.AddProgress({.fraction = 0.0f, .label = "Bau / Rezept"});
    inspStorage_ = inspectorPanel_.AddLabel("-");
    inspWorkers_ = inspectorPanel_.AddLabel("-");

    auto inspRow1{inspectorPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    pauseBtn_ = inspRow1.AddButton("Pause", [this] {
        if (cb_.onTogglePause && selectedEntityId_ != 0)
            cb_.onTogglePause(selectedEntityId_);
    });
    workerMinusBtn_ = inspRow1.AddButton("-1 Arb.", [this] {
        if (cb_.onAdjustWorkers && selectedEntityId_ != 0)
            cb_.onAdjustWorkers(selectedEntityId_, -1);
    });
    workerPlusBtn_ = inspRow1.AddButton("+1 Arb.", [this] {
        if (cb_.onAdjustWorkers && selectedEntityId_ != 0)
            cb_.onAdjustWorkers(selectedEntityId_, 1);
    });

    auto inspRow2{inspectorPanel_.AddContainer({.horizontal = true, .spacing = 6.0f})};
    upgradeBtn_ = inspRow2.AddButton("Aufwerten", [this] {
        if (cb_.onUpgradeBuilding && selectedEntityId_ != 0)
            cb_.onUpgradeBuilding(selectedEntityId_);
    });
    demolishBtn_ = inspRow2.AddButton("Abreißen", [this] {
        if (cb_.onDemolishBuilding && selectedEntityId_ != 0)
            cb_.onDemolishBuilding(selectedEntityId_);
    });
    followBtn_ = inspRow2.AddButton("Folgen [F]", [this] {
        if (cb_.onToggleFollowVillager)
            cb_.onToggleFollowVillager();
    });

    for (auto& badge : warningBadges_) {
        badge = ui_.CreateBadge({.x = 0.0f, .y = 0.0f, .text = "!", .visible = false});
    }

    initialized_ = true;
    return {};
}

void GameHud::Update(float dt, uint32_t width, uint32_t height, const bgl::ui::UiInputState& input) {
    if (!initialized_)
        return;
    fpsTextAccum_ += dt;
    ui_.Update(dt, width, height, input);
}

void GameHud::Sync(const sim::UiSnapshot& snap, const glm::mat4& viewProj, uint32_t width, uint32_t height) {
    if (!initialized_)
        return;

    if (snap.fps > 0.1f) {
        fpsEma_ = std::lerp(fpsEma_, snap.fps, 0.12f);
        frameMsEma_ = std::lerp(frameMsEma_, snap.frameMs, 0.12f);
    if (snap.frameMs > 0.01f) {
        frameStats_.RecordFrame(snap.frameMs * 0.001f);
    }
    if (fpsTextAccum_ >= 0.25f) {
        fpsTextAccum_ = 0.0f;
        fpsBtn_.SetText(std::format("{:.0f} FPS · {:.0f} ms", fpsEma_, frameMsEma_));
        fpsBtn_.SetText(std::format("{:.0f} FPS · {:.0f} ms", frameStats_.SmoothedFps(), frameStats_.SmoothedFrameMs()));
    }

    const bool isTitle{snap.screen == sim::GameScreen::Title};
    titlePanel_.SetVisible(isTitle);
    titlePanel_.SetPosition(std::max(20.0f, static_cast<float>(width) * 0.5f - 210.0f),
                            std::max(40.0f, static_cast<float>(height) * 0.5f - 110.0f));

    const bool showHud{!isTitle && !photoMode_};
    topPanel_.SetVisible(showHud);
    fpsPanel_.SetVisible(!photoMode_);
    fpsPanel_.SetPosition(std::max(12.0f, static_cast<float>(width) - 288.0f - 12.0f - 8.0f - 148.0f), 10.0f);
    ctrlPanel_.SetVisible(showHud);
    dockPanel_.SetVisible(showHud);

    debugPanel_.SetVisible(showHud && showDebug_);
    if (showHud && showDebug_) {
        debugPanel_.SetPosition(std::max(12.0f, static_cast<float>(width) - 342.0f), 148.0f);
        debugStats_.SetText(std::format("FPS: {:.0f} | {:.2f} ms | DC: {} | Culled: {}", snap.fps, snap.frameMs,
                                        snap.drawCalls, snap.culledPrimitives));
        debugLodStats_.SetText(std::format("Tris: {} | LOD0-3: {}/{}/{}/{} | NPCs: {} Tiere: {}", snap.triangles,
                                           snap.lodCounts[0], snap.lodCounts[1], snap.lodCounts[2], snap.lodCounts[3],
                                           snap.villagerCount, snap.animalCount));
        frameMsHistory_.push_back(snap.frameMs);
        if (frameMsHistory_.size() > 60)
            frameMsHistory_.erase(frameMsHistory_.begin());
        debugSpark_.SetValues(frameMsHistory_);
        debugSpark_.SetValues(frameStats_.FrameMsHistory());
    }

    if (!showHud) {
        inspectorPanel_.SetVisible(false);
        modeBadge_.SetVisible(false);
        for (auto& b : warningBadges_)
            b.SetVisible(false);
        return;
    }

    // Throttle label reshaping via uiStateVersion_
    if (snap.uiStateVersion != lastUiStateVersion_) {
        lastUiStateVersion_ = snap.uiStateVersion;
        popLabel_.SetText(std::format("{}/{}", snap.popTotal, snap.popCap));
        moralLabel_.SetText(std::format("{}%", static_cast<int>(snap.happiness01 * 100.0f)));
        for (size_t i{0}; i < sim::kItemCount; ++i) {
            resItemLabels_[i].SetText(std::format("{}", snap.resources.totals[i]));
        }
        feastBtn_.SetText(snap.feastActive ? std::format("Fest {:.0f}s!", snap.feastTimerSec)
                                           : std::format("Fest {}/5", snap.foodVarietyCount));
        feastBtn_.SetEnabled(!snap.feastActive && snap.foodVarietyCount >= 5 && snap.feastCooldownSec <= 0.1f);

        std::string qStr{};
        for (const auto& q : snap.quests) {
            if (!qStr.empty())
                qStr += "  ·  ";
            qStr += (q.completed ? "[OK] " : "[ ] ");
            qStr += q.title;
        }
        questLabel_.SetText(qStr);

        weatherBtn_.SetText(snap.weather == sim::WeatherKind::Rain ? "Regen" : "Sonne");
        instantBtn_.SetText(snap.instantBuild ? "Sofort: AN" : "Sofort: AUS");
    }
    timeSlider_.SetFloat(snap.timeOfDay);

    if (snap.tool != sim::BuildToolKind::Select) {
        modeBadge_.SetVisible(true);
        modeBadge_.SetPosition(12.0f, static_cast<float>(height) - 165.0f);
        if (snap.tool == sim::BuildToolKind::Building) {
            modeBadge_.SetText(snap.placementValid ? (snap.buildTypeId + " [R] · [LMB]")
                                                   : ("Blockiert: " + snap.placementReason));
        } else if (snap.tool == sim::BuildToolKind::RoadDirt) {
            modeBadge_.SetText("Erdweg [LMB-Drag] · [RMB]");
        } else if (snap.tool == sim::BuildToolKind::RoadCobble) {
            modeBadge_.SetText("Kopfstein [LMB-Drag] · [RMB]");
        } else if (snap.tool == sim::BuildToolKind::Demolish) {
            modeBadge_.SetText("Abriss [LMB] · [RMB]");
        } else if (snap.tool == sim::BuildToolKind::SculptRaise || snap.tool == sim::BuildToolKind::SculptLower ||
                   snap.tool == sim::BuildToolKind::SculptFlatten) {
            modeBadge_.SetText("Gelände [LMB] · [F5] · [RMB]");
        } else {
            modeBadge_.SetText("Ziehen [LMB-Drag] · [RMB]");
        }
    } else {
        modeBadge_.SetVisible(false);
    }

    if (snap.selectedBuilding) {
        const auto& b{*snap.selectedBuilding};
        selectedEntityId_ = b.entityId;
        inspectorPanel_.SetVisible(true);
        inspTitle_.SetText(b.displayName);
        inspStatus_.SetText(b.phase == sim::BuildingPhase::Constructing ? "Baustelle"
                                                                        : (b.paused ? "Pausiert" : "Aktiv"));
        inspProgress_.SetVisible(true);
        inspProgress_.SetProgress(b.progress01);
        inspWorkers_.SetVisible(true);
        inspWorkers_.SetText(std::format("Arbeiter: {}/{}", b.workersAssigned, b.workersRequired));
        inspStorage_.SetText(
            std::format("In: H{} W{} M{} | Out: Br{} Ä{} G{} K{} F{}", b.inputs[size_t(sim::ItemKind::Logs)],
                        b.inputs[size_t(sim::ItemKind::Wheat)], b.inputs[size_t(sim::ItemKind::Flour)],
                        b.outputs[size_t(sim::ItemKind::Bread)], b.outputs[size_t(sim::ItemKind::Apples)],
                        b.outputs[size_t(sim::ItemKind::Vegetables)], b.outputs[size_t(sim::ItemKind::Cheese)],
                        b.outputs[size_t(sim::ItemKind::Fish)]));
        pauseBtn_.SetVisible(true);
        pauseBtn_.SetText(b.paused ? "Weiter" : "Pause");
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
        inspStatus_.SetText(v.carrying ? std::format("{} -> {}", sim::ItemDisplayName(v.item), v.targetName)
                                       : "Unterwegs");
        inspProgress_.SetVisible(false);
        inspWorkers_.SetVisible(false);
        inspStorage_.SetText(v.targetName.empty() ? "-" : v.targetName);
        pauseBtn_.SetVisible(false);
        upgradeBtn_.SetVisible(false);
        demolishBtn_.SetVisible(false);
        workerMinusBtn_.SetVisible(false);
        workerPlusBtn_.SetVisible(false);
        followBtn_.SetVisible(true);
        followBtn_.SetText(snap.followVillager ? "Folgen: AN" : "Folgen [F]");
    } else {
        selectedEntityId_ = 0;
        inspectorPanel_.SetVisible(false);
    }

    for (size_t i{0}; i < warningBadges_.size(); ++i) {
        if (i >= snap.warnings.size()) {
            warningBadges_[i].SetVisible(false);
            continue;
        }
        const auto& w{snap.warnings[i]};
        const glm::vec4 clip{viewProj * glm::vec4{w.worldPos, 1.0f}};
        if (clip.w <= 0.1f) {
        const auto projected{bgl::ui::UiContext::ProjectWorldToScreen(w.worldPos, viewProj, width, height, true)};
        if (!projected.has_value()) {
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
        warningBadges_[i].SetPosition(projected->x - 35.0f, projected->y - 16.0f);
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
