# Medieval Settlement Game (`game/`)

add_library(medieval_sim STATIC
    src/sim/GameTypes.cpp
)
target_include_directories(medieval_sim PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_link_libraries(medieval_sim PUBLIC bgl::core)

if(NOT EMSCRIPTEN)
    add_executable(medieval_game
        src/main.cpp
        src/MedievalApp.cpp
        src/render/PrefabRegistry.cpp
    )
    target_link_libraries(medieval_game PRIVATE medieval_sim bgl::engine)
endif()
