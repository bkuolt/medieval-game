/**
 * @file ConfigLoader.cpp
 * @brief JSON parsing and validation for CarConfig and TrackDef.
 */
#include "sim/ConfigLoader.hpp"
#include "sim/TrackSpline.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace racer::sim {

namespace {

using json = nlohmann::json;

[[nodiscard]] bool IsFiniteVec3(const glm::vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

[[nodiscard]] bool ReadVec3(const json& obj, const char* key, glm::vec3& out) {
    if (!obj.contains(key)) {
        return true;
    }
    const auto& arr = obj.at(key);
    if (!arr.is_array() || arr.size() != 3) {
        return false;
    }
    out = glm::vec3{arr[0].get<float>(), arr[1].get<float>(), arr[2].get<float>()};
    return IsFiniteVec3(out);
}

[[nodiscard]] BarrierType ParseBarrierType(const std::string& name) noexcept {
    if (name == "None") {
        return BarrierType::None;
    }
    if (name == "MetalGuardrail") {
        return BarrierType::MetalGuardrail;
    }
    if (name == "ConcreteWithRail") {
        return BarrierType::ConcreteWithRail;
    }
    return BarrierType::ConcreteCyanWhite;
}

template <size_t N>
[[nodiscard]] bool ReadFloatArray(const json& obj, const char* key, std::array<float, N>& out) {
    if (!obj.contains(key)) {
        return true;
    }
    const auto& arr = obj.at(key);
    if (!arr.is_array() || arr.size() != N) {
        return false;
    }
    for (size_t i = 0; i < N; ++i) {
        out[i] = arr[i].get<float>();
        if (!std::isfinite(out[i])) {
            return false;
        }
    }
    return true;
}

} // namespace

bgl::core::Result<void> ConfigLoader::ValidateCarConfig(const CarConfig& cfg) {
    const auto& p = cfg.physics;
    const auto& d = cfg.drift;
    const auto& b = cfg.boost;
    const auto& w = cfg.wallSlide;
    const auto& c = cfg.camera;

    auto checkPos = [](float v, const char* name) -> bgl::core::Result<void> {
        if (!std::isfinite(v) || v <= 0.0f) {
            return std::unexpected(std::string{"Invalid non-positive car config float: "} + name);
        }
        return {};
    };
    auto checkNonNeg = [](float v, const char* name) -> bgl::core::Result<void> {
        if (!std::isfinite(v) || v < 0.0f) {
            return std::unexpected(std::string{"Invalid negative/non-finite car config float: "} + name);
        }
        return {};
    };

    if (auto r = checkPos(p.topSpeedNormalKmh, "topSpeedNormalKmh"); !r)
        return r;
    if (auto r = checkPos(p.topSpeedBoostKmh, "topSpeedBoostKmh"); !r)
        return r;
    if (p.topSpeedBoostKmh < p.topSpeedNormalKmh) {
        return std::unexpected("topSpeedBoostKmh must be >= topSpeedNormalKmh");
    }
    if (auto r = checkPos(p.baseAccelMs2, "baseAccelMs2"); !r)
        return r;
    if (auto r = checkPos(p.accelCurveExponent, "accelCurveExponent"); !r)
        return r;
    if (auto r = checkPos(p.brakeDecelMs2, "brakeDecelMs2"); !r)
        return r;
    if (auto r = checkNonNeg(p.coastDecelMs2, "coastDecelMs2"); !r)
        return r;
    if (auto r = checkNonNeg(p.gearDownHysteresisKmh, "gearDownHysteresisKmh"); !r)
        return r;
    if (auto r = checkPos(p.carHalfWidthM, "carHalfWidthM"); !r)
        return r;
    if (auto r = checkPos(p.wheelRadiusM, "wheelRadiusM"); !r)
        return r;
    if (!std::isfinite(p.massKg) || p.massKg <= 100.0f) {
        return std::unexpected("massKg must be > 100");
    }
    if (!std::isfinite(p.yawInertiaKgM2) || p.yawInertiaKgM2 <= 100.0f) {
        return std::unexpected("yawInertiaKgM2 must be > 100");
    }
    if (!std::isfinite(p.wheelbaseM) || p.wheelbaseM <= 0.5f) {
        return std::unexpected("wheelbaseM must be > 0.5");
    }
    if (!std::isfinite(p.trackWidthM) || p.trackWidthM <= 0.5f) {
        return std::unexpected("trackWidthM must be > 0.5");
    }
    if (auto r = checkPos(p.cgHeightM, "cgHeightM"); !r)
        return r;
    if (!std::isfinite(p.frontWeightBias) || p.frontWeightBias <= 0.2f || p.frontWeightBias >= 0.8f) {
        return std::unexpected("frontWeightBias must be in (0.2, 0.8)");
    }
    if (auto r = checkNonNeg(p.dragAreaCdA, "dragAreaCdA"); !r)
        return r;
    if (auto r = checkNonNeg(p.downforceAreaClA, "downforceAreaClA"); !r)
        return r;
    if (auto r = checkPos(p.peakEngineTorqueNm, "peakEngineTorqueNm"); !r)
        return r;
    for (float ratio : p.gearRatios) {
        if (!std::isfinite(ratio) || ratio <= 0.1f) {
            return std::unexpected("gearRatios values must be > 0.1");
        }
    }
    if (auto r = checkPos(p.finalDriveRatio, "finalDriveRatio"); !r)
        return r;
    if (!std::isfinite(p.tireGripMu) || p.tireGripMu <= 0.2f) {
        return std::unexpected("tireGripMu must be > 0.2");
    }
    if (auto r = checkPos(p.corneringStiffnessNPerRad, "corneringStiffnessNPerRad"); !r)
        return r;
    if (!std::isfinite(p.brakeBiasFront) || p.brakeBiasFront <= 0.2f || p.brakeBiasFront >= 0.9f) {
        return std::unexpected("brakeBiasFront must be in (0.2, 0.9)");
    }

    for (size_t i = 0; i < p.gearTopSpeedsKmh.size(); ++i) {
        if (!std::isfinite(p.gearTopSpeedsKmh[i]) || p.gearTopSpeedsKmh[i] <= 0.0f) {
            return std::unexpected("gearTopSpeedsKmh contains invalid value");
        }
        if (i > 0 && p.gearTopSpeedsKmh[i] <= p.gearTopSpeedsKmh[i - 1]) {
            return std::unexpected("gearTopSpeedsKmh must be strictly monotonically increasing");
        }
    }

    if (auto r = checkPos(d.minEntryKmh, "drift.minEntryKmh"); !r)
        return r;
    if (auto r = checkPos(d.abortSpeedKmh, "drift.abortSpeedKmh"); !r)
        return r;
    if (auto r = checkPos(d.minSteerToInitiate, "drift.minSteerToInitiate"); !r)
        return r;
    if (auto r = checkPos(d.initiationDurationSec, "drift.initiationDurationSec"); !r)
        return r;
    if (auto r = checkPos(d.minAngleDeg, "drift.minAngleDeg"); !r)
        return r;
    if (auto r = checkPos(d.maxAngleDeg, "drift.maxAngleDeg"); !r)
        return r;
    if (d.maxAngleDeg < d.minAngleDeg) {
        return std::unexpected("drift.maxAngleDeg must be >= minAngleDeg");
    }
    if (!std::isfinite(d.speedRetention) || d.speedRetention <= 0.0f || d.speedRetention > 1.0f) {
        return std::unexpected("drift.speedRetention must be in (0, 1]");
    }
    if (auto r = checkPos(d.switchWindowSec, "drift.switchWindowSec"); !r)
        return r;
    if (d.maxComboMultiplier < 1) {
        return std::unexpected("drift.maxComboMultiplier must be >= 1");
    }
    for (size_t i = 0; i < 3; ++i) {
        if (auto r = checkPos(d.exitBoostTiersSec[i], "exitBoostTiersSec"); !r)
            return r;
        if (auto r = checkNonNeg(d.exitBoostSpeedKmh[i], "exitBoostSpeedKmh"); !r)
            return r;
        if (auto r = checkPos(d.exitBoostDurationSec[i], "exitBoostDurationSec"); !r)
            return r;
        if (i > 0 && d.exitBoostTiersSec[i] <= d.exitBoostTiersSec[i - 1]) {
            return std::unexpected("exitBoostTiersSec must be strictly increasing");
        }
    }

    if (auto r = checkPos(b.minActivationPercent, "boost.minActivationPercent"); !r)
        return r;
    if (auto r = checkPos(b.drainPerSec, "boost.drainPerSec"); !r)
        return r;
    if (auto r = checkPos(b.driftChargeBasePerSec, "boost.driftChargeBasePerSec"); !r)
        return r;
    if (auto r = checkPos(b.closeWallDistM, "boost.closeWallDistM"); !r)
        return r;
    if (auto r = checkNonNeg(b.closeWallChargeBonus, "boost.closeWallChargeBonus"); !r)
        return r;
    if (auto r = checkNonNeg(b.curbChargeBonus, "boost.curbChargeBonus"); !r)
        return r;
    if (auto r = checkNonNeg(b.padChargePercent, "boost.padChargePercent"); !r)
        return r;
    if (auto r = checkNonNeg(b.startBoostImpulseKmh, "boost.startBoostImpulseKmh"); !r)
        return r;

    if (auto r = checkPos(w.softImpactMaxDeg, "wallSlide.softImpactMaxDeg"); !r)
        return r;
    if (auto r = checkNonNeg(w.softSpeedLossPerSec, "wallSlide.softSpeedLossPerSec"); !r)
        return r;
    if (!std::isfinite(w.hardImpactSpeedMult) || w.hardImpactSpeedMult <= 0.0f || w.hardImpactSpeedMult > 1.0f) {
        return std::unexpected("wallSlide.hardImpactSpeedMult must be in (0, 1]");
    }
    if (auto r = checkPos(w.respawnStuckSec, "wallSlide.respawnStuckSec"); !r)
        return r;

    if (auto r = checkPos(c.chaseDistM, "camera.chaseDistM"); !r)
        return r;
    if (auto r = checkPos(c.chaseHeightM, "camera.chaseHeightM"); !r)
        return r;
    if (auto r = checkNonNeg(c.lookAheadM, "camera.lookAheadM"); !r)
        return r;
    if (auto r = checkNonNeg(c.lookHeightM, "camera.lookHeightM"); !r)
        return r;
    if (auto r = checkPos(c.fovBaseDeg, "camera.fovBaseDeg"); !r)
        return r;
    if (auto r = checkNonNeg(c.fovTopSpeedAddDeg, "camera.fovTopSpeedAddDeg"); !r)
        return r;
    if (auto r = checkNonNeg(c.fovBoostAddDeg, "camera.fovBoostAddDeg"); !r)
        return r;
    if (auto r = checkNonNeg(c.maxRollDeg, "camera.maxRollDeg"); !r)
        return r;

    return {};
}

bgl::core::Result<void> ConfigLoader::ValidateTrackDef(const TrackDef& track) {
    if (track.controlPoints.size() < 6) {
        return std::unexpected("Track must have at least 6 controlPoints");
    }
    for (size_t i = 0; i < track.controlPoints.size(); ++i) {
        const auto& cp = track.controlPoints[i];
        if (!IsFiniteVec3(cp.pos) || !std::isfinite(cp.width) || !std::isfinite(cp.bankDeg)) {
            return std::unexpected("Track controlPoint contains non-finite values");
        }
        if (cp.width < 6.0f) {
            return std::unexpected("Track controlPoint width must be >= 6.0 m");
        }
    }
    if (!IsFiniteVec3(track.theme.skyZenith) || !IsFiniteVec3(track.theme.skyHorizon) ||
        !IsFiniteVec3(track.theme.fogColor) || !std::isfinite(track.theme.cloudCoverage) ||
        !std::isfinite(track.theme.fogStartM) || !std::isfinite(track.theme.fogDensity) ||
        !std::isfinite(track.theme.fogMaxBlend) || !std::isfinite(track.theme.sunAzimuthDeg) ||
        !std::isfinite(track.theme.sunElevationDeg) || !std::isfinite(track.theme.oceanLevelY)) {
        return std::unexpected("Track theme contains non-finite values");
    }
    for (const auto& pad : track.boostPads) {
        if (!std::isfinite(pad.sStart) || !std::isfinite(pad.sEnd) || !std::isfinite(pad.dCenter) ||
            !std::isfinite(pad.halfWidth) || pad.halfWidth <= 0.0f) {
            return std::unexpected("Track boostPad contains invalid values");
        }
    }
    if (track.sectors[0] <= 0.0f || track.sectors[0] >= track.sectors[1] || track.sectors[1] >= 1.0f) {
        return std::unexpected("Track sectors must satisfy 0 < s0 < s1 < 1");
    }
    return {};
}

bgl::core::Result<CarConfig> ConfigLoader::LoadCarConfig(const std::filesystem::path& path) {
    std::ifstream ifs{path};
    if (!ifs.is_open()) {
        return std::unexpected("Failed to open car config: " + path.string());
    }
    json j;
    try {
        ifs >> j;
    } catch (const std::exception& e) {
        return std::unexpected(std::string{"Failed to parse car config JSON: "} + e.what());
    }

    CarConfig cfg{};
    try {
        cfg.id = j.value("id", cfg.id);
        cfg.name = j.value("name", cfg.name);
        cfg.model = j.value("model", cfg.model);

        if (j.contains("physics")) {
            const auto& p = j.at("physics");
            cfg.physics.topSpeedNormalKmh = p.value("topSpeedNormalKmh", cfg.physics.topSpeedNormalKmh);
            cfg.physics.topSpeedBoostKmh = p.value("topSpeedBoostKmh", cfg.physics.topSpeedBoostKmh);
            cfg.physics.baseAccelMs2 = p.value("baseAccelMs2", cfg.physics.baseAccelMs2);
            cfg.physics.accelCurveExponent = p.value("accelCurveExponent", cfg.physics.accelCurveExponent);
            cfg.physics.brakeDecelMs2 = p.value("brakeDecelMs2", cfg.physics.brakeDecelMs2);
            cfg.physics.coastDecelMs2 = p.value("coastDecelMs2", cfg.physics.coastDecelMs2);
            if (!ReadFloatArray(p, "gearTopSpeedsKmh", cfg.physics.gearTopSpeedsKmh)) {
                return std::unexpected("Invalid gearTopSpeedsKmh array");
            }
            cfg.physics.gearDownHysteresisKmh = p.value("gearDownHysteresisKmh", cfg.physics.gearDownHysteresisKmh);
            cfg.physics.carHalfWidthM = p.value("carHalfWidthM", cfg.physics.carHalfWidthM);
            cfg.physics.wheelRadiusM = p.value("wheelRadiusM", cfg.physics.wheelRadiusM);
            cfg.physics.massKg = p.value("massKg", cfg.physics.massKg);
            cfg.physics.yawInertiaKgM2 = p.value("yawInertiaKgM2", cfg.physics.yawInertiaKgM2);
            cfg.physics.wheelbaseM = p.value("wheelbaseM", cfg.physics.wheelbaseM);
            cfg.physics.trackWidthM = p.value("trackWidthM", cfg.physics.trackWidthM);
            cfg.physics.cgHeightM = p.value("cgHeightM", cfg.physics.cgHeightM);
            cfg.physics.frontWeightBias = p.value("frontWeightBias", cfg.physics.frontWeightBias);
            cfg.physics.dragAreaCdA = p.value("dragAreaCdA", cfg.physics.dragAreaCdA);
            cfg.physics.downforceAreaClA = p.value("downforceAreaClA", cfg.physics.downforceAreaClA);
            cfg.physics.peakEngineTorqueNm = p.value("peakEngineTorqueNm", cfg.physics.peakEngineTorqueNm);
            if (!ReadFloatArray(p, "gearRatios", cfg.physics.gearRatios)) {
                return std::unexpected("Invalid gearRatios array");
            }
            cfg.physics.finalDriveRatio = p.value("finalDriveRatio", cfg.physics.finalDriveRatio);
            cfg.physics.tireGripMu = p.value("tireGripMu", cfg.physics.tireGripMu);
            cfg.physics.corneringStiffnessNPerRad =
                p.value("corneringStiffnessNPerRad", cfg.physics.corneringStiffnessNPerRad);
            cfg.physics.brakeBiasFront = p.value("brakeBiasFront", cfg.physics.brakeBiasFront);
            cfg.physics.manualGearbox = p.value("manualGearbox", cfg.physics.manualGearbox);
            cfg.physics.absEnabled = p.value("absEnabled", cfg.physics.absEnabled);
            cfg.physics.tcsEnabled = p.value("tcsEnabled", cfg.physics.tcsEnabled);
            cfg.physics.driftAssistEnabled = p.value("driftAssistEnabled", cfg.physics.driftAssistEnabled);
        }
        if (j.contains("drift")) {
            const auto& d = j.at("drift");
            cfg.drift.minEntryKmh = d.value("minEntryKmh", cfg.drift.minEntryKmh);
            cfg.drift.abortSpeedKmh = d.value("abortSpeedKmh", cfg.drift.abortSpeedKmh);
            cfg.drift.minSteerToInitiate = d.value("minSteerToInitiate", cfg.drift.minSteerToInitiate);
            cfg.drift.initiationDurationSec = d.value("initiationDurationSec", cfg.drift.initiationDurationSec);
            cfg.drift.minAngleDeg = d.value("minAngleDeg", cfg.drift.minAngleDeg);
            cfg.drift.maxAngleDeg = d.value("maxAngleDeg", cfg.drift.maxAngleDeg);
            cfg.drift.speedRetention = d.value("speedRetention", cfg.drift.speedRetention);
            cfg.drift.switchWindowSec = d.value("switchWindowSec", cfg.drift.switchWindowSec);
            cfg.drift.maxComboMultiplier = d.value("maxComboMultiplier", cfg.drift.maxComboMultiplier);
            if (!ReadFloatArray(d, "exitBoostTiersSec", cfg.drift.exitBoostTiersSec) ||
                !ReadFloatArray(d, "exitBoostSpeedKmh", cfg.drift.exitBoostSpeedKmh) ||
                !ReadFloatArray(d, "exitBoostDurationSec", cfg.drift.exitBoostDurationSec)) {
                return std::unexpected("Invalid drift exitBoost arrays");
            }
        }
        if (j.contains("boost")) {
            const auto& b = j.at("boost");
            cfg.boost.minActivationPercent = b.value("minActivationPercent", cfg.boost.minActivationPercent);
            cfg.boost.drainPerSec = b.value("drainPerSec", cfg.boost.drainPerSec);
            cfg.boost.driftChargeBasePerSec = b.value("driftChargeBasePerSec", cfg.boost.driftChargeBasePerSec);
            cfg.boost.closeWallDistM = b.value("closeWallDistM", cfg.boost.closeWallDistM);
            cfg.boost.closeWallChargeBonus = b.value("closeWallChargeBonus", cfg.boost.closeWallChargeBonus);
            cfg.boost.curbChargeBonus = b.value("curbChargeBonus", cfg.boost.curbChargeBonus);
            cfg.boost.padChargePercent = b.value("padChargePercent", cfg.boost.padChargePercent);
            cfg.boost.startBoostImpulseKmh = b.value("startBoostImpulseKmh", cfg.boost.startBoostImpulseKmh);
        }
        if (j.contains("wallSlide")) {
            const auto& w = j.at("wallSlide");
            cfg.wallSlide.softImpactMaxDeg = w.value("softImpactMaxDeg", cfg.wallSlide.softImpactMaxDeg);
            cfg.wallSlide.softSpeedLossPerSec = w.value("softSpeedLossPerSec", cfg.wallSlide.softSpeedLossPerSec);
            cfg.wallSlide.hardImpactSpeedMult = w.value("hardImpactSpeedMult", cfg.wallSlide.hardImpactSpeedMult);
            cfg.wallSlide.respawnStuckSec = w.value("respawnStuckSec", cfg.wallSlide.respawnStuckSec);
        }
        if (j.contains("camera")) {
            const auto& c = j.at("camera");
            cfg.camera.chaseDistM = c.value("chaseDistM", cfg.camera.chaseDistM);
            cfg.camera.chaseHeightM = c.value("chaseHeightM", cfg.camera.chaseHeightM);
            cfg.camera.lookAheadM = c.value("lookAheadM", cfg.camera.lookAheadM);
            cfg.camera.lookHeightM = c.value("lookHeightM", cfg.camera.lookHeightM);
            cfg.camera.fovBaseDeg = c.value("fovBaseDeg", cfg.camera.fovBaseDeg);
            cfg.camera.fovTopSpeedAddDeg = c.value("fovTopSpeedAddDeg", cfg.camera.fovTopSpeedAddDeg);
            cfg.camera.fovBoostAddDeg = c.value("fovBoostAddDeg", cfg.camera.fovBoostAddDeg);
            cfg.camera.maxRollDeg = c.value("maxRollDeg", cfg.camera.maxRollDeg);
        }
    } catch (const std::exception& e) {
        return std::unexpected(std::string{"Malformed car config field: "} + e.what());
    }

    if (auto v = ValidateCarConfig(cfg); !v) {
        return std::unexpected(v.error());
    }
    return cfg;
}

bgl::core::Result<TrackDef> ConfigLoader::LoadTrackDef(const std::filesystem::path& path) {
    std::ifstream ifs{path};
    if (!ifs.is_open()) {
        return std::unexpected("Failed to open track config: " + path.string());
    }
    json j;
    try {
        ifs >> j;
    } catch (const std::exception& e) {
        return std::unexpected(std::string{"Failed to parse track JSON: "} + e.what());
    }

    TrackDef track{};
    try {
        track.id = j.value("id", track.id);
        track.name = j.value("name", track.name);
        track.reverse = j.value("reverse", track.reverse);
        track.theme.biome = j.value("biome", track.theme.biome);

        if (j.contains("theme")) {
            const auto& t = j.at("theme");
            if (!ReadVec3(t, "skyZenith", track.theme.skyZenith) ||
                !ReadVec3(t, "skyHorizon", track.theme.skyHorizon) || !ReadVec3(t, "fogColor", track.theme.fogColor)) {
                return std::unexpected("Invalid theme color vector in track JSON");
            }
            track.theme.cloudCoverage = t.value("cloudCoverage", track.theme.cloudCoverage);
            track.theme.fogStartM = t.value("fogStartM", track.theme.fogStartM);
            track.theme.fogDensity = t.value("fogDensity", track.theme.fogDensity);
            track.theme.fogMaxBlend = t.value("fogMaxBlend", track.theme.fogMaxBlend);
            track.theme.sunAzimuthDeg = t.value("sunAzimuthDeg", track.theme.sunAzimuthDeg);
            track.theme.sunElevationDeg = t.value("sunElevationDeg", track.theme.sunElevationDeg);
            track.theme.hasOcean = t.value("hasOcean", track.theme.hasOcean);
            track.theme.oceanLevelY = t.value("oceanLevelY", track.theme.oceanLevelY);
        }

        if (j.contains("controlPoints") && j.at("controlPoints").is_array()) {
            for (const auto& cpJson : j.at("controlPoints")) {
                TrackControlPoint cp{};
                if (!ReadVec3(cpJson, "pos", cp.pos)) {
                    return std::unexpected("Invalid controlPoint pos");
                }
                cp.width = cpJson.value("width", cp.width);
                cp.bankDeg = cpJson.value("bankDeg", cp.bankDeg);
                cp.curbLeft = cpJson.value("curbLeft", cp.curbLeft);
                cp.curbRight = cpJson.value("curbRight", cp.curbRight);
                cp.barrierLeft = ParseBarrierType(cpJson.value("barrierLeft", std::string{"ConcreteCyanWhite"}));
                cp.barrierRight = ParseBarrierType(cpJson.value("barrierRight", std::string{"ConcreteCyanWhite"}));
                cp.isElevatedBridge = cpJson.value("isElevatedBridge", cp.isElevatedBridge);
                cp.isTunnel = cpJson.value("isTunnel", cp.isTunnel);
                cp.runoffWidthM = std::max(0.0f, cpJson.value("runoffWidthM", cp.runoffWidthM));
                track.controlPoints.push_back(cp);
            }
        }

        if (j.contains("boostPads") && j.at("boostPads").is_array()) {
            for (const auto& padJson : j.at("boostPads")) {
                BoostPadDef pad{};
                pad.sStart = padJson.value("sStart", pad.sStart);
                pad.sEnd = padJson.value("sEnd", pad.sEnd);
                pad.dCenter = padJson.value("dCenter", pad.dCenter);
                pad.halfWidth = padJson.value("halfWidth", pad.halfWidth);
                track.boostPads.push_back(pad);
            }
        }

        if (!ReadFloatArray(j, "sectors", track.sectors)) {
            return std::unexpected("Invalid sectors array in track JSON");
        }

        if (j.contains("landmarks") && j.at("landmarks").is_array()) {
            for (const auto& lmJson : j.at("landmarks")) {
                TrackPropPlacement lm{};
                lm.prefab = lmJson.value("prefab", std::string{});
                if (!ReadVec3(lmJson, "pos", lm.pos) || !ReadVec3(lmJson, "tint", lm.tint)) {
                    return std::unexpected("Invalid landmark vector");
                }
                lm.yawDeg = lmJson.value("yawDeg", lm.yawDeg);
                lm.scale = lmJson.value("scale", lm.scale);
                lm.alignToTrack = lmJson.value("alignToTrack", lm.alignToTrack);
                lm.s = lmJson.value("s", lm.s);
                lm.d = lmJson.value("d", lm.d);
                track.landmarks.push_back(std::move(lm));
            }
        }

        if (j.contains("propZones") && j.at("propZones").is_array()) {
            for (const auto& pzJson : j.at("propZones")) {
                TrackPropZoneDef pz{};
                pz.sMin = pzJson.value("sMin", pz.sMin);
                pz.sMax = pzJson.value("sMax", pz.sMax);
                pz.side = pzJson.value("side", pz.side);
                pz.surface = pzJson.value("surface", pz.surface);
                pz.curvatureThreshold = pzJson.value("curvatureThreshold", pz.curvatureThreshold);
                pz.dOffsetMin = pzJson.value("dOffsetMin", pz.dOffsetMin);
                pz.dOffsetMax = pzJson.value("dOffsetMax", pz.dOffsetMax);
                pz.spacingM = pzJson.value("spacingM", pz.spacingM);
                if (pzJson.contains("prefabs") && pzJson.at("prefabs").is_array()) {
                    for (const auto& pf : pzJson.at("prefabs")) {
                        pz.prefabs.push_back(pf.get<std::string>());
                    }
                }
                track.propZones.push_back(std::move(pz));
            }
        }

        if (j.contains("medals") && j.at("medals").is_object()) {
            const auto& m = j.at("medals");
            track.medals.bronzeSec = m.value("bronzeSec", track.medals.bronzeSec);
            track.medals.silverSec = m.value("silverSec", track.medals.silverSec);
            track.medals.goldSec = m.value("goldSec", track.medals.goldSec);
            track.medals.platinumSec = m.value("platinumSec", track.medals.platinumSec);
            track.medals.driftBronze = m.value("driftBronze", track.medals.driftBronze);
            track.medals.driftSilver = m.value("driftSilver", track.medals.driftSilver);
            track.medals.driftGold = m.value("driftGold", track.medals.driftGold);
        }

        if (j.contains("minimapContextRoads") && j.at("minimapContextRoads").is_array()) {
            for (const auto& roadJson : j.at("minimapContextRoads")) {
                if (!roadJson.is_array()) {
                    continue;
                }
                std::vector<glm::vec2> road{};
                for (const auto& pt : roadJson) {
                    if (pt.is_array() && pt.size() == 2) {
                        road.emplace_back(pt[0].get<float>(), pt[1].get<float>());
                    }
                }
                if (road.size() >= 2) {
                    track.minimapContextRoads.push_back(std::move(road));
                }
            }
        }
    } catch (const std::exception& e) {
        return std::unexpected(std::string{"Malformed track JSON field: "} + e.what());
    }

    if (auto v = ValidateTrackDef(track); !v) {
        return std::unexpected(v.error());
    }
    if (track.reverse) {
        track.reverse = false;
        ReverseTrackDef(track);
    }
    return track;
}

void ConfigLoader::ReverseTrackDef(TrackDef& track) {
    if (track.controlPoints.size() < 2u) {
        return;
    }
    TrackSpline fwdSpline{};
    float trackLen{0.0f};
    if (fwdSpline.Build(track.controlPoints, track.boostPads)) {
        trackLen = fwdSpline.GetTotalLength();
    }
    if (trackLen <= 1.0f) {
        for (size_t i{0}; i < track.controlPoints.size(); ++i) {
            const auto& a{track.controlPoints[i].pos};
            const auto& b{track.controlPoints[(i + 1u) % track.controlPoints.size()].pos};
            trackLen += glm::length(b - a);
        }
    }

    std::reverse(track.controlPoints.begin(), track.controlPoints.end());
    // Rotate last -> first so starting line stays near original start point facing backward
    std::rotate(track.controlPoints.begin(), track.controlPoints.end() - 1, track.controlPoints.end());
    for (auto& cp : track.controlPoints) {
        cp.bankDeg = -cp.bankDeg;
        std::swap(cp.curbLeft, cp.curbRight);
        std::swap(cp.barrierLeft, cp.barrierRight);
    }

    for (auto& pad : track.boostPads) {
        const float newStart{std::clamp(trackLen - pad.sEnd, 0.0f, trackLen)};
        const float newEnd{std::clamp(trackLen - pad.sStart, 0.0f, trackLen)};
        pad.sStart = std::min(newStart, newEnd);
        pad.sEnd = std::max(newStart, newEnd);
        pad.dCenter = -pad.dCenter;
    }
    std::sort(track.boostPads.begin(), track.boostPads.end(),
              [](const BoostPadDef& a, const BoostPadDef& b) { return a.sStart < b.sStart; });

    const float s0{track.sectors[0]};
    const float s1{track.sectors[1]};
    track.sectors[0] = std::clamp(1.0f - s1, 0.05f, 0.90f);
    track.sectors[1] = std::clamp(1.0f - s0, track.sectors[0] + 0.05f, 0.95f);
    track.reverse = !track.reverse;
}

} // namespace racer::sim
