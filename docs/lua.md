# Lua API

[Getting started](../README.md) · [中文说明](../README.zh-CN.md) · [LuaLS declarations](../edgar/edgar_types.lua) · [Executable examples](../tests/binding.lua)

Defold loads `edgar` as a global module. The binding reads ordinary Lua tables. Arrays must have consecutive integer keys starting at 1. IDs may be nonempty strings or signed 32-bit integers. `1` and `"1"` identify different rooms. Coordinates are signed 32-bit integers. Intermediate translations and dimensions must fit the same range.

## Entry points

| Call | Result |
| --- | --- |
| `edgar.generate(level, options)` | Run one search and return `layout, error, run`. |
| `edgar.new_generator(level, options)` | Copy the level and options, cache geometry and return `generator, error`. |
| `edgar.get_doors(template)` | Return `ranges, error` for a template in its original coordinates. |
| `edgar.get_configuration_space(moving, fixed, options)` | Return `lines, error` with valid translations of the moving template relative to the fixed template. |

Options are optional. To query a configuration space, pass an optional `corridor` template and `direction`. Direction can be `"undirected"`, `"from_fixed_to_moving"` or `"from_moving_to_fixed"`. The query uses the supplied outlines directly. The generator enumerates allowed transformations during a search.

```lua
local room = { width = 4, height = 5, corner_distance = 1 }
local ranges = assert(edgar.get_doors(room))
local positions = assert(edgar.get_configuration_space(room, room))
for _, line in ipairs(positions) do
    print(line.from.x, line.from.y, line.to.x, line.to.y)
end
```

A range describes possible door **start** points along the clockwise boundary. `length` gives the opening width. A single possible start can still describe a wide opening. Configuration lines include both endpoints. An empty list means that no translations match.

## Level

| Field | Meaning |
| --- | --- |
| `templates` | Table indexed by template name. |
| `rooms` | Array of `{ id = ..., templates = { "name", ... }, is_corridor = false }`. Each room needs at least one template. |
| `connections` | Array of `{ from_id, to_id }`. The graph must be connected. Avoid loops, duplicate links and parallel connections through corridors. |
| `constraints` | Array of `{ room = id, template = "name", transformation = "identity", position = {x, y} }`. Omit `position` to fix only a template and transform. The transform must be allowed. |
| `minimum_room_distance` | Minimum separation between ordinary rooms that have no direct connection. Default 0. |
| `repeat_mode_default` | Default template reuse rule, initially `"no_repeat"`. |
| `repeat_mode_override` | Optional level-wide rule taking precedence over other repeat settings. |
| `clusters` | Lists of IDs for recursive decomposition. Cover each room once. |
| `name` | Optional label. |

A corridor must have exactly two ordinary neighbors. Use edges in the order `start → corridor → end` for directed doors. Constraining a corridor's template requires fixed positions and templates at both ends. The solver uses different openings at the two ends, including when point doors share a corner.

## Template

Use positive `width` and `height`, or an `outline` array of clockwise polygon vertices. The outline can have a nonzero origin. Supply each corner once, alternate horizontal and vertical edges, and avoid self-intersections. Accepted point formats are `{2, 3}` and `{x = 2, y = 3}`.

- **Automatic doors** use `door_length` (default 1), `corner_distance` (default 0) and an optional `socket` string. A zero-length door is a point.
- **Manual doors** use `doors` with `from` and `to` on one side of the outline. Entries can specify `socket` and `type`.
- **Door ranges** use `door_lines` with `from`, `to` and `length`. Give a `direction` when a single start point has nonzero width. Values are `"top"`, `"right"`, `"bottom"` and `"left"` along the boundary.
- Manual doors and ranges can coexist. In manual mode, put sockets on entries and omit template-level automatic door options.

Door sockets must agree, including the absence of a socket. Door types are `"undirected"` (default), `"entrance"` and `"exit"`. A directed edge leaves an exit and enters an entrance. Undirected openings work at either end.

`transformations` is an array. It defaults to `{"identity"}`. The complete set is `identity`, `rotate90`, `rotate180`, `rotate270`, `mirror_x`, `mirror_y`, `diagonal13`, `diagonal24`. Rotation is clockwise around the local origin. Mirroring across the x-axis negates y. The two diagonal mappings are `(y, x)` and `(-y, -x)`.

