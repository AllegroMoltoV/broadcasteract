# SPDX-License-Identifier: GPL-2.0-or-later
"""Load and local recording comparison in fresh portable OBS copies. Windows x64.

Use a new directory directly under .tmp for each build. Reusing it pins the
original binaries and sample for additional cases. Requires Pillow and ffprobe.
Use single/stage for one/two Full HD layers at 64 commands, sprites/effects at 128,
effects2 for two sources, grouped2 for the same two sources with one shared bundle each.
Use a matching worker and DLL with the 32 MiB and 128 command limits.
Other cases are base, addons, two (two sources with addons), or local/dlc with optional full (5 unused archives) and 2 (two sources), each
suffixed with -30 or -60 for the OBS output frame rate.
"""
from pathlib import Path
from zipfile import ZipFile, ZIP_STORED
import argparse, ctypes as c, hashlib, json, os, re, shutil, subprocess, sys, time, uuid
from ctypes import wintypes as w
from io import BytesIO
from random import Random
from PIL import Image
import installed

kernel = c.WinDLL("kernel32", use_last_error=True)
kernel.CreateToolhelp32Snapshot.restype = w.HANDLE
kernel.OpenProcess.restype = w.HANDLE
kernel.CloseHandle.argtypes = [w.HANDLE]
for fn in ("Process32FirstW", "Process32NextW"):
    getattr(kernel, fn).argtypes = [w.HANDLE, c.c_void_p]
kernel.GetProcessTimes.argtypes = [w.HANDLE] + [c.c_void_p]*4
kernel.K32GetProcessMemoryInfo.argtypes = [w.HANDLE, c.c_void_p, w.DWORD]


class Entry(c.Structure):
    _fields_ = [('size',w.DWORD), ('usage',w.DWORD), ('pid',w.DWORD), ('heap',c.c_size_t),
                ('mod',w.DWORD), ('threads',w.DWORD), ('parent',w.DWORD), ('priority',w.LONG),
                ('flags',w.DWORD), ('exe',c.c_wchar*260)]


class Mem(c.Structure):
    _fields_ = [('size',w.DWORD), ('faults',w.DWORD), ('peak',c.c_size_t), ('rss',c.c_size_t),
                ('other',c.c_size_t*6), ('private',c.c_size_t)]


def workers(pid):
    h = kernel.CreateToolhelp32Snapshot(2, 0)
    assert h and h != c.c_void_p(-1).value
    result = []
    try:
        row = Entry(c.sizeof(Entry))
        ok = kernel.Process32FirstW(h, c.byref(row))
        while ok:
            if row.parent == pid and row.exe.lower() == 'broadcasteract-worker.exe':
                result.append(row.pid)
            ok = kernel.Process32NextW(h, c.byref(row))
    finally:
        kernel.CloseHandle(h)
    return sorted(result)


def metrics(pid):
    h = kernel.OpenProcess(0x410, False, pid)
    if not h:
        raise c.WinError(c.get_last_error())
    try:
        args = [c.c_ulonglong() for _ in range(4)]
        assert kernel.GetProcessTimes(h, *(c.byref(a) for a in args))
        mem = Mem(c.sizeof(Mem))
        assert kernel.K32GetProcessMemoryInfo(h, c.byref(mem), c.sizeof(mem))
        return ((args[2].value + args[3].value) / 1e7, mem.private / 1048576)
    finally:
        kernel.CloseHandle(h)


