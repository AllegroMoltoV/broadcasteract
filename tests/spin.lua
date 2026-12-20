-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local capture = assert(loadfile(script_path() .. "capture.lua"))(o, script_path())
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

local function step(game, props, state)
    if (run == 0 or run == 2) and (state == "Ready" or state == "Stopped") then
        steer(0)
        run = run + 1
        started = nil
        o.obs_property_button_clicked(o.obs_properties_get(props, "start"), game)
        print("ACT installed start " .. run)
    elseif run == 1 and started and state == "Stopped" then
        tone(false)
        assert(io.open(script_path() .. "natural", "w")):close()
        local scene = o.obs_get_source_by_name("Motion")
        local settings = o.obs_data_create()
        o.obs_data_set_string(settings, "input", o.obs_source_get_uuid(scene))
        o.obs_source_update(game, settings)
        o.obs_data_release(settings)
        o.obs_source_release(scene)
        run = 2
    elseif state == "Running" and (run == 1 or run == 3) then
        -- Gate each input on the game output observed by the screenshot consumer.
        local now = o.os_gettime_ns() / 1e9
        started = true
        tone((capture.flag("voice" .. run) and not capture.flag("fly" .. run))
             or (capture.flag("attack" .. run) and not capture.flag("hit" .. run)))
        if run == 3 and capture.flag("fly3") then
            if capture.flag("steer") then steer(-220) else steer(220) end
        end
        if run == 3 and capture.flag("stop") then
            o.obs_property_button_clicked(o.obs_properties_get(props, "stop"), game)
            run = 4
        elseif now - lastShot >= 0.19 and capture.take() then
            lastShot = now
        end
    elseif run >= 3 and state == "Stopped" then
        tone(false)
        if run == 4 then assert(io.open(script_path() .. "manual", "w")):close() end
        assert(io.open(script_path() .. "stop", "w")):close()
        return true
    end
end

function script_load(settings) capture.start(step, 50) end
function script_unload() capture.unload() end
