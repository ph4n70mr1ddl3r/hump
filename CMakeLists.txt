cmake_minimum_required(VERSION 3.15)
project(PokerServer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTS "Build tests" ON)
option(BUILD_SERVER "Build server executable" ON)
option(BUILD_CLIENT "Build client executable" ON)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/src)

# Header-only Boost (Asio/Beast). Locate Boost headers from standard paths or
# an explicit -DBOOST_INCLUDE_DIR=/path/to/include.
find_path(BOOST_INCLUDE_DIR boost/beast.hpp
    HINTS ${Boost_INCLUDE_DIRS}
    PATH_SUFFIXES include)
if(NOT BOOST_INCLUDE_DIR AND
   EXISTS "/tmp/opencode/boost-prefix/usr/include/boost/beast.hpp")
    # Compatibility fallback for environments without full Boost installed;
    # real Boost headers above take priority when available.
    set(BOOST_INCLUDE_DIR "/tmp/opencode/boost-prefix/usr/include")
    message(WARNING
        "Real Boost headers not found; using local Boost stub headers from "
        "/tmp/opencode/boost-prefix/usr/include. Server/client targets require "
        "full Boost.Asio/Boost.Beast headers.")
endif()
if(NOT BOOST_INCLUDE_DIR)
    message(FATAL_ERROR
        "Boost headers not found (boost/asio.hpp and boost/beast.hpp are required). "
        "Install Boost development headers (e.g. libboost-all-dev) or configure with "
        "-DBOOST_INCLUDE_DIR=/path/to/include.")
endif()
include_directories(${BOOST_INCLUDE_DIR})
add_definitions(-DBOOST_ALL_NO_LIB)

# nlohmann/json via FetchContent
include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.2
)
FetchContent_MakeAvailable(nlohmann_json)

# Google Test via FetchContent (if tests enabled)
if(BUILD_TESTS)
    enable_testing()
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.14.0
    )
    FetchContent_MakeAvailable(googletest)
    include(GoogleTest)
endif()

# Add source subdirectories
add_subdirectory(src)
if(BUILD_TESTS)
    add_subdirectory(tests)
endif()

# Installation (optional)
if(TARGET poker_server)
    install(TARGETS poker_server
            RUNTIME DESTINATION bin
            LIBRARY DESTINATION lib
            ARCHIVE DESTINATION lib)
endif()
if(TARGET poker_bot)
    install(TARGETS poker_bot
            RUNTIME DESTINATION bin
            LIBRARY DESTINATION lib
            ARCHIVE DESTINATION lib)
endif()