/**
 * @file RacerTypes.hpp
 * @brief Pure POD simulation types for the 3D Arcade Racer (zero rendering/platform dependencies).
 */
#ifndef RACER_SIM_RACERTYPES_HPP
#define RACER_SIM_RACERTYPES_HPP

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace racer::sim {

enum class BarrierType : uint8_t {
    None = 0,
    ConcreteCyanWhite,
    MetalGuardrail,
    ConcreteWithRail,
};

enum class DriftState : uint8_t {
    NormalGrip = 0,
    DriftInitiation,
    ActiveDrift,
    DriftExitBoost,
    WallSlide,
    Airborne,
};

enum class ExitBoostTier : uint8_t {
    None = 0,
    Mini,
    Super,
    Ultra,
};

struct TrackControlPoint {
    glm::vec3 pos{0.0f};
    float width{14.0f};
    float bankDeg{0.0f};
    bool curbLeft{false};
    bool curbRight{false};
    BarrierType barrierLeft{BarrierType::ConcreteCyanWhite};
    BarrierType barrierRight{BarrierType::ConcreteCyanWhite};
    bool isElevatedBridge{false};
    bool isTunnel{false};
    float runoffWidthM{0.0f};
};

struct TrackMedalsDef {
    double bronzeSec{220.0};
    double silverSec{200.0};
    double goldSec{182.0};
    double platinumSec{170.0};
    int32_t driftBronze{8000};
    int32_t driftSilver{16000};
    int32_t driftGold{28000};
};

enum class GameMode : uint8_t {
    ArcadeRace = 0,
    TimeTrial,
    DriftAttack,
    GrandPrix,
    Eliminator,
};

struct BoostPadDef {
    float sStart{0.0f};
    float sEnd{0.0f};
    float dCenter{0.0f};
    float halfWidth{1.6f};
};

struct TrackThemeDef {
    std::string biome{"beach"};
    glm::vec3 skyZenith{0.10f, 0.40f, 0.88f};
    glm::vec3 skyHorizon{0.58f, 0.83f, 0.96f};
    float cloudCoverage{0.48f};
    glm::vec3 fogColor{0.72f, 0.87f, 0.95f};
    float fogStartM{140.0f};
    float fogDensity{0.0011f};
    float fogMaxBlend{0.88f};
    float sunAzimuthDeg{38.0f};
    float sunElevationDeg{42.0f};
    bool hasOcean{true};
    float oceanLevelY{0.0f};
};

struct TrackPropPlacement {
    std::string prefab{};
    glm::vec3 pos{0.0f};
    float yawDeg{0.0f};
    float scale{1.0f};
    glm::vec3 tint{1.0f};
    bool alignToTrack{false};
    float s{0.0f};
    float d{0.0f};
};

struct TrackPropZoneDef {
    float sMin{0.0f};
    float sMax{0.0f};
    std::string side{"both"};
    std::string surface{"terrain"}; ///< "terrain" or "ocean"
    float curvatureThreshold{0.0f};
    float dOffsetMin{9.5f};
    float dOffsetMax{22.0f};
    std::vector<std::string> prefabs{};
    float spacingM{24.0f};
};

struct TrackDef {
    std::string id{"coral_coast"};
    std::string name{"Coral Coast Loop"};
    bool reverse{false};
    TrackThemeDef theme{};
    std::vector<TrackControlPoint> controlPoints{};
    std::vector<BoostPadDef> boostPads{};
    std::array<float, 2> sectors{0.33f, 0.66f};
    std::vector<TrackPropPlacement> landmarks{};
    std::vector<TrackPropZoneDef> propZones{};
    std::vector<std::vector<glm::vec2>> minimapContextRoads{};
    TrackMedalsDef medals{};
};

struct CarPhysicsConfig {
    float topSpeedNormalKmh{235.0f};
    float topSpeedBoostKmh{295.0f};
    float baseAccelMs2{22.0f};
    float accelCurveExponent{1.35f};
    float brakeDecelMs2{34.0f};
    float coastDecelMs2{5.5f};
    std::array<float, 6> gearTopSpeedsKmh{55.0f, 98.0f, 142.0f, 188.0f, 232.0f, 295.0f};
    float gearDownHysteresisKmh{8.0f};
    float carHalfWidthM{1.05f};
    float wheelRadiusM{0.34f};
    float massKg{1420.0f};
    float yawInertiaKgM2{2550.0f};
    float wheelbaseM{2.64f};
    float trackWidthM{1.66f};
    float cgHeightM{0.46f};
    float frontWeightBias{0.52f};       // 0.53 coupe, 0.50 apex_s, 0.44 phantom_r
    float dragAreaCdA{0.68f};           // Cd * FrontalArea (m^2)
    float downforceAreaClA{0.45f};      // Cl * FrontalArea (m^2)
    float peakEngineTorqueNm{455.0f};
    std::array<float, 6> gearRatios{3.45f, 2.28f, 1.66f, 1.28f, 1.04f, 0.86f};
    float finalDriveRatio{3.73f};
    float tireGripMu{1.12f};
    float corneringStiffnessNPerRad{76000.0f};
    float brakeBiasFront{0.62f};
    bool manualGearbox{false};
    bool absEnabled{true};
    bool tcsEnabled{true};
    bool driftAssistEnabled{true};
};

struct CarDriftConfig {
    float minEntryKmh{90.0f};
    float abortSpeedKmh{70.0f};
    float minSteerToInitiate{0.35f};
    float initiationDurationSec{0.14f};
    float minAngleDeg{18.0f};
    float maxAngleDeg{40.0f};
    float speedRetention{0.92f};
    float switchWindowSec{0.85f};
    int32_t maxComboMultiplier{5};
    std::array<float, 3> exitBoostTiersSec{0.6f, 1.5f, 2.8f};
    std::array<float, 3> exitBoostSpeedKmh{12.0f, 22.0f, 32.0f};
    std::array<float, 3> exitBoostDurationSec{0.4f, 0.7f, 1.0f};
};

struct CarBoostConfig {
    float minActivationPercent{33.3f};
    float drainPerSec{18.5f};
    float driftChargeBasePerSec{16.0f};
    float closeWallDistM{1.4f};
    float closeWallChargeBonus{0.5f};
    float curbChargeBonus{0.25f};
    float padChargePercent{20.0f};
    float startBoostImpulseKmh{22.0f};
};

struct CarWallSlideConfig {
    float softImpactMaxDeg{25.0f};
    float softSpeedLossPerSec{0.06f};
    float hardImpactSpeedMult{0.65f};
    float respawnStuckSec{1.5f};
};

struct CarCameraConfig {
    float chaseDistM{5.8f};
    float chaseHeightM{2.15f};
    float lookAheadM{6.0f};
    float lookHeightM{1.05f};
    float fovBaseDeg{60.0f};
    float fovTopSpeedAddDeg{8.0f};
    float fovBoostAddDeg{10.0f};
    float maxRollDeg{2.5f};
};

struct CarConfig {
    std::string id{"drift_coupe_01"};
    std::string name{"Azure GT Coupe"};
    std::string model{"assets/models/car/coupe.glb"};
    CarPhysicsConfig physics{};
    CarDriftConfig drift{};
    CarBoostConfig boost{};
    CarWallSlideConfig wallSlide{};
    CarCameraConfig camera{};
};

struct CarControlInput {
    float steer{0.0f};    ///< [-1 = left, +1 = right]
    float throttle{0.0f}; ///< [0..1]
    float brake{0.0f};    ///< [0..1]
    bool driftHeld{false};
    bool driftPressed{false};
    bool brakeTapped{false};
    bool boostPressed{false};
    bool boostHeld{false};
    bool lookBack{false};
    bool respawnHeld{false};
    bool shiftUpPressed{false};
    bool shiftDownPressed{false};
};

struct ArcadeCarState {
    glm::vec3 worldPos{0.0f};
    glm::quat chassisRot{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat groundRot{1.0f, 0.0f, 0.0f, 0.0f}; ///< Unsprung road orientation (no pitch/roll) for wrapperRoot
    float trackGroundY{0.0f};
    float carY{0.0f};
    float verticalVel{0.0f};
    float chassisHeaveM{0.0f}; ///< Sprung body vertical heave offset (applied to Chassis_Sprung only)
    float airTimeSec{0.0f};
    bool isAirborne{false};
    float slipstreamStrength{0.0f}; ///< [0..1] drafting behind rival

    float s{0.0f};
    float d{0.0f};
    float yawRad{0.0f};
    float velAngleRad{0.0f};
    float slipAngleDeg{0.0f};
    float speedMs{0.0f};
    float speedKmh{0.0f};

    int32_t gear{1};
    float rpm01{0.0f};

    float boostPercent{0.0f};
    bool boostActive{false};
    ExitBoostTier exitBoostTier{ExitBoostTier::None};
    float exitBoostTimer{0.0f};
    float exitBoostBonusKmh{0.0f};
    float boostPadTimer{0.0f};

    DriftState driftState{DriftState::NormalGrip};
    int32_t driftDir{0}; ///< -1 = left, +1 = right, 0 = none
    float driftTimer{0.0f};
    float initiationTimer{0.0f};
    float switchWindowTimer{0.0f};
    float pendingDriftPts{0.0f};
    int32_t totalDriftPts{0};
    int32_t comboMult{1};

    std::array<float, 4> wheelSpinRad{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 4> wheelSteerRad{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 4> wheelOffsetY{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 4> wheelCamberRad{-0.035f, 0.035f, -0.042f, 0.042f};
    float frontSteerVisualRad{0.0f};
    float chassisPitchRad{0.0f};
    float chassisRollRad{0.0f};

    bool onCurb{false};
    bool inWallSlide{false};
    bool closeToWall{false};
    bool isBraking{false};
    bool isReversing{false};
    bool isOverdrive{false};
    bool inTunnel{false};
    float activeAeroPitchRad{0.0f};
    float brakeHeat01{0.0f};
    float backfireTimer{0.0f};
    float airPitchRad{0.0f};
    int32_t nearMissCount{0};
    int32_t apexCount{0};
    float wallHitAngleDeg{0.0f};
    int32_t lastBoostPadId{-1};

    float yawRateRadSec{0.0f};
    float vForwardMs{0.0f};
    float vLateralMs{0.0f};
    float lateralG{0.0f};
    float longitudinalG{0.0f};
    float gearShiftCutTimer{0.0f};
    std::array<float, 4> wheelLoadN{3500.0f, 3500.0f, 3500.0f, 3500.0f}; // FL, FR, RL, RR
    std::array<float, 4> wheelSlipRatio{0.0f, 0.0f, 0.0f, 0.0f};
};

enum class SimEventType : uint8_t {
    CountdownTick = 0,
    CountdownGo,
    StartBoost,
    GearShift,
    DriftBank,
    DriftSwitch,
    CloseWallBonus,
    CurbBonus,
    ComboLost,
    BoostIgnite,
    ExitBoost,
    BoostPad,
    WallSoftScrape,
    WallHardImpact,
    CheckpointSplit,
    WrongWayChanged,
    LapComplete,
    RaceFinish,
    AirborneLand,
    CarBump,
    SlipstreamActive,
    ApexHit,
    NearMiss,
    OverdriveIgnite,
    TrackProgressMilestone,
    PuddleSplash,
    ThrottleLiftPop,
    DestructibleHit,
};

struct SimEvent {
    SimEventType type{SimEventType::CountdownTick};
    float value0{0.0f};
    float value1{0.0f};
    int32_t intVal{0};
};

enum class RacePhase : uint8_t {
    Countdown = 0,
    Racing,
    Finished,
};

struct RaceSessionState {
    RacePhase phase{RacePhase::Countdown};
    float countdownTimer{2.7f};
    int32_t lastCountdownTick{4};
    bool startBoostEvaluated{false};
    bool startBoostAwarded{false};

    int32_t currentLap{1};
    int32_t totalLaps{3};
    uint8_t sectorMask{0};

    double totalRaceTimeSec{0.0};
    double currentLapTimeSec{0.0};
    std::array<double, 3> lapTimesSec{0.0, 0.0, 0.0};
    std::array<double, 3> bestSectorTimesSec{0.0, 0.0, 0.0};
    double lastSplitDeltaSec{0.0};
    float splitBannerTimerSec{0.0f};

    bool wrongWay{false};
    float wrongWayTimerSec{0.0f};
    bool currentLapInvalidated{false};
    bool cutWarningActive{false};
    float cutPenaltyTimerSec{0.0f};
    float offTrackAccumSec{0.0f};
    int32_t racePosition{1};
    int32_t totalRacers{6};
};

struct GhostSample {
    float timeSec{0.0f};
    glm::vec3 pos{0.0f};
    float yawRad{0.0f};
    float pitchRad{0.0f};
    float rollRad{0.0f};
    float speedKmh{0.0f};
};

} // namespace racer::sim

#endif // RACER_SIM_RACERTYPES_HPP
