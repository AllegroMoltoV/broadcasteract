-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local run, moved, stopping = 0, false, false
local function flag(name)
    local f = io.open(script_path() .. name, "r")
    if not f then return false end
    f:close()
    return true
end
local shift, skip = flag("shift"), flag("skip")
local function position(file)
    if shift then
        local scene = o.obs_get_source_by_name("Motion")
        local item = o.obs_scene_find_source(o.obs_scene_from_source(scene), "Player")
        local pos = o.vec2()
        pos.x = file == "right.png" and 900 or 0
        o.obs_sceneitem_set_pos(item, pos)
        o.obs_source_release(scene)
        return
    end
    local player = o.obs_get_source_by_name("Player")
    local settings = o.obs_data_create()
    o.obs_data_set_string(settings, "file", script_path() .. file)
    o.obs_source_update(player, settings)
    o.obs_data_release(settings)
    o.obs_source_release(player)
end
local following = false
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
            local moving = not moved and flag("aim" .. run)
            local start = moving and o.os_gettime_ns()
            if moving then
                position("right.png")
                moved = true
            end
            local request = (moving or following) and o.os_gettime_ns()
            local save = not (moving and skip)
            if save then o.obs_frontend_take_screenshot() end
            if moving or following then
                print(string.format("ACT installed %s %d start_ns=%.0f request_ns=%.0f save=%d",
                    moving and "moved" or "following", run, start or request, request, save and 1 or 0))
            end
            following = moving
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
