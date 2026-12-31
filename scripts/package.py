from pathlib import Path
import argparse, zipfile, struct, runpy

def package(build, output):
    cache = (build/'CMakeCache.txt').read_text(encoding='utf8').splitlines()
    if 'BROADCASTERACT_PROBE:BOOL=OFF' not in cache:
        raise ValueError('A non-probe CMake build is required')
    files = {}
    for name in ('broadcasteract.dll','broadcasteract-worker.exe'):
        path = build/'Release'/name
        with path.open('rb') as f:
            f.seek(60)
            f.seek(struct.unpack('<I', f.read(4))[0])
            if f.read(6) != b'PE\0\0\x64\x86':
                raise ValueError(f'Expected x64: {name}')
        files[name] = path
    root = Path(__file__).resolve().parents[1]
    for name in ('README.md','LICENSE','THIRD_PARTY_NOTICES.txt','data/locale/ja-JP.ini',
                 'data/locale/en-US.ini','assets/icon.svg','assets/broadcasteract-01.gif',
                 'assets/balance-it-01.gif','assets/spin-it-01.gif','CMakeLists.txt',
                 'tests/local.py','tests/installed.py','tests/local.lua','tests/capture.lua',
                 'tests/sweep.hpp','tests/extended.hpp','tests/scenarios.md','src/session.hpp',
                 'src/package.hpp','src/output.hpp','src/resources.hpp',
                 'tools/resources.py','tools/pack.py','docs/tutorial/layers.py'):
        files[name] = root/name
    for path in (root/'docs').rglob('*.md'):
        files[path.relative_to(root).as_posix()] = path
    for path in (root/'docs/how-to/play').glob('*.png'):
        files[path.relative_to(root).as_posix()] = path
    tutorial = 'docs/tutorial/music.py'
    files[tutorial] = root/tutorial
    music = runpy.run_path(str(files[tutorial]))
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output,'x',zipfile.ZIP_DEFLATED) as z:
        for name, path in sorted(files.items()):
            z.write(path, 'broadcasteract/'+name)
        z.writestr('broadcasteract/docs/tutorial/MidiLab.bactgame',
                   music['pack'](music['exercise']()))

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('build',type=Path)
    parser.add_argument('output',type=Path)
    args = parser.parse_args()
    package(args.build,args.output)
