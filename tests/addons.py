# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the Windows loader, isolated worker, JS bindings and media namespace."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

build = Path(sys.argv[1]).resolve()
assets = Path(__file__).resolve().parents[1] / 'samples' / 'balance-it'
game_id = 'example.addons'


def addon(path, key, *, script=False, **override):
    manifest = dict(gameId=game_id, id=key, name='山', addonVersion=2, version='1', bundles=[dict(id='route', assets=['common.png','common.wav'], data='data/map.json',metadata=dict(type='stage',recordId=key))])
    manifest.update(override)
    with ZipFile(path, 'w', ZIP_DEFLATED) as z:
        z.write(assets / 'images' / 'mark.png', 'images/common.png')
        z.write(assets / 'audio' / 'bell.wav', 'audio/common.wav')
        z.writestr('data/map.json','{"level":7}')
        if script:
            z.writestr('main.js', 'throw Error("Unexpected script");')
        z.writestr('manifest.json', json.dumps(manifest, ensure_ascii=False))


def run(folder, expected, *, opt_in=True):
    path = folder / 'game.bactgame'
    base = dict(name="Example", version="1", author="Example", apiVersion=3, width=640, height=360)
    if opt_in:
        base.update(gameId=game_id, addonVersion=2)
    js = """
        let handles=[], tick=0, completed=false;
        function start() {
            const order=game.packages.slice(1).map(a => a.id + '@' + a.version);
            if (order.join(',') !== EXPECTED) throw Error('order');
        }
        function update() {
            if(!tick++) for(const a of game.packages.slice(1)) {
                if(a.bundles[0].metadata.recordId!==a.id) throw Error("metadata");
                const old=assets.acquire(a.id,"route");
                const keep=assets.acquire(a.id,"route");
                old.release();old.release();
                if(old.status!=="released") throw Error("release");
                handles.push(keep);
            }
            if(handles.every(h=>h.ready)) {
                for(const h of handles) {
                    if(h.data.level!==7 || h.files.length!==2) throw Error("data");
                    audio.play(h.sound("common.wav"));
                }
                completed=true;
            }
        }
        function render() {
            draw.image('common.png',0,0,16,16);
            for (const h of handles) if(h.ready) draw.image(h.image("common.png"),0,0,16,16);
        }
        function stop() { if(!completed) throw Error("unfinished"); }
    """.replace('EXPECTED', json.dumps(expected))
    with ZipFile(path, 'w') as z:
        z.writestr('manifest.json', json.dumps(base))
        z.writestr('main.js', js)
        z.write(assets / 'images' / 'mark.png', 'images/common.png')
    subprocess.run([build / 'worker-test.exe', build / 'broadcasteract-worker.exe', path, '100'],
                   check=True, timeout=30)


def sky_paths(folder):
    samples = assets.parent
    subprocess.run([sys.executable, samples / 'extension' / 'build.py', folder], check=True, timeout=30)
    if (folder / 'LICENSE').read_bytes() != (samples.parent / 'LICENSE').read_bytes():
        raise AssertionError('Sky Paths license mismatch')
    # The sample starts successfully even when both addons fail to load.
    # Instrument just the base script and keep both shipped addons byte-for-byte.
    probe = folder / 'probe.bactgame'
    with ZipFile(folder / 'Sky-Paths.bactgame') as source, ZipFile(probe, 'x', ZIP_DEFLATED) as target:
        target.comment = source.comment
        for name in source.namelist():
            data = source.read(name)
            if name == 'main.js':
                data += b"""
                    const init = start;
                    start = function () {
                        init();
                        if (routes.map(r => r.key).join(',') !== 'base,extra.marsh,extra.ridge')
                            throw Error('Sky Paths routes');
                    };
                """
            target.writestr(name, data)
    subprocess.run([build / 'worker-test.exe', build / 'broadcasteract-worker.exe', probe, '1'],
                   check=True, timeout=30)
    # A license comment may be longer than the entire compressed stage.
    for pack in folder.glob('*.bactaddon'):
        with ZipFile(pack, 'a') as z:
            z.comment = (folder / 'LICENSE').read_bytes()
    subprocess.run([build / 'worker-test.exe', build / 'broadcasteract-worker.exe', probe, '1'],
                   check=True, timeout=30)


