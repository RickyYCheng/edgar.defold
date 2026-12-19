<img src="icon.svg" width="112" align="right" alt="用走廊相连的三颗骰子">

# Edgar for Defold

把房间、连接关系和可选的固定位置交给 Edgar，它会在整数网格上安排房间与走廊，返回每个房间的轮廓、位置、变换和成对的门。

[English](README.md) · [Lua 字段和返回值](docs/lua.md) · [构建、测试与内存检查](docs/testing.md) · [Portal 发布说明](portal/README.md)

## 安装

在 Defold 中打开 `game.project → Project → Dependencies`，添加下面的地址，然后执行 **Project → Fetch Libraries**。

```text
https://github.com/RickyYCheng/edgar.defold/archive/refs/heads/main.zip
```

该链接跟踪 `main`。正式项目建议固定到某个提交或[版本标签](https://github.com/RickyYCheng/edgar.defold/tags)。本地使用也可以直接把完整的 `edgar/` 目录复制到自己项目的 `game.project` 旁边。

Defold 会根据 [ext.manifest](edgar/ext.manifest) 编译原生扩展，自动注册全局变量 `edgar`。在 Bob 1.14.2 上验证过运行流程。针对 Defold 1.14.1 补充的旧版注册入口仍待编译验证。游戏工程无需运行 CMake。

想运行示例时，打开完整仓库的 `game.project`，在编辑器内构建。[示例脚本](main/main.script) 每帧推进一次搜索，生成四个首尾相连的房间，在控制台打印结果后自动退出。依赖 ZIP 里只保留库所需文件。

## 从三个房间开始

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

`layout.rooms` 和输入顺序相同，`layout.by_id` 按原 ID 索引同一个房间表。`room.outline` 和 `door.door_line` 已经应用旋转或镜像，仍然使用房间局部坐标。加一次 `room.position` 即为世界网格坐标。将网格坐标换算成像素、铺瓦片和创建游戏对象由游戏负责。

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

`edgar/include/core`、`edgar/src/core` 存放 C++17 算法和公共头文件。`edgar/include/bind`、`edgar/src/bind` 存放 Lua 接口及 Defold 注册。包含 `<core/edgar.h>` 并链接 CMake 目标 `edgar` 即可独立使用，完整示例见 [C++ 快速开始](README.md#cpp-core)。

核心保留了 `LevelDescriptionGrid2D`、`RoomTemplateGrid2D`、`GraphBasedGeneratorGrid2D` 等主要类型和 `AddRoom`、`AddConnection`、`InjectRandomGenerator`、`GenerateLayout` 等调用。C++ 侧还可直接调用 `BeginGeneration()`、`Step(16, std::chrono::milliseconds(2))` 和 `CancelGeneration()`。

基于 [Edgar-DotNet 的 dev 分支 45e4b299](https://github.com/OndrejNepozitek/Edgar-DotNet/tree/45e4b299d560b17d69a020c4fb4ed028c2ecd2c2)，覆盖网格几何、图、门、配置空间和布局搜索。使用 C++ 值类型、模板和回调，省略了文件读写、序列化和绘制。固定种子和迭代限制适合在同一构建内复现布局。与 .NET 版之间可能选出不同的有效布局。

## 许可

[MIT](LICENSE) · 原作者 [Ondřej Nepožitek](https://github.com/OndrejNepozitek) · C++ 移植与 Defold 扩展 [RickyYCheng](https://github.com/RickyYCheng)
