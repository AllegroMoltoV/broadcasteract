-- SPDX-License-Identifier: GPL-2.0-or-later
-- Only loaded into a test-specific scene containing synthetic game sources.
local o, ffi = obslua, require("ffi")
ffi.cdef[[
    uint32_t obs_get_total_frames(void);
    uint32_t obs_get_lagged_frames(void);
    uint64_t obs_get_average_frame_time_ns(void);
    double obs_get_active_fps(void);
]]
local obs = ffi.load("obs")
local count, at, request, stage, f0, l0, render, samples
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
local function games(expected, action)
    local all = true
    for i=1,count do
        local item = o.obs_get_source_by_name("Game"..i)
        if not item then return false end
        local props = o.obs_source_properties(item)
        local status = o.obs_property_description(o.obs_properties_get(props, "status"))
        if status ~= expected then all = false end
        if action then
            capture.command(item,action)
        end
        o.obs_properties_destroy(props)
        o.obs_source_release(item)
    end
    return all
end
local function interval(now, name)
    stage, at = name, now
    f0, l0 = obs.obs_get_total_frames(), obs.obs_get_lagged_frames()
    render, samples = 0, 0
    print("R1 begin "..name)
end
local function finish(now)
    render = render + tonumber(obs.obs_get_average_frame_time_ns()) / 1e6
    samples = samples + 1
    if now-at < 3 then return false end
    print(string.format("R1 end %s %.3f %d %d %.2f %.3f", stage, now-at, obs.obs_get_total_frames()-f0,
        obs.obs_get_lagged_frames()-l0, obs.obs_get_active_fps(), render/samples))
    return true
end
local flag=io.open(script_path().."loopback","r")
local loopback=flag~=nil
if flag then flag:close() end
local function measure()
    local now = o.os_gettime_ns()/1e9
    if stage == "init" and games("Ready") then
        games("Ready", "start")
        stage, request = "starting", now
    elseif stage == "starting" and games("Running") then
        print(string.format("R1 startup %.1f",(now-request)*1000))
        stage, at = "warm", now
    elseif stage == "warm" and now-at > 1.6 then
        interval(now, "play")
    elseif stage == "play" and finish(now) then
        stage = "wait-record"
        if loopback then
            local svc=o.obs_frontend_get_streaming_service()
            local cfg=o.obs_service_get_settings(svc)
            local url=o.obs_data_get_string(cfg,"server")
            o.obs_data_release(cfg)
            assert(url=="rtmp://127.0.0.1:19465/live" and o.obs_service_get_id(svc)=="rtmp_custom")
        end
        o.obs_frontend_recording_start()
        if loopback then o.obs_frontend_streaming_start() end
    elseif stage == "wait-record" and o.obs_frontend_recording_active() then
        stage, at = "recording", now
    elseif stage == "recording" and now-at > 1.6 then
        interval(now, "record")
    elseif stage == "record" and finish(now) then
        assert(o.obs_frontend_recording_active())
        if loopback then
            assert(o.obs_frontend_streaming_active())
            o.obs_frontend_streaming_stop()
        end
        o.obs_frontend_recording_stop()
        stage = "wait-stop"
    elseif stage == "wait-stop" and not o.obs_frontend_recording_active() then
        assert(games("Running", "stop"))
        stage = "stopping"
    elseif stage == "stopping" and games("Stopped") then
        stage = "done"
        o.timer_remove(measure)
        print("R1 done")
    end
end
function script_load(settings)
    count = o.obs_data_get_int(settings, "count")
    assert(count == 1 or count == 2)
    stage = "init"
    o.timer_add(measure, 20)
end
function script_unload() o.timer_remove(measure) end