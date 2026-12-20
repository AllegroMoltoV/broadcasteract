-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local capture = assert(loadfile(script_path() .. "capture.lua"))(o, script_path())
local run, ticks, stopping = 0, 0, false

local flag = capture.flag

local function mark(name)
    assert(io.open(script_path() .. name, "w")):close()
end

-- Shift the same scene item as a broadcaster would. Moving it off canvas
-- yields a transparent frame while the input source remains active.
local offsets = {left = 0, clear = 1280, catch = 27, reverse = -273}
local current = "left"
local function position(name)
    if name == current then return end
    local scene = o.obs_get_source_by_name("Motion")
    local item = o.obs_scene_find_source(o.obs_scene_from_source(scene), "Player")
    local pos = o.vec2()
    pos.x = offsets[name]
    o.obs_sceneitem_set_pos(item, pos)
    o.obs_source_release(scene)
    current = name
    print("ACT installed input " .. name)
end

local function step(game, props, state)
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
        if not stopping then capture.take() end
    elseif stopping and state == "Stopped" then
        return true
    end
end

function script_load(settings) capture.start(step, 300) end
function script_unload() capture.unload() end
