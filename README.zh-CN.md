<p align="center">
  <img src="portal/thumbnail.png" alt="edgar.defold · 地牢生成器" width="600">
</p>

# edgar.defold

edgar.defold 根据房间和连接关系生成**适用于 2D 和 3D 游戏的地牢平面图**。它在同一平面上用整数坐标安排房间与走廊，返回每个房间的轮廓、位置、变换和成对的门。如何把这张平面图变成游戏场景，由你决定。

[English](README.md) · [Lua 字段和返回值](docs/lua.md) · [构建、测试与内存检查](docs/testing.md) · [Portal 发布说明](portal/README.md)

<p align="center">
  <img src="docs/dungeon-38.svg" width="400" alt="种子 38，出生点在右上，首领房在左下。">
  <img src="docs/dungeon-73.svg" width="400" alt="种子 73，出生点在左下，首领房在右下。">
</p>

两张图使用[同一组 11 个房间和 11 条走廊](docs/dungeon.lua)，随机种子分别为 `38` 和 `73`。房间的位置变了，从 **Hall** 到 **Court** 仍有两条路，一条经过 **Crypt**，另一条经过 **Forge**。

## 安装

在 Defold 中打开 `game.project → Project → Dependencies`，添加下面的地址，然后执行 **Project → Fetch Libraries**。

```text
https://github.com/RickyYCheng/edgar.defold/archive/refs/heads/main.zip
```

该链接跟踪 `main`。正式项目建议固定到某个提交或[版本标签](https://github.com/RickyYCheng/edgar.defold/tags)。本地使用也可以直接把完整的 `edgar/` 目录复制到自己项目的 `game.project` 旁边。

Defold 会根据 [ext.manifest](edgar/ext.manifest) 编译原生扩展，自动注册全局变量 `edgar`。在 Bob 1.14.2 上验证过运行流程。针对 Defold 1.14.1 补充的旧版注册入口仍待编译验证。游戏工程无需运行 CMake。

想运行示例时，打开完整仓库的 `game.project`，在编辑器内构建。[示例脚本](main/main.script) 每帧推进一次搜索，生成四个首尾相连的房间，在控制台打印结果后自动退出。依赖 ZIP 里只保留库所需文件。

## 从三个房间开始

走廊是一种标记为 `is_corridor = true` 的房间，必须恰好连接两个普通房间。下例中，`bridge` 连接 `spawn` 和 `exit`。它使用的 `hall` 模板两端各有一扇门，可以横放，也可以旋转 90° 竖放。

```lua
---@type Edgar.Level
local level = {
    templates = {
        room = { width = 6, height = 6, corner_distance = 1 },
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
        { id = "start", templates = { "room" } },
        { id = "path", templates = { "hall" }, is_corridor = true },
        { id = "exit", templates = { "room" } }
    },
    connections = { { "start", "path" }, { "path", "exit" } },
    constraints = { { room = "start", template = "room", position = {0, 0} } }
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

`layout.rooms` 和输入顺序相同，`layout.by_id` 按原 ID 索引同一个房间表。

## 在 2D 和 3D 场景中使用同一张平面图

`room.outline` 和 `door.door_line` 中的点已经应用旋转或镜像，仍然使用房间局部坐标。加一次 `room.position`，就得到它们在整张平面图上的网格坐标。

- **在 2D 场景中**，可以在房间轮廓内铺瓦片，把网格坐标乘以每格的像素尺寸就能定位精灵。
- **在 3D 场景中**，可以将同一组坐标映射到地面，沿房间轮廓搭建墙体，在门所在的线段留出开口。模型、墙高、地面起伏和楼层之间的连接由游戏处理。

例如，在 Y 轴朝上的场景里，可以把网格 X 映射到世界 X，网格 Y 映射到世界 −Z。下面沿用上例的出口房间，每格对应 2 个世界单位，地面高度为 0。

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

对门的另一端 `opening.to` 和房间轮廓上的各个顶点做同样的转换即可。edgar.defold 在平面上检查房间重叠和间距，三维场景中的碰撞由游戏处理。

## 用协程分帧

下面沿用上面的 `level`，实际接入时保留关卡定义，删掉同步生成的几行即可。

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

每次恢复最多推进 16 次搜索迭代，并在安全暂停点检查 2 毫秒预算。先到的限制生效。生成在调用线程执行，单次几何计算可能超过预算。创建生成器和把最终布局转换为 Lua 表仍是同步操作。帧间等待不计入搜索耗时。

也可以调用 `edgar.new_generator(level, options)` 得到可复用的生成器。`:begin_generation(seed)` 启动后，每帧调用 `:step(iterations, milliseconds)`。进行中返回 `nil, nil, run`，且 `run.status == "running"`。用 `:is_generating()` 检查状态，或调用 `:cancel_generation()` 取消。完成或取消后可再次启动，也可直接调用 `:generate_layout(seed)`。

## Lua 补全

- Defold 编辑器读取 [edgar.script_api](edgar/edgar.script_api)，提供函数和参数说明。
- [edgar_types.lua](edgar/edgar_types.lua) 提供 LuaLS 类型声明。在关卡变量前写 `---@type Edgar.Level`，即可查看嵌套模板、房间和门字段。需要单独定义模板时可标注 `---@type Edgar.Template`。声明文件无需 `require`。
- 代码编辑器需要能索引扩展目录。外部编辑器看不到 Defold 依赖时，将已解压的 `edgar/` 目录加入其 LuaLS 工作区库路径。

## 独立 C++ 核心

公共头文件放在 `edgar/include/edgar`，算法实现放在 `edgar/src/core`，Lua 绑定和 Defold 注册放在 `edgar/src/bind`。包含 `<edgar/edgar.h>` 并链接 CMake 目标 `edgar` 即可独立使用，完整示例见 [C++ 快速开始](README.md#cpp-core)。旧版 C++ 项目请将 `<core/...>` 改为 `<edgar/...>`。Lua 调用方式不变。

核心保留了 `LevelDescriptionGrid2D`、`RoomTemplateGrid2D`、`GraphBasedGeneratorGrid2D` 等主要类型和 `AddRoom`、`AddConnection`、`InjectRandomGenerator`、`GenerateLayout` 等调用。C++ 侧还可直接调用 `BeginGeneration()`、`Step(16, std::chrono::milliseconds(2))` 和 `CancelGeneration()`。

基于 [Edgar-DotNet 的 dev 分支 45e4b299](https://github.com/OndrejNepozitek/Edgar-DotNet/tree/45e4b299d560b17d69a020c4fb4ed028c2ecd2c2)，覆盖网格几何、图、门、配置空间和布局搜索。使用 C++ 值类型、模板和回调，省略了文件读写、序列化和绘制。固定种子和迭代限制适合在同一构建内复现布局。与 .NET 版之间可能选出不同的有效布局。

## 许可

[MIT](LICENSE) · 原作者 [Ondřej Nepožitek](https://github.com/OndrejNepozitek) · C++ 移植与 Defold 扩展 [RickyYCheng](https://github.com/RickyYCheng)
