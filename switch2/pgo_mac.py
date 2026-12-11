#!/usr/bin/env python3
"""Build Mac instrumenté (PGO) du même C que la Switch, avec le clang de
Homebrew qui compile le code traduit pour la Switch (profil lisible par lui).

    python3 switch2/pgo_mac.py [options de tools/build_game.py]

Mêmes racines que switch2/generate.py (matching_roots) : la clé de génération
ne change pas et build/game/gen est réutilisé tel quel (sinon build_game le
régénérerait sans le filtre et écraserait le C de la Switch)."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = '/opt/homebrew/opt/llvm/bin'
os.environ['PATH'] = f'{LLVM}:{os.environ["PATH"]}'   # build_game appelle « clang »
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'switch2'))
import build_game  # noqa: E402
from generate import matching_roots  # noqa: E402

if 'SDKROOT' not in os.environ:
    import subprocess
    os.environ['SDKROOT'] = subprocess.run(['xcrun', '--show-sdk-path'], capture_output=True, text=True,
                                           check=True).stdout.strip()
roots = build_game.roots
build_game.roots = lambda layout, wanted: matching_roots(layout, roots(layout, wanted))
build_game.main()
