-- SPDX-License-Identifier: MIT
-- All yields happen in Lua, after the native call has returned.
local M = {}

---Create a task. Resume once per frame. Each resume returns
---ok, layout, error, run. While searching, layout and error are nil.
---Pass true to coroutine.resume(task, true) to cancel.
---@param level Edgar.Level
---@param options? Edgar.Options
---@param iterations? integer Maximum iterations per resume, default 64.
---@param milliseconds? integer Soft time budget per resume, default 0 (unlimited).
---@return thread? task
---@return string? error
function M.generate(level, options, iterations, milliseconds)
    local generator, err = edgar.new_generator(level, options)
    if not generator then return nil, err end
    local started, reason = generator:begin_generation()
    if not started then return nil, reason end

    return coroutine.create(function(cancel)
        local progress
        while not cancel do
            local layout, message, run = generator:step(iterations, milliseconds)
            if layout or message then return layout, message, run end
            progress = run
            cancel = coroutine.yield(nil, nil, run)
        end
        generator:cancel_generation()
        return nil, "cancelled", {
            status = "cancelled",
            iterations = progress and progress.iterations or 0,
            restarts = progress and progress.restarts or 0,
            time_ms = progress and progress.time_ms or 0
        }
    end)
end

return M
