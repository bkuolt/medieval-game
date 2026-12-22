# 3D Arcade Racer (`games/3d-racer/`)

find_package(nlohmann_json REQUIRED)

add_library(racer_sim STATIC
    src/sim/ConfigLoader.cpp
    src/sim/TrackSpline.cpp
    src/sim/ArcadeCar.cpp
    src/sim/AiRivalController.cpp
    src/sim/GhostRecorder.cpp
    src/sim/RaceSession.cpp
    src/sim/RaceWorld.cpp
)
target_include_directories(racer_sim PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_link_libraries(racer_sim PUBLIC bgl::core nlohmann_json::nlohmann_json)

if(NOT EMSCRIPTEN)
    find_package(PNG REQUIRED)
    add_executable(3d_racer
        src/app/main.cpp
        src/app/RacerApp.cpp
        src/app/InputRouter.cpp
        src/app/HapticMixer.cpp
        src/app/ChaseCamController.cpp
        src/app/SaveManager.cpp
        src/app/ConfigHotReload.cpp
        src/render/TrackMeshBuilder.cpp
        src/render/TrackPass.cpp
        src/render/BeachTerrainPass.cpp
        src/render/OceanPass.cpp
        src/render/SkidmarkPass.cpp
        src/render/RacerVfx.cpp
        src/render/MinimapPass.cpp
        src/render/RacerHud.cpp
        src/render/RacerAudio.cpp
        src/render/RacerPrefabManager.cpp
    )
    target_link_libraries(3d_racer PRIVATE racer_sim bgl::engine PNG::PNG)

    if(BGL_BUILD_TESTING)
        find_package(GTest REQUIRED)
        add_executable(racer_sim_tests
            tests/test_smoke.cpp
            tests/test_track_spline.cpp
            tests/test_arcade_car.cpp
            tests/test_race_session.cpp
            tests/test_ai_rivals.cpp
            tests/test_ghost.cpp
            tests/test_airborne.cpp
            tests/test_h5_features.cpp
        )
        target_link_libraries(racer_sim_tests PRIVATE racer_sim GTest::gtest_main)
        include(GoogleTest)
        gtest_discover_tests(racer_sim_tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endif()
endif()
