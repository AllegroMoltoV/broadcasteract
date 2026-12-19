-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local run, moved, stopping = 0, false, false
local function flag(name)
    local f = io.open(script_path() .. name, "r")
    if not f then return false end
    f:close()
    return true
end
local function position(file)
    local player = o.obs_get_source_by_name("Player")
    local settings = o.obs_data_create()
    o.obs_data_set_string(settings, "file", script_path() .. file)
    o.obs_source_update(player, settings)
    o.obs_data_release(settings)
    o.obs_source_release(player)
end
local function tick()
    local game = o.obs_get_source_by_name("Game")
    if not game then return end
    local props = o.obs_source_properties(game)
    local state = o.obs_property_description(o.obs_properties_get(props, "status"))
    if (run == 0 and state == "Ready") or (run == 1 and stopping and state == "Stopped") then
        if run == 1 then position("left.png") end
        run, moved, stopping = run + 1, false, false
        o.obs_property_button_clicked(o.obs_properties_get(props, "start"), game)
        print("ACT installed start " .. run)
    elseif state == "Running" and not stopping then
        if run == 2 and not flag("restarted") then
            assert(io.open(script_path() .. "restarted", "w")):close()
        end
        if flag(run == 1 and "first-stop" or "stop") then
            o.obs_property_button_clicked(o.obs_properties_get(props, "stop"), game)
            stopping = true
        else
            if not moved and flag("aim" .. run) then
                position("right.png")
                moved = true
                print("ACT installed moved " .. run)
            end
            o.obs_frontend_take_screenshot()
        end
    elseif run == 2 and stopping and state == "Stopped" then
        print("ACT installed stopped")
        o.timer_remove(tick)
    end
    o.obs_properties_destroy(props)
    o.obs_source_release(game)
end

function script_load(settings) o.timer_add(tick, 300) end
function script_unload() o.timer_remove(tick) end
