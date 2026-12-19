-- SPDX-License-Identifier: MIT
-- Copy this file to your game as dungeon.lua and run once for each seed.
-- local level = require "dungeon"
-- local first = assert(edgar.generate(level, { seed = 38 }))
-- local second = assert(edgar.generate(level, { seed = 73 }))
local function rectangle(w, h)
    return { width = w, height = h, door_length = 3, corner_distance = 1 }
end

local function polygon(points)
    return {
        outline = points,
        door_length = 3, corner_distance = 1,
        transformations = { "identity", "rotate90", "rotate180", "rotate270" }
    }
end

---@type Edgar.Level
local level = {
    templates = {
        entry = rectangle(10, 8),
        chamber = rectangle(11, 9),
        vault = rectangle(9, 9),
        exit = rectangle(7, 6),
        cross = polygon({
            {0,3}, {0,11}, {3,11}, {3,14}, {11,14}, {11,11},
            {14,11}, {14,3}, {11,3}, {11,0}, {3,0}, {3,3}
        }),
        alcove = polygon({
            {0,0}, {0,9}, {3,9}, {3,12}, {10,12}, {10,9}, {13,9}, {13,0}
        }),
        corner = polygon({
            {0,0}, {0,14}, {8,14}, {8,8}, {14,8}, {14,0}
        }),
        arena = polygon({
            {0,2}, {0,14}, {2,14}, {2,16}, {15,16}, {15,14},
            {17,14}, {17,2}, {15,2}, {15,0}, {2,0}, {2,2}
        }),
        passage = {
            width = 6, height = 3,
            doors = {
                { from = {0,0}, to = {0,3} },
                { from = {6,0}, to = {6,3} }
            },
            transformations = { "identity", "rotate90" }
        }
    },
    minimum_room_distance = 3,
    repeat_mode_default = "allow_repeat",
    rooms = {
        { id = "Spawn", templates = { "entry" } },
        { id = "Hall", templates = { "cross" } },
        { id = "Crypt", templates = { "chamber", "corner" } },
        { id = "Forge", templates = { "corner", "alcove" } },
        { id = "Court", templates = { "alcove", "cross" } },
        { id = "Vault", templates = { "vault" } },
        { id = "Shop", templates = { "chamber" } },
        { id = "Gallery", templates = { "chamber", "alcove" } },
        { id = "Shrine", templates = { "alcove" } },
        { id = "Boss", templates = { "arena" } },
        { id = "Exit", templates = { "exit" } }
    },
    connections = {}
}

-- Split each connection into room → corridor → room.
local links = {
    { "Spawn", "Hall" },
    { "Hall", "Crypt" }, { "Hall", "Forge" },
    { "Crypt", "Court" }, { "Forge", "Court" },
    { "Crypt", "Vault" }, { "Forge", "Shop" },
    { "Court", "Gallery" }, { "Gallery", "Shrine" },
    { "Gallery", "Boss" }, { "Boss", "Exit" }
}
for i, link in ipairs(links) do
    local id = "passage_" .. i
    table.insert(level.rooms, { id = id, templates = { "passage" }, is_corridor = true })
    table.insert(level.connections, { link[1], id })
    table.insert(level.connections, { id, link[2] })
end

return level
