-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local started, moved, stopping = false, false, false
local function move_requested()
    local f = io.open(script_path() .. "aim", "r")
    if not f then return false end
    f:close()
    return true
end
local function tick()
    local game = o.obs_get_source_by_name("Game")
    if not game then return end
    local props = o.obs_source_properties(game)
    local state = o.obs_property_description(o.obs_properties_get(props, "status"))
    if not started and state == "Ready" then
        print("ACT installed ready")
        o.obs_property_button_clicked(o.obs_properties_get(props, "start"), game)
        started = true
    elseif state == "Running" and not stopping then
        local flag = io.open(script_path() .. "stop", "r")
        if flag then
            flag:close()
            o.obs_property_button_clicked(o.obs_properties_get(props, "stop"), game)
            stopping = true
        else
            if not moved and move_requested() then
                local player = o.obs_get_source_by_name("Player")
                local settings = o.obs_data_create()
                o.obs_data_set_string(settings, "file", script_path() .. "right.png")
                o.obs_source_update(player, settings)
                o.obs_data_release(settings)
                o.obs_source_release(player)
                moved = true
                print("ACT installed moved")
            end
            o.obs_frontend_take_screenshot()
        end
    elseif stopping and state == "Stopped" then
        print("ACT installed stopped")
        o.timer_remove(tick)
    end
    o.obs_properties_destroy(props)
    o.obs_source_release(game)
end

function script_load(settings) o.timer_add(tick, 300) end
function script_unload() o.timer_remove(tick) end
