---@meta
-- LuaLS annotations for the native module. No require() and no runtime code.
-- SPDX-License-Identifier: MIT

---@alias Edgar.Id string|integer
---@alias Edgar.Transform 'identity'|'rotate90'|'rotate180'|'rotate270'|'mirror_x'|'mirror_y'|'diagonal13'|'diagonal24'
---@alias Edgar.RepeatMode 'allow_repeat'|'no_immediate'|'no_repeat'
---@alias Edgar.Direction 'top'|'right'|'bottom'|'left'|'undefined'
---@alias Edgar.DoorType 'undirected'|'entrance'|'exit'
---@alias Edgar.Status 'success'|'no_solution'|'iteration_limit'|'time_limit'|'cancelled'|'running'

---@class Edgar.Point
---@field x integer
---@field y integer

---@alias Edgar.InputPoint Edgar.Point|integer[]

---@class Edgar.Door
---@field from Edgar.InputPoint First endpoint on the template outline.
---@field to Edgar.InputPoint Second endpoint. May equal from for a point door.
---@field type? Edgar.DoorType Defaults to undirected.
---@field socket? string Both ends must use matching socket names.

---@class Edgar.DoorLine : Edgar.Door
---@field length integer Width of one opening. From and to bound the allowed start positions.
---@field direction? Edgar.Direction Required for a single start point with positive length.

---@class Edgar.Template
---@field width? integer Rectangle width. Supply width and height together, or use outline.
---@field height? integer Rectangle height.
---@field outline? Edgar.InputPoint[] Clockwise orthogonal polygon. Omit the repeated closing point.
---@field door_length? integer Automatic door width. Defaults to 1.
---@field corner_distance? integer Automatic door margin at each corner. Defaults to 0.
---@field socket? string Socket for automatic doors.
---@field doors? Edgar.Door[] Manual fixed openings. An empty array disables automatic doors.
---@field door_lines? Edgar.DoorLine[] Manual ranges of door start points.
---@field transformations? Edgar.Transform[] Defaults to identity only.
---@field repeat_mode? Edgar.RepeatMode Overrides the level default for this template.

---@class Edgar.Room
---@field id Edgar.Id Unique integer or string. 1 and "1" are distinct.
---@field templates string[] One or more keys from the level's templates table.
---@field is_corridor? boolean Corridors have exactly two non-corridor neighbors.

---@class Edgar.Constraint
---@field room Edgar.Id
---@field template string A template allowed for this room.
---@field position? Edgar.InputPoint Omit to fix just the template and transformation.
---@field transformation? Edgar.Transform Must be allowed by the template. Defaults to identity.

---@class Edgar.Level
---@field name? string
---@field templates table<string, Edgar.Template> Template definitions keyed by name.
---@field rooms Edgar.Room[] Rooms in the desired output order.
---@field connections? Edgar.Id[][] Edges as {from_id, to_id}. Order matters for directed doors.
---@field constraints? Edgar.Constraint[]
---@field minimum_room_distance? integer Gap between ordinary rooms without a direct connection.
---@field repeat_mode_default? Edgar.RepeatMode Defaults to no_repeat.
---@field repeat_mode_override? Edgar.RepeatMode Takes precedence over all template repeat modes.
---@field clusters? Edgar.Id[][] Connected groups covering the graph when using recursive generation.

---@class Edgar.Annealing
---@field cycles? integer
---@field trials_per_cycle? integer
---@field max_iterations_without_success? integer
---@field max_stage_two_failures? integer
---@field handle_trees_greedily? boolean

---@class Edgar.ChainDecomposition
---@field max_tree_size? integer
---@field merge_small_chains? boolean
---@field start_tree_with_multiple_vertices? boolean
---@field prefer_small_cycles? boolean
---@field tree_component_strategy? 'breadth_first'|'depth_first'

---@class Edgar.Chain
---@field nodes Edgar.Id[]
---@field is_from_face? boolean

