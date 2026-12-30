# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise resource limits and simultaneous worker instances in an isolated directory."""
import concurrent.futures, subprocess, sys, tempfile, time
from pathlib import Path

build = Path(sys.argv[1]).resolve()

# Exercise the local reader without OBS or the game's JavaScript.
import runpy, uuid
reader = runpy.run_path(str(Path(__file__).resolve().parents[1]/'tools/resources.py'))
now = reader['k'].GetTickCount64()
def snapshot(state, age, generation):
    values = [64, 30000000, 33554432, 120, 7, 1, 128]
    raw = reader['ROW'].pack(2, str(uuid.uuid4()).encode(), state, 3, now-age, 42,
                             *values, *values, 2, 7, 1, 8, generation, now)
    return reader['decode'](1,raw,10000)
current = snapshot(2,0,3)
assert current['current']['commands']==128 and current['voices']['total']==8
assert snapshot(2,0,2)['voices'] is None
stale = snapshot(2,11000,3)
assert stale['state']=='stale' and stale['current'] is None and stale['voices']['total']==8
stopped = snapshot(0,0,3)
assert stopped['current'] is None and stopped['voices'] is None and stopped['voicePeak']==8

with tempfile.TemporaryDirectory(dir=build) as tmp:
    root = Path(tmp)
    subprocess.run([sys.executable, 'tests/media.py', tmp], check=True)
    def run(case, valid=True):
        start = time.perf_counter()
        result = subprocess.run([build/'worker-test.exe', build/'broadcasteract-worker.exe',
                                 root/(case+'.bactgame'), '1'], capture_output=True, timeout=15)
        duration = round(1000*(time.perf_counter()-start), 2)
        if valid:
            assert result.returncode == 0 and b'PASS worker' in result.stdout, (case,result)
        else:
            assert result.returncode in (13,15), (case,result)
        if case in ('pixels_below','pixels'):
            height = 1023 if case == 'pixels_below' else 1024
            assert f'bank={8192*height*4} '.encode() in result.stdout, result
        if case == 'many':
            assert result.returncode == 15 and b'detail=update' in result.stdout, result
        if case == 'height':
            assert result.returncode == 13 and b'detail=png' in result.stdout, result
        print(case, duration, 'ms', result.returncode, result.stdout.decode().strip())
    for case in ('pixels_below','pixels','pcm','limit','below','exact','edge','zip8388607'):
        run(case)
    for case in ('height','width','pcm_over','aggregate','assets','voices','many','oversize','zip8388608'):
        run(case,False)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        list(pool.map(run, ['pixels','pixels']))


    import json, zipfile
    spec = dict(name='Bounds', version='1', author='Example', apiVersion=3, width=640, height=360,
                gameId='example.bounds', addonVersion=2)
    code = 'function start(){} function update(){} function render(){} function stop(){}'
    for delta in (-1, 0, 1):
        for kind in ('entry', 'expanded', 'manifest', 'catalog', 'files'):
            name = kind + str(delta)
            with tempfile.TemporaryDirectory(dir=root) as d:
                folder = Path(d)
                main = code
                manifest = json.dumps(spec)
                addons = 0
                if kind == 'entry':
                    main = code.ljust(2*1024**2 + delta)
                if kind == 'manifest':
                    manifest = manifest.ljust(65536 + delta)
                if kind in ('catalog', 'files'):
                    n = 4 if kind == 'catalog' else 32 + delta
                    addons = n - int(delta > 0)
                    for i in range(n):
                        with zipfile.ZipFile(folder/f'{i:02d}.bactaddon','w',zipfile.ZIP_DEFLATED) as z:
                            item = dict(id=f'x{i}', gameId=spec['gameId'], name='X', version='1', addonVersion=2,
                                        bundles=[dict(id='b', assets=[])])
                            raw = json.dumps(item)
                            if kind == 'catalog':
                                raw = raw.ljust(65536 if i<3 else 65536 - len(manifest) + delta)
                            z.writestr('manifest.json',raw)
                    main = code.replace('function start(){}', 'function start(){if(game.packages.length!=='+str(1+addons)+')throw Error("count");}')
                with zipfile.ZipFile(folder/(name+'.bactgame'),'w',zipfile.ZIP_DEFLATED) as z:
                    if kind == 'expanded':
                        names = [f'{i}.png' for i in range(8)]
                        manifest = json.dumps(dict(spec,bundles=[dict(id='b',assets=names)]))
                        for i, image in enumerate(names):
                            size = 2*1024**2 - (len(main)+len(manifest)-delta if i==7 else 0)
                            z.writestr('images/'+image,bytes(size))
                    z.writestr('main.js',main)
                    z.writestr('manifest.json',manifest)
                run(str(folder.relative_to(root)/name),
                    delta<=0 or kind in ('files','catalog'))
