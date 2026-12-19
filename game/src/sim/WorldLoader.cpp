/**
 * @file WorldLoader.cpp
 * @brief Implementation of platform-neutral JSON parsing via nlohmann_json.
 */
#include "sim/WorldLoader.hpp"
#include <format>
#include <nlohmann/json.hpp>

namespace medieval::sim {

namespace {

BuildingCategory ParseCategory(std::string_view cat) noexcept {
    if (cat == "food")
        return BuildingCategory::Food;
    if (cat == "industry")
        return BuildingCategory::Industry;
    if (cat == "infra")
        return BuildingCategory::Infra;
    return BuildingCategory::Housing;
}

std::array<uint32_t, kItemCount> ParseItemMap(const nlohmann::json& obj) {
    std::array<uint32_t, kItemCount> out{};
    if (!obj.is_object()) {
        return out;
    }
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (auto kind{ItemKindFromString(it.key())}; kind && it.value().is_number_integer()) {
            out[static_cast<size_t>(*kind)] = static_cast<uint32_t>(std::max(0, it.value().get<int>()));
        }
    }
    return out;
}

} // namespace

bgl::core::Result<std::unordered_map<std::string, BuildingDef>>
WorldLoader::ParseBuildingsJson(std::string_view jsonText) {
    nlohmann::json root = nlohmann::json::parse(jsonText.begin(), jsonText.end(), nullptr, false);
    if (root.is_discarded() || !root.contains("buildings") || !root["buildings"].is_object()) {
        return std::unexpected("Invalid buildings.json: missing 'buildings' object");
    }

    std::unordered_map<std::string, BuildingDef> defs{};
    const auto& bObj{root["buildings"]};
    for (auto it = bObj.begin(); it != bObj.end(); ++it) {
        const auto& v{it.value()};
        BuildingDef def{};
        def.id = it.key();
        def.displayName = v.value("display_name", def.id);
        def.category = ParseCategory(v.value("category", std::string{"housing"}));
        def.modelId = v.value("model", def.id);
        if (v.contains("footprint") && v["footprint"].is_array() && v["footprint"].size() >= 2) {
            def.footprint = {v["footprint"][0].get<int>(), v["footprint"][1].get<int>()};
        }
        if (v.contains("entry_offset") && v["entry_offset"].is_array() && v["entry_offset"].size() >= 2) {
            def.entryOffset = {v["entry_offset"][0].get<int>(), v["entry_offset"][1].get<int>()};
        }
        def.selectionRadius = v.value("selection_radius", 4.0f);
        if (v.contains("build_cost")) {
            def.buildCost = ParseItemMap(v["build_cost"]);
        }
        def.buildDurationSec = v.value("build_duration_sec", 3.5f);
        def.workersRequired = static_cast<uint32_t>(std::max(0, v.value("workers_required", 0)));
        def.populationBonus = static_cast<uint32_t>(std::max(0, v.value("population_bonus", 0)));
        def.happinessAura = v.value("happiness_aura", 0.0f);
        def.auraRadius = v.value("aura_radius", 0.0f);
        def.upgradeTo = v.value("upgrade_to", std::string{});
        if (v.contains("upgrade_cost")) {
            def.upgradeCost = ParseItemMap(v["upgrade_cost"]);
        }
        def.waterAdjacent = v.value("water_adjacent", false);
        def.quarryZone = v.value("quarry_zone", false);
        def.bridgePlacement = v.value("bridge_placement", false);
        def.rotatingNode = v.value("rotating_node", std::string{});
        if (v.contains("local_aabb_half") && v["local_aabb_half"].is_array() && v["local_aabb_half"].size() >= 3) {
            def.localAabbHalf = {v["local_aabb_half"][0].get<float>(), v["local_aabb_half"][1].get<float>(),
                                 v["local_aabb_half"][2].get<float>()};
        }
        if (v.contains("recipe") && v["recipe"].is_object()) {
            const auto& r{v["recipe"]};
            def.recipe.hasRecipe = true;
            if (r.contains("inputs"))
                def.recipe.inputs = ParseItemMap(r["inputs"]);
            if (r.contains("outputs"))
                def.recipe.outputs = ParseItemMap(r["outputs"]);
            def.recipe.durationSec = r.value("duration_sec", 6.0f);
        }
        defs.emplace(def.id, std::move(def));
    }

    return defs;
}

