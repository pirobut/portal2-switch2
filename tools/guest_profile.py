#!/usr/bin/env python3
"""Read a P2_GUEST_PROFILE file (runtime/guest_profile.c) and print where the
translated code spends its time: per module, then per guest function.

    python3 tools/guest_profile.py ~/Downloads/profil.txt [--top 60]
    python3 tools/guest_profile.py profil.txt --order switch2/hot.order   # then relink the NRO

Each sample is an address inside the running guest function (its entry or a
return site), so it is attributed to the closest function entry below it
(entry_address of build/game/gen/src/dispatch.c). Leaf functions and imports
count for their caller.

--order writes a GNU ld --section-ordering-file (Makefile.switch2 uses
switch2/hot.order when it exists): every sampled function first, hottest
first, so the hot code of the ~320 MB executable sits together (fewer
instruction cache and TLB misses)."""
import argparse
import bisect
import collections
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile')
    parser.add_argument('--top', type=int, default=60)
    parser.add_argument('--thread', type=int, help='only this guest thread (1 = first one sampled)')
    parser.add_argument('--order', type=Path, help='write a linker section ordering file')
    args = parser.parse_args()

    layout = json.loads((ROOT / 'build/game/prep/layout.json').read_text())
    modules = sorted(layout['modules'], key=lambda m: m['base'])
    bases = [m['base'] for m in modules]
    names = {int(a, 16): n for m in modules for a, n in m['names'].items()}
    dispatch = (ROOT / 'build/game/gen/src/dispatch.c').read_text()
    table = dispatch[dispatch.index('entry_address['):]
    table = table[:table.index('};')]
    entries = sorted(int(x, 16) for x in re.findall(r'0x([0-9a-f]+)u', table))

    header, per_thread = '', collections.Counter()
    functions, modules_hits = collections.Counter(), collections.Counter()
    total = 0
    for line in Path(args.profile).read_text().splitlines():
        if line.startswith('#'):
            header = line
            continue
        thread, eip, count = line.split()
        thread, eip, count = int(thread), int(eip, 16), int(count)
        per_thread[thread] += count
        if args.thread and thread != args.thread:
            continue
        total += count
        i = bisect.bisect_right(entries, eip) - 1
        function = entries[i] if i >= 0 else eip
        functions[function] += count
        m = bisect.bisect_right(bases, eip) - 1
        modules_hits[modules[m]['name'] if m >= 0 else '?'] += count

    print(header)
    print('threads:', ', '.join(f'{t}={n}' for t, n in per_thread.most_common()))
    print(f'\n{total} samples\n\nper module:')
    for name, n in modules_hits.most_common():
        print(f'  {100 * n / total:5.1f}%  {name}')
    print('\nper function:')
    for function, n in functions.most_common(args.top):
        m = bisect.bisect_right(bases, function) - 1
        module = modules[m] if m >= 0 else {'name': '?', 'base': 0}
        print(f'  {100 * n / total:5.2f}%  fn_{function:x}  {module["name"]}+{function - module["base"]:#x}  '
              f'{names.get(function, "")}')
    if args.order:
        # -ffunction-sections: fn_<entry> is alone in .text.fn_<entry> (.text.hot.fn_<entry> if a PGO
        # build ever keeps clang's section prefixes; Makefile.switch2 turns them off).
        lines = ''.join(f'    *(.text.fn_{f:x} .text.hot.fn_{f:x})\n' for f, _ in functions.most_common())
        # crt0 first: the NRO header and _start must stay at the start of .text (libounce switch.ld).
        args.order.write_text(f'.text : {{\n    KEEP (*(.crt0))\n{lines}}}\n')
        print(f'\n{len(functions)} functions written to {args.order}')


if __name__ == '__main__':
    main()
