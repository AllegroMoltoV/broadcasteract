-- SPDX-License-Identifier: GPL-2.0-or-later
-- The fresh profile has one screenshot producer and one request in flight.
local o, dir = ...
-- OBS 33 returns a bstrdup copy. Its Lua binding converts it to a string
-- without exposing the allocation to bfree, so use the same C API directly.
local ffi = require("ffi")
ffi.cdef[[
    char *obs_frontend_get_last_screenshot(void);
    void bfree(void *ptr);
]]
local frontend = ffi.load("obs-frontend-api")
local obs = ffi.load("obs")
local capture = {}
function capture.command(game,action)
    local cd=o.calldata_create()
    o.calldata_set_string(cd,"action",action)
    local called=o.proc_handler_call(o.obs_source_get_proc_handler(game),"broadcasteract_command",cd)
    local accepted=o.calldata_bool(cd,"accepted")
    o.calldata_destroy(cd)
    assert(called,"Missing game command")
    return accepted
end

local pending, stopped = false, false
local nextShot = 0
local step

function capture.flag(name)
    local f = io.open(dir .. name, "r")
    if not f then return false end
    f:close()
    return true
end

function capture.pending()
    return pending
end

function capture.take()
    if pending or stopped or o.os_gettime_ns() < nextShot or capture.flag("shutdown") then return false end
    pending = true
    print("ACT capture requested")
    o.obs_frontend_take_screenshot()
    return true
end

local function event(e)
    if pending and e == o.OBS_FRONTEND_EVENT_SCREENSHOT_TAKEN then
        local ptr = frontend.obs_frontend_get_last_screenshot()
        assert(ptr ~= nil, "Missing screenshot path")
        local path = ffi.string(ptr)
        obs.bfree(ptr)
        print("ACT captured " .. path)
        -- OBS 33 queues deleteLater() after this event. Avoid another request
        -- in the same frame without delaying game controls or shutdown.
        nextShot = o.os_gettime_ns() + o.obs_get_frame_interval_ns()
        pending = false
        if stopped then print("ACT capture drained") end
    end
end

local function tick()
    local game = o.obs_get_source_by_name("Game")
    if not game then return end
    local props = o.obs_source_properties(game)
    local state = o.obs_property_description(o.obs_properties_get(props, "status"))
    if capture.flag("shutdown") then
        -- Bypass all game-specific actions, including automatic restarts.
        if state == "Running" then
            capture.command(game,"stop")
        end
        -- The runner can detect a failure before the next Lua callback.
        -- Only Loading and Running can still transition into active play.
        stopped = state ~= "Running" and state ~= "Loading"
        if stopped then print("ACT capture terminal " .. state) end
    else
        stopped = step(game, props, state)
    end
    o.obs_properties_destroy(props)
    o.obs_source_release(game)
    if stopped then
        o.timer_remove(tick)
        print("ACT installed stopped")
        if not pending then print("ACT capture drained") end
    end
end

function capture.start(action, interval)
    step = action
    o.obs_frontend_add_event_callback(event)
    o.timer_add(tick, interval)
end

function capture.unload()
    o.timer_remove(tick)
    o.obs_frontend_remove_event_callback(event)
end

return capture