`repeat_mode` applies per template. Choose `"allow_repeat"`, `"no_immediate"` or `"no_repeat"`. Without strict repeat checking, the solver may relax a rule when there are no eligible templates left.

## Search options

| Field | Default | Meaning |
| --- | --- | --- |
| `seed` | Clock | Seed the generator's private random stream. Supply a fixed integer to replay a run. |
| `max_iterations` | 100000 | Total search iteration limit across all slices. |
| `max_time_ms` | Unlimited | Total active search time. Here 0 requests an immediate timeout. |
| `max_restarts` | 32 | Number of restarts allowed after the initial attempt. |
| `max_branching` | 5 | Maximum number of alternatives explored per chain. |
| `rooms_can_touch` | true | Allow unconnected ordinary rooms to meet along their boundaries when clearance permits. |
| `strict_repeat` | false | Report an error when the selected repetition rule cannot be met. |
| `repeat_mode_override` | Unset | Override template repeat settings unless the level itself overrides them. |
| `optimize_corridor_constraints` | false | Reuse known endpoint clearance during corridor placement. |
| `recursive` | false | Decompose groups specified by `level.clusters`. |
| `chains` | Automatic | Explicit list of `{ nodes = {...}, is_from_face = false }` in search order. Cover every movable room. Place corridor endpoints before the corridor or in its chain. |
| `chain_decomposition` | Automatic | Configure `max_tree_size`, `merge_small_chains`, `start_tree_with_multiple_vertices`, `prefer_small_cycles` and `tree_component_strategy` (`breadth_first` or `depth_first`). |
| `annealing` | Automatic | Configure `cycles`, `trials_per_cycle`, `max_iterations_without_success`, `max_stage_two_failures` and `handle_trees_greedily`. |

## Reusable generators and coroutines

| Method | Behavior |
| --- | --- |
| `gen:generate_layout(seed)` | Run to completion. An optional seed resets the stream before starting. |
| `gen:inject_random_generator(seed)` | Reseed an idle generator. Returns true on success. |
| `gen:begin_generation(seed)` | Begin a search, optionally reseeding it. Returns true on success. |
| `gen:step(iterations, milliseconds)` | Advance up to the given iteration budget (default 64) with a soft time slice (default 0, unlimited). Returns `layout, error, run`. |
| `gen:is_generating()` | True while a search is active. |
| `gen:cancel_generation()` | Discard the search, keeping the cache. Returns whether a search was active. |

Only one search can run per generator at a time. Use different generators for independent tasks. A completed, cancelled or failed search releases its continuation. Invalid step arguments leave the active search available for a corrected call.

The [Lua coroutine helper](../edgar/async.lua) wraps this exact interface. Call `local task, err = require("edgar.async").generate(level, options, iterations, milliseconds)`. Each `coroutine.resume(task)` returns `ok, layout, err, run`. A false `ok` reports a Lua error in the second result. Send `true` as the first resume argument to cancel a suspended task. Never resume a dead coroutine.

Time limits are cooperative. A costly geometry calculation can overrun a slice. A slice with a small time limit can also return before the iteration count changes. Idle time between frames is excluded.

## Reading results

| Result | Interpretation |
| --- | --- |
| `layout, nil, run` | Success. |
| `nil, nil, run` | Search suspended, `run.status == "running"`. |
| `nil, status, run` | Finished without a layout. Possible statuses include `no_solution`, `iteration_limit`, `time_limit` and coroutine cancellation (`cancelled`). |
| `nil, message` | Invalid input, invalid generator state or a native error. There is no run table. |

`run` contains `status`, `iterations`, `restarts` and `time_ms`. A search that exhausts its allowed alternatives can return `no_solution` without proving mathematical impossibility.

`layout.rooms` preserves input order. `layout.by_id[id]` refers to the same table as the corresponding array entry. A room contains `id`, `room_template`, `transformation`, `is_corridor`, `position`, `outline` and `doors`. Each door has `from_room`, `to_room`, `door_line`, `type` and an optional `socket`.

Each side of an edge has its own door entry. Add the owning room's position to each endpoint. The two segments coincide on the layout grid and have opposite orientations. Use the same [mapping from grid to scene coordinates](../README.md#use-the-floor-plan-in-2d-or-3d) for both rooms.
