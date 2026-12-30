# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the actual release archives, including offline documentation links."""
from pathlib import Path
import json
import posixpath
import re
import sys
import zipfile

root = Path(sys.argv[1])
dist = root / 'dist'
with zipfile.ZipFile(dist / 'broadcasteract-windows-x64.zip') as archive:
    assert archive.testzip() is None
    names = archive.namelist()
    assert len(names) == len(set(names))
    binaries = {'broadcasteract.dll', 'broadcasteract-worker.exe'}
    assert {n for n in names if n.endswith(('.dll', '.exe', '.js'))} == {
        'broadcasteract/' + name for name in binaries
    }
    for name in binaries:
        assert archive.read('broadcasteract/' + name) == (root / 'plain' / 'Release' / name).read_bytes()
    for name in ('assets/broadcasteract-01.gif', 'assets/balance-it-01.gif', 'assets/spin-it-01.gif',
                 'README.md', 'LICENSE', 'THIRD_PARTY_NOTICES.txt',
                 'docs/tutorial/layers.py', 'tools/pack.py', 'tools/resources.py',
                 'data/locale/en-US.ini', 'data/locale/ja-JP.ini'):
        assert archive.read('broadcasteract/' + name) == Path(name).read_bytes()
    for name in names:
        if name.endswith('.md'):
            for link in re.findall(r'\]\(([^)]+)\)', archive.read(name).decode()):
                if link.startswith(('https://', '#')):
                    continue
                path = posixpath.join(posixpath.dirname(name), link.split('#')[0])
                assert posixpath.normpath(path) in names, (name, link)
    print('Plugin ZIP verified:', len(names), 'files')

with zipfile.ZipFile(dist / 'Dodge-It.bactgame') as archive:
    assert archive.testzip() is None
    assert archive.comment == Path('LICENSE').read_bytes()
    assert json.loads(archive.read('manifest.json'))['apiVersion'] == 3
    for name in ('manifest.json', 'main.js'):
        assert archive.read(name) == (Path('samples/dodge-it') / name).read_bytes()
    print('Game Package verified:', len(archive.namelist()), 'files')


def check_manual(game, images, sounds):
    sample = Path('samples') / f'{game.lower()}-it'
    expected = ['manifest.json', 'main.js']
    for directory, suffix, count in [('images', '*.png', images), ('audio', '*.wav', sounds)]:
        assets = sorted((sample / directory).glob(suffix))
        assert len(assets) == count
        expected.extend(path.relative_to(sample).as_posix() for path in assets)
    with zipfile.ZipFile(dist / f'{game}-It.bactgame') as archive:
        assert archive.namelist() == expected
        assert archive.comment == Path('LICENSE').read_bytes()
        manifest = json.loads(archive.read('manifest.json'))
        assert manifest['apiVersion'] == 3 and manifest['inputs']['player']['display'] == 'manual'
        assert manifest['author'] == 'AllegroMoltoV'
        for name in expected:
            assert archive.read(name) == (sample / name).read_bytes()
        if game == 'Spin':
            assert manifest['inputs']['mic'] == {'type': 'audio'}
        print(f'{game} It! verified:', len(expected), 'files')


check_manual('Balance', 11, 3)
check_manual('Spin', 26, 4)
