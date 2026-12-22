# Medieval Settlement Game (`games/medieval/`)

find_package(nlohmann_json REQUIRED)

add_library(medieval_sim STATIC
    src/sim/GameTypes.cpp
    src/sim/TerrainWorld.cpp
    src/sim/NavGrid.cpp
    src/sim/Picking.cpp
    src/sim/WorldLoader.cpp
    src/sim/Economy.cpp
    src/sim/Logistics.cpp
    src/sim/SettlementWorld.cpp
)
target_include_directories(medieval_sim PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_link_libraries(medieval_sim PUBLIC bgl::core nlohmann_json::nlohmann_json)

if(NOT EMSCRIPTEN)
    find_package(PNG REQUIRED)
    add_executable(medieval_game
        src/main.cpp
        src/MedievalApp.cpp
        src/render/PrefabRegistry.cpp
        src/render/TerrainPass.cpp
        src/render/WaterPass.cpp
        src/render/Overlay3D.cpp
        src/render/VillagerAnim.cpp
        src/render/FloraSystem.cpp
        src/render/AudioAdapter.cpp
        src/render/GameHud.cpp
    )
    target_link_libraries(medieval_game PRIVATE medieval_sim bgl::engine PNG::PNG)

    if(BGL_BUILD_TESTING)
        find_package(GTest REQUIRED)
        add_executable(medieval_sim_tests
            tests/test_terrain.cpp
            tests/test_sim.cpp
        )
        target_link_libraries(medieval_sim_tests PRIVATE medieval_sim GTest::gtest_main)
        include(GoogleTest)
        gtest_discover_tests(medieval_sim_tests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endif()
endif()
