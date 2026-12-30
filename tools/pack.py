# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a base package from a source directory, adding the bundle helper once."""
import argparse
import os
import tempfile
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

HELPER = b"""
// Broadcasteract bundleSlot v1 - SPDX-License-Identifier: GPL-2.0-or-later
function bundleSlot() {
    let handle = null, error = null;
    function clear() {
        if (handle) handle.release();
        handle = error = null;
    }
    return {
        clear,
        select(pkg, key) {
            clear();
            handle = assets.acquire(pkg, key);
        },
        poll() {
            if (handle && handle.status === "error") {
                const reason = handle.error;
                clear();
                error = reason;
            }
            return handle && handle.ready ? handle : null;
        },
        get error() { return error; }
    };
}
"""


def pack(source, output, replace=False):
    source = source.resolve(strict=True)
    if output.suffix != '.bactgame' or output.resolve().is_relative_to(source):
        raise ValueError('Choose a .bactgame outside the source directory')
    if output.exists() and not replace:
        raise FileExistsError(output)
    files = [source/'manifest.json', source/'main.js']
    for directory, pattern in [('images','*.png'), ('audio','*.wav'), ('music','*.mid'), ('data','*.json')]:
        files.extend(sorted((source/directory).glob(pattern)))
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        path = Path(temp)/'game.zip'
        with ZipFile(path, 'w', ZIP_DEFLATED) as archive:
            for item in files:
                if not item.resolve(strict=True).is_relative_to(source):
                    raise ValueError(item)
                data = item.read_bytes()
                if item == source/'main.js':
                    if b'// Broadcasteract bundleSlot ' in data:
                        raise ValueError('Use the original source, not a packed main.js')
                    data += HELPER
                if len(data) > 2*1024*1024:
                    raise ValueError(item)
                archive.writestr(item.relative_to(source).as_posix(), data)
        if path.stat().st_size >= 8*1024*1024:
            raise ValueError('Game Package must be smaller than 8 MiB')
        if replace:
            path.replace(output)
        elif os.name == 'nt':
            path.rename(output)
        else:
            # The hard link fails atomically if another build created the target.
            output.hardlink_to(path)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--replace', action='store_true', help='replace the generated package')
    pack(**vars(parser.parse_args()))