with TemporaryDirectory(dir=build) as tmp:
    root = Path(tmp)
    sky_paths(root / 'sky-paths')
    run(root, '')
    addon(root / 'a.bactaddon', 'zone')
    addon(root / 'b.BACTADDON', 'peak')
    run(root, '', opt_in=False)
    run(root, 'peak@1,zone@1')
    (root / 'c.bactaddon').write_bytes(b'broken')
    addon(root / 'd.bactaddon', 'other', gameId='different')
    addon(root / 'e.bactaddon', 'incompatible', addonVersion=9)
    addon(root / 'f.bactaddon', 'script', script=True)
    addon(root / 'g.bactaddon', 'zone', version='2')
    addon(root / 'h.bactaddon', 'invalid/id')
    addon(root / 'i.bactaddon', 'oversize', data={'padding': '0' * 65536})
    addon(root / 'j.bactaddon', 'array', data=[])
    addon(root / 'k.bactaddon.zip', 'wrongextension')
    (root / 'nested').mkdir()
    addon(root / 'nested' / 'l.bactaddon', 'nested')
    run(root, 'peak@1,zone@1')
    (root / 'a.bactaddon').rename(root / 'a.removed')
    run(root, 'peak@1,zone@2')
    (root / 'g.bactaddon').rename(root / 'g.removed')
    run(root, 'peak@1')
    (root / 'a.removed').rename(root / 'a.bactaddon')
    run(root, 'peak@1,zone@1')
    # Overflow must retain the earlier valid records.
    for index in range(24):
        addon(root / f'extra-{index}.bactaddon', 'same')
    run(root, 'peak@1,same@1,zone@1')