---@class Edgar.Options
---@field seed? integer Reproducible 32-bit seed.
---@field max_iterations? integer Total search budget. Defaults to 100000.
---@field max_time_ms? integer Time budget in milliseconds, checked between operations.
---@field max_restarts? integer Defaults to 32.
---@field max_branching? integer Defaults to 5.
---@field rooms_can_touch? boolean Defaults to true.
---@field repeat_mode_override? Edgar.RepeatMode
---@field strict_repeat? boolean Reject unsatisfiable template repeat constraints.
---@field optimize_corridor_constraints? boolean
---@field recursive? boolean Use level.clusters.
---@field chains? Edgar.Chain[] Explicit order instead of automatic decomposition.
---@field chain_decomposition? Edgar.ChainDecomposition
---@field annealing? Edgar.Annealing

---@class Edgar.Line
---@field from Edgar.Point
---@field to Edgar.Point
---@field direction Edgar.Direction

---@class Edgar.DoorRange : Edgar.Line
---@field length integer
---@field socket? string
---@field type Edgar.DoorType

---@class Edgar.LayoutDoor
---@field from_room Edgar.Id
---@field to_room Edgar.Id
---@field door_line Edgar.Line Local opening. Add the owning room's position once.
---@field socket? string
---@field type Edgar.DoorType

---@class Edgar.LayoutRoom
---@field id Edgar.Id
---@field room_template string Key in the input templates table.
---@field position Edgar.Point Translation from transformed local coordinates to the world.
---@field transformation Edgar.Transform
---@field is_corridor boolean
---@field outline Edgar.Point[] Transformed room-local polygon.
---@field doors Edgar.LayoutDoor[]

---@class Edgar.Layout
---@field rooms Edgar.LayoutRoom[] In input order.
---@field by_id table<Edgar.Id, Edgar.LayoutRoom> References to the same room tables.

---@class Edgar.Run
---@field status Edgar.Status
---@field iterations integer
---@field restarts integer
---@field time_ms integer

---@class Edgar.SpaceOptions
---@field direction? 'from_fixed_to_moving'|'from_moving_to_fixed'|'undirected'
---@field corridor? Edgar.Template

-- The native extension provides these definitions. Even if this file is loaded
-- explicitly it cannot overwrite the real module or its methods.
if false then
    ---@class Edgar.Generator
    local generator = {}

    ---Generate again, optionally resetting the seed first.
    ---@param seed? integer
    ---@return Edgar.Layout? layout
    ---@return string? error
    ---@return Edgar.Run? run
    function generator:generate_layout(seed) end

    ---Start a cooperative search, optionally resetting the seed.
    ---@param seed? integer
    ---@return boolean? started
    ---@return string? error
    function generator:begin_generation(seed) end

    ---Advance within the iteration and time budget. While running, layout and error are nil.
    ---@param iterations? integer Positive, default 64.
    ---@param milliseconds? integer Soft time budget. Zero means unlimited.
    ---@return Edgar.Layout? layout
    ---@return string? error
    ---@return Edgar.Run? run
    function generator:step(iterations, milliseconds) end

    ---@return boolean running
    function generator:is_generating() end

    ---Release a suspended search immediately, retaining cached geometry.
    ---@return boolean was_running
    function generator:cancel_generation() end

    ---@param seed integer
    ---@return boolean? success
    ---@return string? error
    function generator:inject_random_generator(seed) end

    ---@class Edgar.Module
    edgar = {}

    ---Generate once from a level description.
    ---@param level Edgar.Level
    ---@param options? Edgar.Options
    ---@return Edgar.Layout? layout
    ---@return string? error
    ---@return Edgar.Run? run
    function edgar.generate(level, options) end

    ---Reuse precomputed geometry and a private random stream.
    ---@param level Edgar.Level
    ---@param options? Edgar.Options
    ---@return Edgar.Generator? generator
    ---@return string? error
    function edgar.new_generator(level, options) end

    ---@param template Edgar.Template
    ---@return Edgar.DoorRange[]? ranges
    ---@return string? error
    function edgar.get_doors(template) end

    ---@param moving Edgar.Template
    ---@param fixed Edgar.Template
    ---@param options? Edgar.SpaceOptions
    ---@return Edgar.Line[]? lines
    ---@return string? error
    function edgar.get_configuration_space(moving, fixed, options) end
end