bgl::core::Result<WorldInitData> WorldLoader::ParseWorldJson(std::string_view jsonText) {
    nlohmann::json root = nlohmann::json::parse(jsonText.begin(), jsonText.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::unexpected("Invalid world_01.json");
    }

    WorldInitData data{};
    data.worldId = root.value("world_id", std::string{"world_01"});
    data.seed = root.value("seed", 42019u);
    data.waterLevel = root.value("water_level", -0.8f);

    if (root.contains("initial_camera") && root["initial_camera"].is_object()) {
        const auto& cam{root["initial_camera"]};
        if (cam.contains("target") && cam["target"].is_array() && cam["target"].size() >= 3) {
            data.initialCamTarget = {cam["target"][0].get<float>(), cam["target"][1].get<float>(),
                                     cam["target"][2].get<float>()};
        }
        data.initialCamYawDeg = cam.value("yaw_deg", 38.0f);
        data.initialCamDist = cam.value("distance", 26.0f);
    }

    if (root.contains("sun") && root["sun"].is_object()) {
        data.sunAzimuthDeg = root["sun"].value("azimuth_deg", 42.0f);
        data.sunElevationDeg = root["sun"].value("elevation_deg", 40.0f);
    }

    if (root.contains("starting_resources")) {
        data.startingResources = ParseItemMap(root["starting_resources"]);
    }

    if (root.contains("buildings") && root["buildings"].is_array()) {
        for (const auto& b : root["buildings"]) {
            data.buildings.push_back(WorldBuildingSpawn{
                .typeId = b.value("type", std::string{}),
                .gridX = b.value("grid_x", 0),
                .gridZ = b.value("grid_z", 0),
                .rotYDeg = b.value("rot_y_deg", 0.0f),
            });
        }
    }

    if (root.contains("roads") && root["roads"].is_array()) {
        for (const auto& r : root["roads"]) {
            if (r.contains("from") && r.contains("to") && r["from"].is_array() && r["to"].is_array()) {
                data.roads.push_back(WorldRoadSpawn{
                    .from = {r["from"][0].get<int>(), r["from"][1].get<int>()},
                    .to = {r["to"][0].get<int>(), r["to"][1].get<int>()},
                    .cobble = r.value("cobble", false),
                });
            }
        }
    }

    if (root.contains("props") && root["props"].is_array()) {
        for (const auto& p : root["props"]) {
            data.props.push_back(WorldPropSpawn{
                .typeId = p.value("type", std::string{}),
                .x = p.value("x", 0.0f),
                .z = p.value("z", 0.0f),
                .rotYDeg = p.value("rot_y_deg", 0.0f),
            });
        }
    }

    if (root.contains("point_lights") && root["point_lights"].is_array()) {
        for (const auto& l : root["point_lights"]) {
            WorldPointLightSpawn pl{};
            if (l.contains("pos") && l["pos"].is_array() && l["pos"].size() >= 3) {
                pl.pos = {l["pos"][0].get<float>(), l["pos"][1].get<float>(), l["pos"][2].get<float>()};
            }
            if (l.contains("color") && l["color"].is_array() && l["color"].size() >= 3) {
                pl.color = {l["color"][0].get<float>(), l["color"][1].get<float>(), l["color"][2].get<float>()};
            }
            pl.radius = l.value("radius", 8.0f);
            pl.intensity = l.value("intensity", 4.0f);
            data.pointLights.push_back(pl);
        }
    }

    return data;
}

} // namespace medieval::sim
