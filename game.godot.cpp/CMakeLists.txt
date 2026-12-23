cmake_minimum_required(VERSION 3.22)
project(Starflake LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(GODOTCPP_API_VERSION "4.7" CACHE STRING "Godot API")
set(GODOTCPP_DISABLE_EXCEPTIONS OFF CACHE BOOL "Keep loader exceptions")
set(GODOTCPP_SYSTEM_HEADERS ON CACHE BOOL "Third party")
set(GODOTCPP_BUILD_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/build-profile.json"
    CACHE FILEPATH "Required classes")
add_subdirectory("$ENV{GODOT_CPP}" godot-cpp)
find_package(nlohmann_json CONFIG REQUIRED)
set(rules Domain/catalog.cpp Design/spec.cpp Design/play.cpp Sim/flight.cpp Sim/combat.cpp Sim/raiders.cpp Sim/hud.cpp Sim/session.cpp)
set(game Game/main.cpp Game/input.cpp Game/bindings.cpp Game/view.cpp Game/scenery.cpp Game/overlay.cpp Game/boot.cpp Game/boot_pad.cpp)
add_library(starflake SHARED ${game} ${rules})
option(STARFLAKE_TESTS "Build standalone gameplay checks" OFF)
if(STARFLAKE_TESTS)
    # The rules every test program exercises, built once with the sanitizers the programs use.
    # Objects, not an archive: each program holds all of them, so none of their mutants is left out.
    add_library(checked_rules OBJECT ${rules})
    target_include_directories(checked_rules PUBLIC . Generated)
    target_link_libraries(checked_rules PUBLIC godot::cpp nlohmann_json::nlohmann_json)
    add_executable(edges Tests/edges.cpp Tests/motion.cpp Tests/combat.cpp Tests/encounters.cpp Tests/trip.cpp Tests/display.cpp Tests/bindings.cpp Game/bindings.cpp)
    add_executable(scenarios Tests/scenarios.cpp Tests/travel_steps.cpp Tests/motion_steps.cpp Tests/combat_steps.cpp Tests/display_steps.cpp)
    set(programs edges scenarios)
    if(STARFLAKE_MUTATION_PLUGIN)
        # Mull compiles every mutant of the rules into their objects. A mutant also has to
        # fail the unit and loader tests, which the other builds compile outside CMake.
        target_compile_options(checked_rules PRIVATE
            -fpass-plugin=${STARFLAKE_MUTATION_PLUGIN} -grecord-command-line)
        # The plugin reads mull.yml: a change to it recompiles the rules.
        set_source_files_properties(${rules} PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/mull.yml)
        add_executable(unit Tests/unit.cpp)
        add_executable(load Tests/load.cpp Tests/spec_checks.cpp)
        list(APPEND programs unit load)
    endif()
    foreach(target IN LISTS programs ITEMS checked_rules)
        target_compile_options(${target} PRIVATE -UNDEBUG -fno-omit-frame-pointer
            -fsanitize=address,undefined -fno-sanitize-recover=all)
        # godot-cpp refuses sanitized builds that do not declare themselves as such.
        target_compile_definitions(${target} PRIVATE ASAN_ENABLED UBSAN_ENABLED)
    endforeach()
    foreach(target IN LISTS programs)
        target_link_libraries(${target} PRIVATE checked_rules)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endforeach()
endif()
set(targets starflake)
if(STARFLAKE_TESTS)
    list(APPEND targets checked_rules ${programs})
endif()
foreach(target IN LISTS targets)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
    target_include_directories(${target} PRIVATE . Generated)
    target_link_libraries(${target} PRIVATE nlohmann_json::nlohmann_json)
endforeach()
if(STARFLAKE_TESTS AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # GCC flags libstdc++'s own std::regex compiler as maybe-uninitialized under the sanitizers.
    set_source_files_properties(Tests/scenarios.cpp PROPERTIES COMPILE_OPTIONS -Wno-maybe-uninitialized)
endif()
target_link_libraries(starflake PRIVATE godot::cpp)
get_target_property(arch godot-cpp GODOTCPP_ARCH)
set_target_properties(starflake PROPERTIES
    OUTPUT_NAME "starflake.${GODOTCPP_TARGET}.${arch}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
