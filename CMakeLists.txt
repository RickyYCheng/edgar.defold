cmake_minimum_required(VERSION 3.16)
project(edgar LANGUAGES CXX)

# Host-only tests and embedding. Defold builds the native extension from ext.manifest.
add_library(edgar STATIC
    edgar/src/core/layout.cpp
    edgar/src/core/generator.cpp
    edgar/src/core/placement.cpp
    edgar/src/core/model.cpp
    edgar/src/core/chains.cpp
    edgar/src/core/doors.cpp
    edgar/src/core/configuration_spaces.cpp
    edgar/src/core/graphs.cpp
    edgar/src/core/geometry.cpp
    edgar/src/core/partitioning.cpp
    edgar/src/core/overlap.cpp
)
target_include_directories(edgar PUBLIC edgar/include)
target_compile_features(edgar PUBLIC cxx_std_17)
set_target_properties(edgar PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(edgar PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(edgar PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(EDGAR_SANITIZE "Instrument the core and tests with Clang or GCC sanitizers" OFF)
if(EDGAR_SANITIZE)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        target_compile_options(edgar PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(edgar PUBLIC -fsanitize=address,undefined)
    else()
        message(FATAL_ERROR "Use clang++ or g++ with EDGAR_SANITIZE. MSVC Debug runs CRT heap checks directly.")
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(edgar_tests
        tests/main.cpp
        tests/space_oracle.cpp
        tests/complex.cpp
        tests/generator.cpp
        tests/doors.cpp
        tests/graphs.cpp
        tests/geometry.cpp
    )
    target_link_libraries(edgar_tests PRIVATE edgar)
    add_test(NAME edgar.core COMMAND edgar_tests)
    add_executable(edgar_lifetime_tests tests/lifetime.cpp)
    target_link_libraries(edgar_lifetime_tests PRIVATE edgar)
    add_test(NAME edgar.lifetime COMMAND edgar_lifetime_tests)
endif()

option(EDGAR_TEST_LUA "Test the binding with a host Lua 5.1 library" OFF)
if(BUILD_TESTING AND EDGAR_TEST_LUA)
    find_package(Lua 5.1 EXACT REQUIRED)
    add_executable(edgar_lua_tests
        tests/lua_runner.cpp
        edgar/src/bind/level_parser.cpp
        edgar/src/bind/lua_api.cpp
    )
    target_compile_definitions(edgar_lua_tests PRIVATE EDGAR_STANDALONE_LUA)
    target_include_directories(edgar_lua_tests PRIVATE ${LUA_INCLUDE_DIR})
    target_link_libraries(edgar_lua_tests PRIVATE edgar ${LUA_LIBRARIES})
    add_test(NAME edgar.lua COMMAND edgar_lua_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/binding.lua")
    set_tests_properties(edgar.lua PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
