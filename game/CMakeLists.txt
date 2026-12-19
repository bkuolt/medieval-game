# Medieval Settlement Game (`game/`)
#
# T01 will add `medieval_sim` (platform-neutral C++23 gameplay) and `medieval_game`
# linking `bgl::engine` (`engine/`):
#
# if(NOT EMSCRIPTEN)
#     add_library(medieval_sim STATIC ...)
#     target_include_directories(medieval_sim PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>)
#     target_link_libraries(medieval_sim PUBLIC bgl::core)
#
#     add_executable(medieval_game src/main.cpp src/MedievalApp.cpp ...)
#     target_link_libraries(medieval_game PRIVATE medieval_sim bgl::engine)
# endif()