def fixture(folder, variant):
    """The same bundle alternates with the resident screen in both layouts."""
    rng = Random(7354)
    def picture(seed):
        image = Image.frombytes('RGB', (1000, 620), seed.randbytes(1860000))
        output = BytesIO()
        image.save(output, 'PNG')
        return output.getvalue()
    bg = picture(rng)
    source = folder / 'Sky-Paths.bactgame'
    with ZipFile(source) as z:
        entries = {k:z.read(k) for k in z.namelist()}
    base = json.loads(entries['manifest.json'])
    manifest = dict(gameId=base['gameId'], addonVersion=2, version='1', name='Stage', id='stage')
    bundle = dict(id='level', assets=['large.png'])
    def put(path,spec,content):
        with ZipFile(path,'w',ZIP_STORED) as z:
            z.writestr('manifest.json',json.dumps(spec))
            for k,v in content.items():
                if k!='manifest.json': z.writestr(k,v)
    if variant.startswith('dlc'):
        put(folder/'Stage.bactaddon',dict(manifest,bundles=[bundle]),{'images/large.png':bg})
    else:
        base['bundles']=[bundle]
        entries['images/large.png']=bg
    entries['main.js']="""let h,t=0;
function start(){}
function update(){
    if(t%60===0) h=assets.acquire('PACKAGE','level');
    if(t%60===30){if(!h.ready)throw Error('load');h.release();}
    dock.show([{type:'text',label:h.status}]);
    t++;
}
function render(){
    draw.image(h.ready?h.image('large.png'):'sky.png',0,0,640,360);
}
function stop(){}
""".replace('PACKAGE','stage' if variant.startswith('dlc') else 'base')
    put(source,base,entries)
    if 'full' in variant or 'small' in variant:
        for i in range(5):
            put(folder/f'Unused{i}.bactaddon',dict(manifest,id=f'unused{i}',bundles=[bundle]),
                {'images/large.png':bg if 'full' in variant else entries['images/sky.png']})


def production_scene(folder,variant):
    """Repeatedly switch the scenery while a second set still owns its textures."""
    from PIL import ImageDraw
    import wave
    grouped = variant == 'grouped2'
    layers, commands = {'grouped': (2,128), 'stage': (2,64), 'effects': (2,128), 'sprites': (1,128),
                        'single': (1,64)}[variant.removesuffix('2')]
    def picture(size, color, actor=False):
        image=Image.new('RGBA',size,color)
        draw=ImageDraw.Draw(image)
        if actor:
            draw.ellipse((170,10,342,182),fill='gold')
            draw.polygon([(256,144),(112,456),(400,456)],fill='orange')
        else:
            for x in range(0,size[0],256):
                draw.polygon([(x-100,1080),(x+90,640+x%233),(x+480,1080)],fill='#263757')
        out=BytesIO()
        image.save(out,'PNG')
        return out.getvalue()
    base=dict(name='Layers',version='1',author='Example',apiVersion=3,width=640,height=360,
              gameId='example.layers',addonVersion=2)
    with ZipFile(folder/'Sky-Paths.bactgame','w') as z:
        z.writestr('manifest.json',json.dumps(base))
        z.writestr('images/dot.png',picture((8,8),'gold'))
        tone=BytesIO()
        with wave.open(tone,'wb') as w:
            w.setparams((1,2,48000,0,'NONE',''))
            w.writeframes(bytes(3200))
        z.writestr('audio/tick.wav',tone.getvalue())
        z.writestr('main.js',"""
let bg,actor,t=0;
function start(){}
function update(){
    t++;
    if(t%60===1){bg=assets.acquire('pack','scenery');actor=assets.acquire('pack','ACTOR_BUNDLE')}
    if(t%60===31){if(!bg.ready||!actor.ready)throw Error('late');bg.release()}
    if(t%60===46)actor.release();
    if(t%30===0)audio.play('tick.wav');
}
function render(){
    let n=COUNT-(t%30===0?1:0);
    if(bg.ready)for(const name of bg.files.slice(0,LAYERS)){draw.image(bg.image(name),0,0,640,360);n--}
    if(actor.ready){draw.image(actor.image('actor.png'),240,140,160,160);n--}
    for(let i=0;i<4;i++)draw.text('Score '+(t+i),16,i*30,22);
    for(let i=4;i<n;i++)draw.image('dot.png',(t+37*i)%640,(i*53+t)%360,6,6);
}
function stop(){}
""" .replace('COUNT',str(commands)).replace('LAYERS',str(layers))
                   .replace('ACTOR_BUNDLE','scenery' if grouped else 'person'))
    with ZipFile(folder/'Layers.bactaddon','w') as z:
        names=[f'layer{i}.png' for i in range(layers)]
        bundles=[dict(id='scenery',assets=names),dict(id='person',assets=['actor.png'])]
        if grouped:
            bundles = [dict(id='scenery',assets=names+['actor.png'])]
        z.writestr('manifest.json',json.dumps(dict(id='pack',gameId=base['gameId'],name='Layers',
                                                  version='1',addonVersion=2,bundles=bundles)))
        for i,name in enumerate(names):
            z.writestr('images/'+name,picture((1920,1080),'#346495' if not i else '#00cccc20'))
        z.writestr('images/actor.png',picture((512,512),'#00000000',True))


