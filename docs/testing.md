# Building and testing edgar.defold

[README](../README.md) · [Lua API](lua.md) · [Publication](../portal/README.md)

Defold builds the native extension from [ext.manifest](../edgar/ext.manifest). The CMake project is for standalone C++ use and host tests. All checks are opt-in local commands.

## Native extension layout

The public C++ entry point is [edgar/edgar.h](../edgar/include/edgar/edgar.h). Extender adds an extension's `include/` directory to other extensions' search paths. Keep public headers under `include/edgar/` and include them with the `edgar/` prefix. The private Lua headers live beside their implementation in `src/bind/`. The algorithm and its private helpers live in `src/core/`.

The C++ namespace is `Edgar`, the registration symbol is `EdgarExt` and the Lua module is `edgar`. The layout change only affects C++ include paths. The library archive and the platform check both include all nine public headers.

## Host checks

Use a C++17 compiler and CMake. The project accepts CMake 3.16 or later. The `ctest --test-dir` examples below use CMake 3.20 or later.

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host --config Debug
ctest --test-dir build/host -C Debug --output-on-failure
```

To include the native Lua binding, point CMake at a host Lua 5.1 development package. The library must match the host architecture and runtime. On Windows, use a Debug CRT build of Lua for a Debug CRT executable.

```sh
cmake -S . -B build/lua -DCMAKE_BUILD_TYPE=Debug -DEDGAR_TEST_LUA=ON
cmake --build build/lua --config Debug
ctest --test-dir build/lua -C Debug --verbose
```

If Lua is installed outside the compiler's search paths, add `-DLUA_INCLUDE_DIR=/path/to/headers -DLUA_LIBRARY=/path/to/library` when configuring. `edgar.lua` uses the actual C++ parser and bindings. It runs the Lua file directly, so edits to [binding.lua](../tests/binding.lua) can be tested by invoking CTest again. Defold-specific registration requires an engine test.

### Memory checks

- `edgar.lifetime` exercises 100 generator lifetimes after warm-up. Paths include ordinary completion, cancellation, early limits, invalid constraints and destruction between steps. A weak pointer checks that the last owner releases the shared door socket.
- The Lua runner uses a counting allocator. It closes five independent states and requires zero outstanding Lua blocks and bytes after each close. It also runs invalid input and abandoned coroutine tests.
- Under MSVC Debug, [HeapCheck](../tests/heap_check.h) compares CRT heap checkpoints around the repeated runs and checks heap integrity. A heap difference fails the test. Look for `MSVC debug CRT checkpoints` in verbose output. Other builds explicitly label the ownership-only check.
- AddressSanitizer and UndefinedBehaviorSanitizer instrument the C++ core, test binaries and optional binding. On systems with LeakSanitizer, enable leak detection too. On Windows, use the Debug CRT checks above for native leaks. Sanitizer success alone does not establish leak freedom.

```sh
cmake -S . -B build/sanitize -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=RelWithDebInfo -DEDGAR_SANITIZE=ON -DEDGAR_TEST_LUA=ON
cmake --build build/sanitize
ctest --test-dir build/sanitize --output-on-failure
```

Use `clang++` or `g++` with the GNU-style driver. Ensure the sanitizer runtime is on the executable or library search path. On Linux with LeakSanitizer, run `ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/sanitize --output-on-failure`.

## Test scope

The core suite groups many inputs in each test. Group counts and individual assertions are different metrics. To run just the stepping cases, pass `Stepping_` to the built `edgar_tests` executable.

| Area | Checks |
| --- | --- |
| [Geometry](../tests/geometry.cpp) | Orthogonal lines and intersections, inclusive endpoints, invalid outlines, rotations and reflections, polygon partitioning, clearance and an independent occupancy check. |
| [Graphs](../tests/graphs.cpp) | Vertex and edge rules, paths, bridges, bipartite matching, faces and all 32,768 simple labelled six-vertex graphs. |
| [Doors](../tests/doors.cpp) | Simple and manual openings, transformed ranges, sockets, direction, corridor turns, degenerate lines and point doors. |
| [Configuration spaces](../tests/space_oracle.cpp) | Independent cell occupancy and door enumeration for translated polygons, offsets, corridors and directed square openings. |
| [Layouts](../tests/generator.cpp) | Fixed rooms, topology validation, repeat rules, custom chains, clusters, random sequences, event callbacks, cancellation, seeded replay and a corridor corner shared by two walls. |
| [Frame scheduling](../tests/complex.cpp) | A 31-room graph including corridors. The same 24 seeds are compared between one-shot generation and slices of 1, 3 or 13 iterations. Tests also cover a soft time slice, total limits, re-entry and reuse. |
| [Lua](../tests/binding.lua) | All exported functions and generator methods, nested table validation, same-looking string and numeric IDs, all eight transforms, door pairing in world space, error recovery, concurrent suspended tasks, cancellation and input mutation. |

The port targets [upstream dev](https://github.com/OndrejNepozitek/Edgar-DotNet/tree/45e4b299d560b17d69a020c4fb4ed028c2ecd2c2). Upstream geometry, graph and generator scenarios are grouped by behavior. Managed collection internals, benchmark reports, persistence and rendering are outside this scope. For translated outlines and corridor corners the independent occupancy checks take precedence over historical invalid placements. A fixed seed is useful for replay within the same implementation. Cross-language layout identity is not required by these tests.

## Defold integration

Open the checkout's `game.project` and build. The console example must print `Edgar OK`, report four rooms over multiple frames and exit successfully. To check the distribution path, create another project, add the [dependency URL](../README.md#install), fetch libraries, and use the same example with no local `edgar/` folder.

Use the [Bob CLI](https://defold.com/manuals/bob/) matching your target editor release. The following manual command sends the extension sources to the official Defold build server for all listed architectures. It does not publish store packages or use signing credentials.

```sh
cmake -DBOB_JAR=/path/to/bob.jar -P tools/verify-platforms.cmake
```

To limit a run, add `"-DEDGAR_ARCHS=x86_64-win32;wasm-web"` before `-P`. If Java is outside PATH, pass `-DJAVA_EXECUTABLE=/path/to/java`. Each architecture uses a separate project under `build/platforms/<input-hash>/`, with a list of input hashes. The script checks that Bob returned an engine binary for each requested target.

| Platform | Bob architectures |
| --- | --- |
| Android | `armv7-android`, `arm64-android`, `x86_64-android` |
| iOS | `arm64-ios`, `arm64_sim-ios` |
| macOS | `x86_64-macos`, `arm64-macos` |
| Windows | `x86_64-win32` |
| Linux | `x86_64-linux`, `arm64-linux` |
| HTML5 | `wasm-web`, `wasm_pthread-web` |

Native extensions produce a [project-specific engine](https://defold.com/manuals/working-offline/). Running another version of Bob does not update the editor installed through Steam. Check the SDK used by the build with `java -jar bob.jar --version`.

For HTML5, the WebAssembly adapter in [wasm_sjlj.cpp](../edgar/src/bind/wasm_sjlj.cpp) connects Defold 1.14's precompiled Lua/dlib setjmp ABI to native C++ exception handling. It supplies 11 weak runtime symbols so Edgar can run alone or alongside another compatible copy. The linker can choose different objects for the throw and catch paths. Keep the shared `DefoldWasmSjljV1::Jump` type and all entry point signatures in sync across copies.

The [link test](../tests/web_link.cpp) forces the throw and catch to come from different object files. It checks the jump target and return code, ordinary C++ exceptions and a subsequent successful call. With Emscripten and Node.js on the path, run these commands from the repository root with a local `build` directory. You can substitute another extension's adapter in the first command to test a mixed pair.

```sh
em++ -std=c++17 -fwasm-exceptions -fno-rtti -Dinvoke_ii=probe_invoke -Demscripten_longjmp=probe_longjmp -c edgar/src/bind/wasm_sjlj.cpp -o build/web_probe.o
em++ -std=c++17 -fwasm-exceptions -fno-rtti -sENVIRONMENT=node -sEXIT_RUNTIME=1 tests/web_link.cpp build/web_probe.o edgar/src/bind/wasm_sjlj.cpp -o build/web_link.js
node build/web_link.js
```

Retest both Web targets on engine upgrades, including rejected native calls, Lua `pcall`, nested coroutine errors and a subsequent successful generation. Serve the threaded bundle with cross-origin isolation enabled. Check both link orders when another extension supplies the same ABI.

A successful remote engine build verifies compilation and linking. Test a running bundle on the target device and perform platform-specific signing and store checks separately.
