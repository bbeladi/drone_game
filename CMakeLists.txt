cmake_minimum_required(VERSION 3.20)
project(SwarmCommander LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Use archive timestamps from extraction time (avoids spurious rebuilds).
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)

# ---- GLFW (window/input/context). URL archive, so git is not required. ----
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/archive/refs/tags/3.4.zip)
FetchContent_MakeAvailable(glfw)

# ---- GLAD: the glad2-generated GL loader bundled in GLFW's source tree. ----
set(GLAD_INCLUDE_DIR "${glfw_SOURCE_DIR}/deps")
if(NOT EXISTS "${GLAD_INCLUDE_DIR}/glad/gl.h")
    message(FATAL_ERROR "glad/gl.h not found in GLFW sources at ${GLAD_INCLUDE_DIR}")
endif()

# ---- stb (header-only; we use stb_easy_font.h for HUD text) ----
FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/refs/heads/master.zip)
FetchContent_MakeAvailable(stb)   # no CMakeLists in stb: this just downloads it

# ---- OpenMP ----
find_package(OpenMP REQUIRED)

add_executable(swarm_commander
    src/main.cpp
    src/Game.cpp
    # simulation (no OpenGL)
    src/Simulation.cpp
    src/Swarm.cpp
    src/Map.cpp
    src/WaveManager.cpp
    src/Upgrade.cpp
    src/SpatialGrid.cpp
    src/CommandBase.cpp
    src/EnergyCrystal.cpp
    src/ScoreManager.cpp
    src/utils.cpp
    src/Modes.cpp
    # rendering / app
    src/glad_impl.cpp
    src/GLUtil.cpp
    src/SpriteRenderer.cpp
    src/SpriteAtlas.cpp
    src/ShapeRenderer.cpp
    src/HomeBase.cpp
    src/Battlefield.cpp
)

target_include_directories(swarm_commander PRIVATE src "${GLAD_INCLUDE_DIR}" "${stb_SOURCE_DIR}")
target_link_libraries(swarm_commander PRIVATE glfw OpenMP::OpenMP_CXX)

if(MSVC)
    # /fp:precise is the default; never switch to /fp:fast (determinism).
    target_compile_options(swarm_commander PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(swarm_commander PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT swarm_commander)
else()
    target_compile_options(swarm_commander PRIVATE -Wall -Wextra)
endif()
