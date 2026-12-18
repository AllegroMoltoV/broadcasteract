-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local run, ticks, stopping = 0, 0, false

local function flag(name)
    local f = io.open(script_path() .. name, "r")
    if not f then return false end
    f:close()
    return true
end

local function mark(name)
    assert(io.open(script_path() .. name, "w")):close()
end

local current = "left"
local function position(name)
    if name == current then return end
    local player = o.obs_get_source_by_name("Player")
    local settings = o.obs_data_create()
    o.obs_data_set_string(settings, "file", script_path() .. name .. ".png")
    o.obs_source_update(player, settings)
    o.obs_data_release(settings)
    o.obs_source_release(player)
    current = name
end

local function tick()
    local game = o.obs_get_source_by_name("Game")
    if not game then return end
    local props = o.obs_source_properties(game)
    local state = o.obs_property_description(o.obs_properties_get(props, "status"))
    if (run == 0 and state == "Ready") or (run == 1 and state == "Stopped" and flag("result")) then
        position("left")
        run = run + 1
        o.obs_property_button_clicked(o.obs_properties_get(props, "start"), game)
        print("ACT installed start " .. run)
    elseif state == "Running" and not stopping then
        if run == 2 then
            if not flag("restarted") then mark("restarted") end
            if flag("stop") then
                o.obs_property_button_clicked(o.obs_properties_get(props, "stop"), game)
                stopping = true
            end
        elseif flag("spill") then
            ticks = ticks + 1
            position(ticks % 2 == 1 and "reverse" or "catch")
        elseif flag("aim") then
            position("catch")
        elseif flag("restore") then
            position("left")
        elseif flag("hide") then
            position("clear")
        end
        if not stopping then o.obs_frontend_take_screenshot() end
    elseif stopping and state == "Stopped" then
        print("ACT installed stopped")
        o.timer_remove(tick)
    end
    o.obs_properties_destroy(props)
    o.obs_source_release(game)
end

function script_load(settings) o.timer_add(tick, 300) end
function script_unload() o.timer_remove(tick) end