def lifecycle(root):
    """Keep 2 MiB resident and switch between two 16 MiB stages in a 32 MiB bank."""
    import struct, zlib

    def png(height):
        def chunk(tag, payload):
            return struct.pack('>I',len(payload))+tag+payload+struct.pack('>I',zlib.crc32(tag+payload))
        return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',1024,height,8,6,0,0,0))+
                chunk(b'IDAT',zlib.compress(bytes(4097*height)))+chunk(b'IEND',b''))

    base = root/'switch.bactgame'
    dlc = root/'routes.bactaddon'
    shared = dict(gameId='example.switch', addonVersion=2, version='1', name='Switch')
    script = """
    let state=0, a,b,outfit,other,old;
    function start(){
        const packs=game.packages;
        if(packs.length!==2 || packs[1].bundles.map(x=>x.metadata.recordId).join()!=='a,b,hat,huge,broken')
            throw Error('catalog');
    }
    const get=k=>assets.acquire('routes',k);
    function update(){
        if(state===0){
            a=get('a'); other=get('a'); outfit=get('hat');
            const retired=get('hat'); retired.release();
            if(retired.ready)throw Error('late queued');
            const queued=get('broken'); queued.release();
            state++;
        }else if(state===1){
            a.release();
            if(a.ready) throw Error('stale');
            state++;
        }else if(state===2 && other.ready && outfit.ready){
            b=get('b');
            state++;
        }else if(state===3 && b.status==='error'){
            if(b.error!=='in-use')throw Error('conflict');
            b.release();other.release();b=get('b');
            state++;
        }else if(state===4 && b.ready){
            b.release();outfit.release();a=get('a');state++;
            const cancelled=get('hat'); cancelled.release();
        }else if(state===5){
            a.release();b=get('b');state++;
        }else if(state===6 && b.ready){
            if(a.ready)throw Error('late');
            b.release();old=get('huge');state++;
        }else if(state===7 && old.status==='error'){
            if(old.error!=='limit')throw Error('limit');
            old.release();old=get('broken');state++;
        }else if(state===8 && old.status==='error'){
            if(old.files.length)throw Error('partial');
            old.release();a=get('a');state++;
        }else if(state===9){
            a.release();b=get('b');state++;
        }else if(state===10 && b.ready){
            if(a.ready)throw Error("cancelled reader");
            b.release();state++;
        }
    }
    function render(){
        draw.image('resident.png',0,0,1,1);
        if(other.ready)draw.image(other.image('a.png'),0,0,1,1);
        if(outfit.ready)draw.image(outfit.image('hat.png'),0,0,1,1);
        if(b?.ready)draw.image(b.image('b.png'),0,0,1,1);
    }
    function stop(){if(state!==11)throw Error('unfinished')}
    """
    with ZipFile(base,'w') as z:
        z.writestr('manifest.json',json.dumps(dict(shared,author='Example',apiVersion=3,width=640,height=360)))
        z.writestr('main.js',script)
        z.writestr('images/resident.png',png(512))
    with ZipFile(dlc,'w') as z:
        bundles=[]
        for key, height in [('a',4096),('b',4096),('hat',1),('huge',7936),('broken',0)]:
            bundles.append(dict(id=key,assets=[key+'.png'],metadata=dict(recordId=key,
                                type='costume' if key=='hat' else 'stage',name=key)))
            z.writestr('images/'+key+'.png',png(height) if height else b'bad')
        z.writestr('manifest.json',json.dumps(dict(shared,id='routes',bundles=bundles)))
    result=subprocess.run([build/'worker-test.exe',build/'broadcasteract-worker.exe',base,'500'],
                          check=True,capture_output=True,timeout=30)
    assert b'bank=2097152 ' in result.stdout,result
    print(result.stdout.decode())

    # Same real worker and DLC, using only the creator's packaged helper.
    source = root/'source'
    (source/'images').mkdir(parents=True)
    with ZipFile(base) as z:
        for name in ('manifest.json', 'images/resident.png'):
            (source/name).write_bytes(z.read(name))
    main = b"""
    const stage=bundleSlot(), outfit=bundleSlot(), keep=bundleSlot();
    let n=0, current;
    function start(){}
    function update(){
        current=stage.poll();
        const hat=outfit.poll(), held=keep.poll();
        if(n===0){
            stage.select('routes','broken');stage.clear();
            stage.select('routes','b');stage.select('routes','a');
            keep.select('routes','a');outfit.select('routes','hat');n++;
        }else if(n===1 && current && hat && held){
            if(current.files[0]!=='a.png')throw Error('late');
            stage.select('routes','b');n++;
        }else if(n===2 && stage.error){
            if(stage.error!=='in-use')throw Error('shared');
            keep.clear();stage.select('routes','b');n++;
        }else if(n===3 && current){
            if(stage.error || current.files[0]!=='b.png')throw Error('retry');
            outfit.clear();stage.select('routes','huge');n++;
        }else if(n===4 && stage.error){
            if(stage.error!=='limit')throw Error('size');
            stage.select('routes','broken');n++;
        }else if(n===5 && stage.error){
            for(let i=0;i<70;++i){stage.select('routes','unknown');stage.poll()}
            stage.select('routes','a');n++;
        }else if(n===6 && current){stage.clear();n++}
    }
    function render(){
        if(current?.ready) draw.image(current.image(current.files[0]),0,0,2,2,{opacity:.5});
        else draw.image("resident.png",0,0,1,1);
    }
    function stop(){if(n!==7)throw Error("slot")}
    """
    (source/'main.js').write_bytes(main)
    pack = Path(__file__).resolve().parents[1]/'tools/pack.py'
    target = root/'slot.bactgame'
    cmd = [sys.executable, pack, source, target]
    subprocess.run(cmd, check=True)
    assert subprocess.run(cmd, capture_output=True).returncode != 0
    edit = main + b'// creator edit'
    (source/'main.js').write_bytes(edit)
    subprocess.run([*cmd, '--replace'], check=True)
    assert (source/'main.js').read_bytes() == edit
    with ZipFile(target) as z:
        code = z.read('main.js')
        assert code.startswith(edit) and code.count(b'function bundleSlot(') == 1
    result=subprocess.run([build/'worker-test.exe',build/'broadcasteract-worker.exe',target,'500'],
                          capture_output=True,timeout=30)
    assert result.returncode == 0 and b'bank=2097152 ' in result.stdout,result
    print('bundleSlot', result.stdout.decode())


