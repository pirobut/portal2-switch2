#!/usr/bin/env python3
"""Index ThinLTO « distribué » du code traduit (Makefile.switch2, GAME_LTO=1).

Pas de ld.lld dans Homebrew LLVM : llvm-lto2 calcule l'index à partir des
résolutions de symboles qu'un éditeur de liens donnerait, puis écrit à côté de
chaque bitcode `<objet>.thinlto.bc` (fonctions à importer d'autres fichiers).
clang compile ensuite chaque objet natif avec `-fthinlto-index=` et l'édition
de liens GCC habituelle les relie. Toute définition est déclarée visible hors
de l'unité (`x`) : rien n'est internalisé ni supprimé (le runtime GCC, la table
de dispatch et les pointeurs de fonctions invités les référencent), l'intérêt
est l'intégration des petites fonctions d'un fichier à l'autre (72 % des appels
directs du jeu traversent deux fichiers).

usage: thinlto.py <llvm-lto2> <stamp> <bitcode.o>...
"""
import re
import subprocess
import sys
from pathlib import Path

SYMBOL = re.compile(r'^[DHP]([U-])([W-])([C-])[-I][-u][-T][-X] (.+)$')


def resolutions(lto2, objects):
    """Arguments -r de llvm-lto2 pour chaque symbole de chaque objet (ordre de lien)."""
    args, defined = [], set()
    for start in range(0, len(objects), 64):
        batch = objects[start:start + 64]
        text = subprocess.run([lto2, 'dump-symtab', *batch], check=True, capture_output=True, text=True).stdout
        # Un bloc par objet, dans l'ordre des arguments, chacun ouvert par « version: ».
        blocks = text.split('version: ')[1:]
        if len(blocks) != len(batch):
            sys.exit(f'thinlto: {len(blocks)} tables de symboles pour {len(batch)} objets')
        for path, block in zip(batch, blocks):
            for line in block.splitlines():
                m = SYMBOL.match(line)
                if not m:
                    continue
                undefined, weak, common, name = m.groups()
                if undefined == 'U':
                    args.append(f'-r={path},{name},')
                elif name in defined:
                    if weak != 'W' and common != 'C':
                        sys.exit(f'thinlto: {name} défini deux fois ({path})')
                    args.append(f'-r={path},{name},x')   # copie faible non retenue
                else:
                    defined.add(name)
                    args.append(f'-r={path},{name},px')
    return args


def main():
    lto2, stamp, *objects = sys.argv[1:]
    if not objects:
        sys.exit(__doc__)
    response = Path(stamp).with_suffix('.rsp')
    response.write_text('\n'.join([*objects, *resolutions(lto2, objects)]) + '\n')
    subprocess.run([lto2, 'run', f'@{response}', '-o', str(Path(stamp).with_suffix('.unused')),
                    '-thinlto-distributed-indexes'], check=True)
    missing = [o for o in objects if not Path(o + '.thinlto.bc').exists()]
    if missing:
        sys.exit(f'thinlto: index absent pour {missing[:3]}')
    Path(stamp).write_text(f'{len(objects)} objets\n')


if __name__ == '__main__':
    main()
