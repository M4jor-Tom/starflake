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
add_library(starflake SHARED Game/main.cpp Domain/catalog.cpp Design/spec.cpp Design/play.cpp)
target_compile_features(starflake PRIVATE cxx_std_17)
target_compile_options(starflake PRIVATE -Wall -Wextra -Werror)
target_include_directories(starflake PRIVATE . Generated)
target_link_libraries(starflake PRIVATE godot::cpp nlohmann_json::nlohmann_json)
get_target_property(arch godot-cpp GODOTCPP_ARCH)
set_target_properties(starflake PROPERTIES
    OUTPUT_NAME "starflake.${GODOTCPP_TARGET}.${arch}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
