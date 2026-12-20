<p align="center">
  <img src="portal/thumbnail.png" alt="edgar.defold · Dungeon Generator" width="600">
</p>

# edgar.defold

edgar.defold turns a graph of rooms and connections into a **floor plan for 2D or 3D games**. It lays out rooms and corridors on a single plane using integer coordinates. Your game uses the resulting outlines, positions, transforms and paired door openings to build the scene.

[中文说明](README.zh-CN.md) · [Lua API](docs/lua.md) · [Build and test](docs/testing.md) · [Asset Portal](portal/README.md)

<p align="center">
  <img src="docs/dungeon-38.svg" width="400" alt="Seed 38. Spawn is at the top right and Boss at the bottom left.">
  <img src="docs/dungeon-73.svg" width="400" alt="Seed 73. Spawn is at the bottom left and Boss at the bottom right.">
</p>

These plans use the [same 11 rooms and 11 corridors](docs/dungeon.lua) with seeds `38` and `73`. The rooms move, but both routes from **Hall** to **Court** stay open, one through **Crypt** and the other through **Forge**.

## Install

In **game.project → Project → Dependencies**, add this [library](https://defold.com/manuals/libraries/) URL and choose **Project → Fetch Libraries**.

```text
https://github.com/RickyYCheng/edgar.defold/archive/refs/heads/main.zip
```

This URL tracks `main`. For reproducible releases, pin a commit or a [version tag](https://github.com/RickyYCheng/edgar.defold/tags). For local development, copy the entire `edgar/` folder next to your game's `game.project`.

The [native extension](https://defold.com/manuals/extensions/) registers the global `edgar` module. Defold builds it via `edgar/ext.manifest`. Only the coroutine helper needs `require`. The runtime was tested with Bob 1.14.2. The separate extension registration path for 1.14.1 still needs a build check.

To run the example, open a checkout of this repository in Defold and build it. The [example script](main/main.script) advances a four-room cycle once per update, prints the result and exits. The dependency ZIP omits the example.

## Generate a layout

A corridor is a room with `is_corridor = true` and exactly two ordinary neighbors. Here `bridge` joins `spawn` to `exit`. Its `hall` template allows a horizontal or vertical passage with a door at each end.

```lua
---@type Edgar.Level
local level = {
    templates = {
        square = { width = 6, height = 6, corner_distance = 1 },
        hall = {
            width = 4, height = 3,
            doors = {
                { from = {0, 1}, to = {0, 2} },
                { from = {4, 1}, to = {4, 2} }
            },
            transformations = { "identity", "rotate90" }
        }
    },
    rooms = {
        { id = "spawn", templates = { "square" } },
        { id = "bridge", templates = { "hall" }, is_corridor = true },
        { id = "exit", templates = { "square" } }
    },
    connections = { { "spawn", "bridge" }, { "bridge", "exit" } },
    constraints = { { room = "spawn", template = "square", position = {0, 0} } }
}

local layout, err, run = edgar.generate(level, { seed = 42 })
assert(layout, err)
local exit = layout.by_id.exit
print(exit.position.x, exit.position.y, run.iterations)
for _, room in ipairs(layout.rooms) do
    for _, door in ipairs(room.doors) do
        local p = door.door_line.from
        print(room.id, door.to_room, room.position.x + p.x, room.position.y + p.y)
    end
end
```

## Use the floor plan in 2D or 3D

The points in `room.outline` and `door.door_line` already include the selected rotation or reflection. Add `room.position` once to get their coordinates on the layout grid.

- **In 2D**, fill the cells inside each outline with tiles. Multiply grid coordinates by your tile size to position sprites.
- **In 3D**, map the same points onto a floor plane. Use room outlines to build floors and walls, leaving openings along the door segments. Your game supplies the models, wall heights, elevation changes and connections between floors.

For example, in a Y-up scene, map grid X to world X and grid Y to negative Z. Here each cell spans two world units and the floor sits at Y = 0.

```lua
local function floor_point(room, point, cell_size, floor_y)
    local x = room.position.x + point.x
    local y = room.position.y + point.y
    return x * cell_size, floor_y, -y * cell_size
end

local opening = exit.doors[1].door_line
local x, y, z = floor_point(exit, opening.from, 2, 0)
print(x, y, z)
```

Apply the same mapping to `opening.to` and the room's outline. edgar.defold checks overlap and clearance on the layout plane. Your game handles collisions in the 3D scene.

## Spread work over frames

Use the same `level` from above. Each `coroutine.resume` advances the search on the calling thread. With a budget of 16 iterations and 2 ms, the first limit reached causes a yield at the next safe point. A single geometry operation can take longer. Reading templates, constructing the generator and returning the final Lua tables are synchronous.

```lua
local async = require "edgar.async"

function init(self)
    self.task = assert(async.generate(level, { seed = 42 }, 16, 2))
end

function update(self, dt)
    if not self.task then return end
    local ok, layout, err, run = coroutine.resume(self.task)
    if not ok then
        self.task = nil
        error(layout)
    elseif layout or err then
        self.task = nil
        if err then print(err) else self.layout = layout end
    end
end

function final(self)
    if self.task then coroutine.resume(self.task, true) end
end
```

For direct control, use `edgar.new_generator` with `:begin_generation()`, `:step(iterations, milliseconds)`, `:is_generating()` and `:cancel_generation()`. A suspended step returns `nil, nil, run` with `run.status == "running"`. The same generator can run synchronously with `:generate_layout(seed)` after completion or cancellation.

The [script API](edgar/edgar.script_api) provides Defold editor help. [LuaLS declarations](edgar/edgar_types.lua) describe the nested tables and generator methods. Add `---@type Edgar.Level` to an input variable for field completion. Leave the declaration file unloaded.

<a id="cpp-core"></a>

## C++17 core

Include `<edgar/edgar.h>` and link the standalone CMake target `edgar`. No Defold SDK or Lua dependency is required for the core. For older C++ integrations, replace `<core/...>` with `<edgar/...>` to use the [extension-specific header paths](docs/testing.md#native-extension-layout). Lua calls stay the same.

```cpp
#include <edgar/edgar.h>

int main() {
    using namespace Edgar;
    RoomTemplateGrid2D square(PolygonGrid2D::GetSquare(6), SimpleDoorModeGrid2D(1, 1), "square");
    LevelDescriptionGrid2D<int> level;
    level.AddRoom(0, {false, {square}});
    level.AddRoom(1, {false, {square}});
    level.AddConnection(0, 1);

    GraphBasedGeneratorGrid2D<int> generator(level);
    generator.InjectRandomGenerator(42);
    GeneratorRun run;
    auto layout = generator.GenerateLayout(run);
    return layout && layout.GetRoom(0).Doors.size() == 1 ? 0 : 1;
}
```

For frame scheduling, call `BeginGeneration()` once, then `Step(16, std::chrono::milliseconds(2))` until `Done`. The final step contains `Layout` and `Run`. Use `CancelGeneration()` to discard a paused search.

The port follows [Edgar-DotNet dev at 45e4b299](https://github.com/OndrejNepozitek/Edgar-DotNet/tree/45e4b299d560b17d69a020c4fb4ed028c2ecd2c2). It retains the main generator, level, room, door, configuration space, geometry and graph APIs. C++ uses value types, templates, `std::optional` and callbacks. Search results are reproducible with a fixed seed and an iteration budget in the same build. Layouts can differ from the .NET implementation. File I/O, rendering and serialization are outside the port.

## License

[MIT](LICENSE) · Original algorithm by [Ondřej Nepožitek](https://github.com/OndrejNepozitek) · C++ port and Defold extension by [RickyYCheng](https://github.com/RickyYCheng).
