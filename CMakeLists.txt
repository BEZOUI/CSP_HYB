cmake_minimum_required(VERSION 3.14)
project(HYB_CSP_Solver VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ── Optimization flags ─────────────────────────────────────────────────────────
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -fsanitize=address -Wall -Wextra -Wpedantic")

# ── Find dependencies ──────────────────────────────────────────────────────────
# TinyXML2 — fetched automatically if not found
find_package(tinyxml2 QUIET)

if(NOT tinyxml2_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        tinyxml2
        GIT_REPOSITORY https://github.com/leethomason/tinyxml2.git
        GIT_TAG        10.0.0
    )
    FetchContent_MakeAvailable(tinyxml2)
endif()

# ── Source files ───────────────────────────────────────────────────────────────
set(SOURCES
    src/main.cpp
    src/common.cpp
    src/xcsp2_parser.cpp
    src/solver.cpp
    src/propagators/str2.cpp
    src/propagators/str3.cpp
    src/propagators/compact_table.cpp
    src/propagators/adabit.cpp
    src/propagators/hyperpat.cpp
    src/propagators/hyb.cpp
)

# ── Executable ─────────────────────────────────────────────────────────────────
add_executable(hyb_solver ${SOURCES})

target_include_directories(hyb_solver PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

target_link_libraries(hyb_solver PRIVATE tinyxml2::tinyxml2)

# ── Platform-specific ──────────────────────────────────────────────────────────
if(UNIX)
    target_link_libraries(hyb_solver PRIVATE pthread)
endif()

# ── Install ────────────────────────────────────────────────────────────────────
install(TARGETS hyb_solver DESTINATION bin)

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
