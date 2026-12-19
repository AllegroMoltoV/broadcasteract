-- SPDX-License-Identifier: GPL-2.0-or-later
local o = obslua
local capture = assert(loadfile(script_path() .. "capture.lua"))(o, script_path())
local video, toneAt, scale, compareAt
local run, started, pulse = 0, nil, nil
local before, moved, after, stopping

local function log(action)
    local t = started and (o.os_gettime_ns() - started) / 1e9 or 0
    print(string.format("ACT local run=%d %s t=%.3f", run, action, t))
end

local function position(x)
    local scene = o.obs_get_source_by_name("Motion")
    local item = o.obs_scene_find_source(o.obs_scene_from_source(scene), "Player")
    local pos = o.vec2()
    pos.x, pos.y = x, 0
    o.obs_sceneitem_set_pos(item, pos)
    o.obs_source_release(scene)
end

local function mute(value)
    local tone = o.obs_get_source_by_name("Tone")
    o.obs_source_set_muted(tone, value)
    o.obs_source_release(tone)
    log(value and "mute" or "unmute")
end

local function start(game, props)
    run = run + 1
    started, pulse = nil, nil
    before, moved, after, stopping = false, false, false, false
    if video then position(0) end
    log("start")
    o.obs_property_button_clicked(o.obs_properties_get(props, "start"), game)
end

local function finish()
    assert(io.open(script_path() .. "stop", "w")):close()
    return true
end

local function step(game, props, state)
    if run == 0 and state == "Ready" then
        local stage = o.obs_get_source_by_name("Stage")
        local item = o.obs_scene_find_source(o.obs_scene_from_source(stage), "Game")
        local size = o.vec2()
        size.x, size.y = scale, scale
        o.obs_sceneitem_set_scale(item, size)
        o.obs_source_release(stage)
        start(game, props)
    elseif run > 0 and state == "Running" and not stopping then
        local now = o.os_gettime_ns()
        started = started or now
        local t = (now - started) / 1e9
        if toneAt >= 0 and not pulse and t >= toneAt then
            mute(false)
            pulse = t
        elseif pulse and pulse >= 0 and t - pulse >= 1 then
            mute(true)
            pulse = -1
        end
        -- Allow the first overlay to appear before sampling the left position.
        if t < 0.5 then return end
        if not before then
            before = capture.take()
            if before then log("before") end
        elseif not moved and t >= 1 and not capture.pending() then
            if video then position(640) end
            log(video and "move" or "wait")
            moved = t
        elseif moved and not after and t >= moved + 0.5 and t >= compareAt + 0.5 then
            after = capture.take()
            if after then log("after") end
        elseif after and not capture.pending() and (toneAt < 0 or pulse == -1) then
            stopping = true
            log("stop")
            o.obs_property_button_clicked(o.obs_properties_get(props, "stop"), game)
        end
    elseif state == "Stopped" and run > 0 and not capture.pending() then
        if pulse and pulse >= 0 then mute(true) end
        if not stopping then log("natural-end") end
        if run == 2 then return finish() end
        start(game, props)
    elseif state ~= "Ready" and state ~= "Running" and state ~= "Loading" and state ~= "Stopped" then
        log("error " .. state)
        return finish()
    end
end

function script_load(settings)
    video = o.obs_data_get_bool(settings, "video")
    toneAt = o.obs_data_get_double(settings, "toneAt")
    compareAt = o.obs_data_get_double(settings, "compareAt")
    scale = o.obs_data_get_double(settings, "scale")
    capture.start(step, 50)
end

function script_unload() capture.unload() end