with TemporaryDirectory(dir=build) as tmp:
    lifecycle(Path(tmp))

# Replace only our fixture after discovery, before acquisition.
with TemporaryDirectory(dir=build) as tmp:
    root = Path(tmp)
    path = root / 'replace.bactgame'
    addon(root/'stage.bactaddon','stage')
    with ZipFile(path,'w') as z:
        z.writestr('manifest.json', json.dumps(dict(name='Swap', version='1', author='Example',
                   apiVersion=3, width=640, height=360, gameId=game_id, addonVersion=2)))
        z.writestr('main.js', """
        let h;
        function start(){}
        function update(){if(!h)h=assets.acquire("stage","route"); else if(h.ready)throw Error("replacement")}
        function render(){}
        function stop(){if(h.error!=="changed"||h.files.length) throw Error("stale")}
        """)
    with subprocess.Popen([build/'worker-test.exe',build/'broadcasteract-worker.exe',path,'100','--wait-after-load'],
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE) as p:
        try:
            assert p.stdout.readline().strip() == b'loaded'
            addon(root/'stage.bactaddon','stage',version='2')
            out,_ = p.communicate(b'\n', timeout=10)
            assert p.returncode == 0 and b'bank=0 ' in out, out
        finally:
            if p.poll() is None:
                p.kill()

# Selection keys must survive changes to display names and declaration order.
with TemporaryDirectory(dir=build) as tmp:
    root = Path(tmp)
    game = root/'menu.bactgame'
    for reverse in (False, True):
        items = [dict(id=k, assets=[], metadata=dict(type='stage', recordId=k,
                 name=('new' if reverse else 'old') + k)) for k in ['left', 'right']]
        items.append(dict(id='optional',assets=[]))
        if reverse:
            items.reverse()
        with ZipFile(game,'w') as z:
            z.writestr('manifest.json',json.dumps(dict(name='Menu',version='1',author='Example',
                       apiVersion=3,width=640,height=360,bundles=items)))
            z.writestr('main.js',"""
            function start(){
                const best={left:99,right:36};
                const keys=game.packages[0].bundles.filter(b=>b.metadata).map(b=>best[b.metadata.recordId]);
                if(keys.join()!=='ORDER') throw Error('wrong record');
            }
            function update(){}
            function render(){}
            function stop(){}
            """.replace('ORDER','36,99' if reverse else '99,36'))
        subprocess.run([build/'worker-test.exe',build/'broadcasteract-worker.exe',game,'1'],
                       check=True,timeout=15)

# Hold the archive transfer open and stop before any data has been delivered.
with TemporaryDirectory(dir=build) as tmp:
    path = Path(tmp) / 'pending.bactgame'
    with ZipFile(path, 'w') as z:
        z.writestr('manifest.json', json.dumps(dict(name='Pending', version='1', author='Example',
                   apiVersion=3, width=640, height=360, bundles=[dict(id='item', assets=['mark.png'])])))
        z.write(assets / 'images' / 'mark.png', 'images/mark.png')
        z.writestr('main.js', """
            let item;
            function start(){}
            function update(){if(!item)item=assets.acquire("base","item")}
            function render(){}
            function stop(){}
        """)
    result = subprocess.run([build/'worker-test.exe', build/'broadcasteract-worker.exe', path,
                             '--stop-during-read'], check=True, capture_output=True, timeout=15)
    assert b'bank=0 ' in result.stdout