def check(root, variant, fps):
    here = Path(__file__).resolve().parents[1]
    obs = root / f'{variant}-{fps}'
    if obs.exists():
        obs = root / f'{variant}-{fps}-{uuid.uuid4().hex[:6]}'
    obs.mkdir()
    count = 2 if variant == 'two' or variant.endswith('2') else 1
    with ZipFile(args.archive) as z:
        z.extractall(obs)
    assert not (obs/'config').exists() and not (obs/'plugins').exists()
    (obs/'portable_mode.txt').touch()
    plug = obs/'plugins/broadcasteract'
    shutil.copytree(here/'data', plug/'data')
    for binary in ('broadcasteract.dll', 'broadcasteract-worker.exe'):
        shutil.copyfile(root/binary, plug/binary)
    files = obs/'sample'
    files.mkdir()
    for src in (root/'artifacts').iterdir():
        if src.suffix == '.bactgame' or (variant in ('addons','two') and src.suffix == '.bactaddon'):
            shutil.copyfile(src, files/src.name)
    if variant.startswith(('dlc','local')):
        fixture(files,variant)
    if variant.removesuffix('2') in ('single','stage','sprites','effects','grouped'):
        production_scene(files,variant)
    source = files/'Sky-Paths.bactgame'
    print('R1 packages',variant, fps, [(p.name,p.stat().st_size) for p in sorted(files.iterdir())],flush=True)
    work = obs/'act-test'
    work.mkdir()
    cfg = obs/'config/obs-studio'
    installed.prepare_scene(cfg,work,source,'load-study.lua',1280,720,motion=False,direct=False,
                            tone=False,video=False,settings=dict(count=count))
    profile = cfg/'basic/profiles/Act/basic.ini'
    profile.write_text(profile.read_text().replace('[Video]',f'[Video]\nFPSCommon={fps}')+
                       'RecFormat2=mkv\nRecQuality=Stream\nStreamEncoder=x264\nPreset=veryfast\nVBitrate=2500\n')
    scene_file = cfg/'basic/scenes/Probe.json'
    scene = json.loads(scene_file.read_text())
    stage = scene['sources'][-1]
    stage['settings'] = dict(id_counter=count,items=[])
    scene['sources'] = []
    for i in range(count):
        key = str(uuid.uuid4())
        name = f'Game{i+1}'
        scene['sources'].append(dict(name=name,id='broadcasteract',uuid=key,settings=dict(package=source.as_posix())))
        stage['settings']['items'].append(dict(name=name,id=i+1,visible=True,source_uuid=key,
                                                pos=dict(x=i*640,y=0),scale=dict(x=1,y=1)))
    scene['sources'].append(stage)
    scene_file.write_text(json.dumps(scene))
    if args.loopback:
        (profile.parent/'service.json').write_text(json.dumps(dict(type='rtmp_custom',
            settings=dict(server='rtmp://127.0.0.1:19465/live',key='trial',use_auth=False))))
        (work/'loopback').touch()
        listener=subprocess.Popen(['ffmpeg','-loglevel','error','-nostdin','-listen','1','-i',
            'rtmp://127.0.0.1:19465/live/trial','-c','copy',work/'live.flv'],
            creationflags=subprocess.CREATE_NO_WINDOW)
        time.sleep(.5)
        assert listener.poll() is None
    exe = obs/'bin/64bit/obs64.exe'
    start = time.monotonic()
    p = subprocess.Popen([exe,'--portable','--multi','--disable-updater','--disable-shutdown-check'],
                         cwd=exe.parent, creationflags=subprocess.CREATE_NO_WINDOW)
    samples = {}
    try:
        while time.monotonic()-start < 45 and p.poll() is None:
            log = installed.obs_log(cfg)
            if 'R1 done' in log:
                break
            if 'Failed to call' in log or 'Broadcasteract session status=3' in log:
                raise RuntimeError('Script or plugin failure')
            for phase in ('play','record'):
                if 'R1 begin '+phase in log and 'R1 end '+phase not in log:
                    ids = [p.pid,*workers(p.pid)]
                    assert len(ids) == 1+count, ids
                    samples.setdefault(phase,[]).append((time.monotonic(),ids,[metrics(pid) for pid in ids]))
            time.sleep(.10)
        else:
            raise RuntimeError('OBS deadline or early exit')
    finally:
        if p.poll() is None:
            subprocess.run(['pwsh','-NoProfile','-Command',f'(Get-Process -Id {p.pid}).CloseMainWindow()'],timeout=15)
            p.wait(timeout=20)
        if args.loopback:
            try:
                listener.wait(timeout=8)
            except subprocess.TimeoutExpired:
                listener.terminate()
                listener.wait()
        log = installed.obs_log(cfg)
        print('\n'.join(line for line in log.splitlines() if re.search(
            'R1 |Broadcasteract |recording|Recording|fps:|[Ff]ailed|[Ee]rror|frames|Number of memory leaks|[Ss]kipped|encoder:|x264|services.json',line)),flush=True)
    assert p.returncode == 0
    assert re.search(r'fps:\s*'+str(fps)+r'/1',log)
    assert ('Streaming Start' in log)==args.loopback and 'ignored addon' not in log
    assert len(re.findall(r'Broadcasteract session status=0 updates=[1-9]\d*',log)) == count
    outputs = list((work/'frames').glob('*.mkv'))
    assert len(outputs)==1
    out = subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-count_frames',
        '-show_entries','stream=codec_name,width,height,nb_read_frames','-of','json',outputs[0]],text=True)
    stream = json.loads(out)['streams'][0]
    assert stream['codec_name']=='h264' and int(stream['nb_read_frames']) >= fps*3
    print('R1 recorded',stream)
    if variant.startswith(('local','dlc')):
        assert log.count('decoded=3 bytes=57608') >= count
        assert log.count('bytes=2537608') >= 3*count
        assert log.count('bytes=57608 ') >= 3*count
    if variant.removesuffix('2') in ('single','stage','sprites','effects','grouped'):
        actor = 3456 + 512*512*4
        peak = actor + (1 if variant in ('single','sprites') else 2)*1920*1080*4
        for used in ((3456, peak) if variant == 'grouped2' else (3456, actor, peak)):
            assert log.count(f'bytes={used} ') >= count*3, (variant, used)
    for phase in ('play','record'):
        data = samples[phase]
        assert len(data)>=15 and data[-1][0]-data[0][0]>2.4
        assert len({tuple(row[1]) for row in data})==1
        cpu = sum(a[0]-b[0] for a,b in zip(data[-1][2],data[0][2]))*100/(data[-1][0]-data[0][0])/os.cpu_count()
        mib = [sum(m[1] for m in row[2]) for row in data]
        print(f'R1 metrics {variant} {fps} {phase} {cpu:.3f} {sum(mib)/len(mib):.2f} {len(data)} peak={max(mib):.2f}',flush=True)


    if args.loopback:
        from compare_outputs import compare
        compare(work/'live.flv',outputs[0])


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf8')
    parser = argparse.ArgumentParser()
    parser.add_argument('root',type=Path)
    parser.add_argument('archive',type=Path)
    parser.add_argument('build',type=Path)
    parser.add_argument('cases',nargs='+')
    parser.add_argument('--loopback',action='store_true')
    args = parser.parse_args()
    root = args.root.resolve()
    assert root.parent==installed.ROOT/'.tmp'
    assert 'BROADCASTERACT_PROBE:BOOL=OFF' in (args.build.parent/'CMakeCache.txt').read_text(encoding='utf8')
    if not root.exists():
        root.mkdir()
        subprocess.run([sys.executable,installed.ROOT/'samples/extension/build.py',root/'artifacts'],check=True)
        for binary in ('broadcasteract.dll','broadcasteract-worker.exe'):
            shutil.copyfile(args.build/binary,root/binary)
    for binary in ('broadcasteract.dll','broadcasteract-worker.exe'):
        if (root/binary).read_bytes() != (args.build/binary).read_bytes():
            raise ValueError('Build changed. Use a fresh test directory.')
    print('R1 logical CPUs',os.cpu_count())
    for binary in ('broadcasteract.dll','broadcasteract-worker.exe'):
        print(binary,hashlib.sha256((root/binary).read_bytes()).hexdigest())
    differences=[]
    for item in args.cases:
        variant,fps = item.split('-')
        assert variant in ('grouped2','stage','effects','effects2','sprites','single','base','addons','two','local','local2','dlc','dlc2','localfull','localfull2','dlcfull','dlcfull2','localsmall','dlcsmall') and fps in ('30','60')
        try:
            check(root,variant,int(fps))
        except ValueError as error:
            print("R1 comparison failed",item,error,flush=True)
            differences.append(item)
    if differences:
        raise RuntimeError(differences)
