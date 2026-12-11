#!/usr/bin/env python3
"""Fusionne des caches de paires de shaders togl (glbaseshaders.cfg / glshaders.cfg) :
    python3 switch2/merge_glshaders.py sortie.cfg base.cfg autre.cfg...
Paires dédoublonnées sur les six champs, ordre de la première apparition. Le jeu
précompile glbaseshaders.cfg à chaque démarrage (écran de chargement)."""
import re
import sys

FIELDS = ('vs', 'ps', 'vs_static', 'ps_static', 'vs_dynamic', 'ps_dynamic')


def pairs(text):
    for body in re.findall(r'"\d+"\s*\{([^{}]*)\}', text):
        values = dict(re.findall(r'"(\w+)"\s+"([^"]*)"', body))
        if all(f in values for f in FIELDS):
            yield tuple(values[f] for f in FIELDS)


def write(merged):
    out = ['"glshadercache"', '{']
    for i, pair in enumerate(merged):
        out += [f'\t"{i}"', '\t{'] + [f'\t\t"{f}"\t\t"{v}"' for f, v in zip(FIELDS, pair)] + ['\t}']
    return '\n'.join(out + ['}', ''])


def main(output, *inputs):
    merged = list(dict.fromkeys(p for path in inputs for p in pairs(open(path, errors='replace').read())))
    text = write(merged)
    assert list(pairs(text)) == merged   # relu à l'identique
    open(output, 'w').write(text)
    for path in inputs:
        print(f'{path}: {len(list(pairs(open(path, errors="replace").read())))} paires')
    print(f'{output}: {len(merged)} paires')


if __name__ == '__main__':
    main(*sys.argv[1:])
