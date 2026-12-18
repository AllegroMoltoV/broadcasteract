-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local run, started, lastShot, moving, loud = 0, nil, 0, nil, false

local function tone(on)
    if loud == on then return end
    local source = o.obs_get_source_by_name("Tone")
    o.obs_source_set_muted(source, not on)
    o.obs_source_release(source)
    loud = on
    print("ACT installed voice " .. tostring(on))
end

local function steer(offset)
    if moving == offset then return end
    local scene = o.obs_get_source_by_name("Motion")
    local item = o.obs_scene_find_source(o.obs_scene_from_source(scene), "Player")
    local pos, scale = o.vec2(), o.vec2()
    pos.x, pos.y = 240 + offset, 90
    scale.x, scale.y = 0.75, 0.75
    o.obs_sceneitem_set_scale(item, scale)
    o.obs_sceneitem_set_pos(item, pos)
    o.obs_source_release(scene)
    moving = offset
    print("ACT installed steer " .. offset)
end

local function tick()
    local game = o.obs_get_source_by_name("Game")
    if not game then return end
    local props = o.obs_source_properties(game)
    local state = o.obs_property_description(o.obs_properties_get(props, "status"))
    if (run == 0 or run == 2) and (state == "Ready" or state == "Stopped") then
        steer(0)
        run = run + 1
        started = nil
        o.obs_property_button_clicked(o.obs_properties_get(props, "start"), game)
        print("ACT installed start " .. run)
    elseif run == 1 and started and state == "Stopped" then
        tone(false)
        local scene = o.obs_get_source_by_name("Motion")
        local settings = o.obs_data_create()
        o.obs_data_set_string(settings, "input", o.obs_source_get_uuid(scene))
        o.obs_source_update(game, settings)
        o.obs_data_release(settings)
        o.obs_source_release(scene)
        run = 2
    elseif state == "Running" and (run == 1 or run == 3) then
        local now = o.os_gettime_ns() / 1e9
        started = started or now
        -- Seconds since the calibration pulse. Quiet first, then attack at
        -- the opening formation and deliberately spin into the first wall.
        local t = now - started - 2.4
        tone((t >= 0 and t < 0.55) or (t >= 2.83 and t < 3.2)
             or (run == 1 and t >= 5.85 and t < 6.3))
        if run == 3 then
            if t >= 13.9 then steer(220)
            elseif t >= 10.8 then steer(-220)
            elseif t >= 7.4 then steer(220)
            elseif t >= 5 then steer(-220) end
        end
        if now - lastShot >= 0.19 then
            o.obs_frontend_take_screenshot()
            lastShot = now
        end
        if t >= 17 then
            o.obs_property_button_clicked(o.obs_properties_get(props, "stop"), game)
            run = 4
        end
    elseif run >= 3 and state == "Stopped" then
        tone(false)
        assert(io.open(script_path() .. "stop", "w")):close()
        print("ACT installed stopped")
        o.timer_remove(tick)
    end
    o.obs_properties_destroy(props)
    o.obs_source_release(game)
end

function script_load(settings) o.timer_add(tick, 50) end
function script_unload() o.timer_remove(tick) end
