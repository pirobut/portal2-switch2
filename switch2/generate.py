#!/usr/bin/env python3
"""C of the whole game for the Switch 2 build (Makefile.switch2 gen): the
generation of tools/build_game.py and tools/build_ios.py, without their
clang compile step. Reused as is when its key is unchanged."""
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import build_game, games, lift, localconfig  # noqa: E402

config = localconfig.for_game('portal2')
game = games.profile(config)
build_dir = ROOT / game['build_dir']
layout_path = build_dir / 'prep/layout.json'
layout = lift.load_layout(layout_path)


def matching_roots(layout, specs):
    """config/game-roots.json's code roots were learned on one release of the
    Linux binaries (README: depot 661, manifest 8940703274703023246). A module
    from another release has some of them mid-instruction: all its code roots
    are dropped (missing indirect targets then trap in rt_dispatch, see
    tools/discover_game.py)."""
    offsets = {}
    for spec in specs:
        module, kind, value = spec.split(':')
        if kind == 'code':
            offsets.setdefault(module, set()).add(int(value, 16))
    images = {m['name']: m['image'] for m in layout['modules']}
    stale = set()
    for module, wanted in offsets.items():
        listing = subprocess.run(['objdump', '-d', '--no-show-raw-insn', images[module]],
                                 capture_output=True, text=True, check=True).stdout
        starts = {int(a, 16) for a in re.findall(r'^\s*([0-9a-f]+):', listing, re.M)}
        if wanted - starts:
            print(f'{module}: {len(wanted - starts)}/{len(wanted)} roots mid-instruction (other release), '
                  f'its {len(wanted)} code roots dropped')
            stale.add(module)
    return [s for s in specs if not (s.split(':')[1] == 'code' and s.split(':')[0] in stale)]


if __name__ == '__main__':   # switch2/pgo_mac.py importe matching_roots
    manifest, seconds = build_game.generate(layout_path, layout,
                                            matching_roots(layout, build_game.roots(layout, game['roots'])),
                                            build_dir / 'gen', jobs=os.cpu_count() or 1)
    plugins, _ = build_game.generate_plugins(config, build_dir / 'gen/pe')
    print(f'{manifest["functions"]} functions, {len(manifest["shards"])} files, '
          f'{manifest["c_bytes"] / 1e9:.2f} GB of C, {len(plugins)} PE plugins, {seconds:.0f} s')
