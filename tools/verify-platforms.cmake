# Build the public Defold targets in isolated, reproducible project directories.
# Example usage is in docs/testing.md. This invokes the official Defold build server.
cmake_minimum_required(VERSION 3.16)
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(supported
    armv7-android arm64-android x86_64-android
    arm64-ios arm64_sim-ios
    x86_64-macos arm64-macos
    x86_64-win32 x86_64-linux arm64-linux
    wasm-web wasm_pthread-web)
if(NOT DEFINED EDGAR_ARCHS)
    set(EDGAR_ARCHS ${supported})
endif()
if(NOT EDGAR_ARCHS)
    message(FATAL_ERROR "Select one or more architectures from ${supported}")
endif()
foreach(arch IN LISTS EDGAR_ARCHS)
    if(NOT arch IN_LIST supported)
        message(FATAL_ERROR "Unknown architecture ${arch}")
    endif()
endforeach()
if(NOT EXISTS "${BOB_JAR}")
    message(FATAL_ERROR "Set -DBOB_JAR=/path/to/bob.jar")
endif()
get_filename_component(BOB_JAR "${BOB_JAR}" ABSOLUTE)
find_program(JAVA_EXECUTABLE NAMES java)
if(NOT JAVA_EXECUTABLE)
    message(FATAL_ERROR "Set -DJAVA_EXECUTABLE=/path/to/java")
endif()
if(NOT DEFINED EDGAR_BUILD_DIR)
    set(EDGAR_BUILD_DIR "${root}/build/platforms")
endif()
get_filename_component(EDGAR_BUILD_DIR "${EDGAR_BUILD_DIR}" ABSOLUTE)

# Share the input selection with the library and copy no unrelated project files.
set(files game.project edgar/ext.manifest edgar/edgar.script_api edgar/edgar_types.lua edgar/async.lua
    main/main.collection main/main.go main/main.script)
file(GLOB native RELATIVE "${root}"
    "${root}/edgar/include/edgar/*.h" "${root}/edgar/src/*/*.cpp" "${root}/edgar/src/*/*.h")
list(APPEND files ${native})
set(snapshot "")
foreach(file IN LISTS files)
    file(SHA256 "${root}/${file}" digest)
    string(APPEND snapshot "${digest}  ${file}\n")
endforeach()
string(SHA256 id "${snapshot}")
string(SUBSTRING "${id}" 0 12 id)
set(failed)
foreach(arch IN LISTS EDGAR_ARCHS)
    set(stage "${EDGAR_BUILD_DIR}/${id}/${arch}")
    foreach(file IN LISTS files)
        configure_file("${root}/${file}" "${stage}/${file}" COPYONLY)
    endforeach()
    file(WRITE "${stage}/inputs.sha256" "${snapshot}")
    message(STATUS "Building ${arch} in ${stage}")
    execute_process(
        COMMAND "${JAVA_EXECUTABLE}" -jar "${BOB_JAR}"
            --platform "${arch}" --architectures "${arch}" --variant release
            --build-server https://build.defold.com --max-cpu-threads 3 build
        WORKING_DIRECTORY "${stage}"
        RESULT_VARIABLE result)
    file(GLOB engines "${stage}/build/*/dmengine" "${stage}/build/*/dmengine.exe"
        "${stage}/build/*/libdmengine.so" "${stage}/build/*/dmengine.wasm")
    if(NOT result EQUAL 0 OR NOT engines)
        list(APPEND failed "${arch}")
    else()
        message(STATUS "Built ${arch} at ${engines}")
    endif()
endforeach()
if(failed)
    message(FATAL_ERROR "Check Bob logs for these targets ${failed}")
endif()
message(STATUS "All requested Defold engines built successfully.")
