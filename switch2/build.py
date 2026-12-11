#!/usr/bin/env python3
"""Builds the Switch 2 NROs (Portal 2 for kaiHEN) on macOS, Linux or Windows.

    python3 switch2/build.py --game-dir <Portal 2 Linux files>
    python3 switch2/build.py                    # again, config/local.json remembers the folder
    python3 build.py --game-dir <...>           # alone (release download): fetches the sources first

Steps: config/local.json (game folder), C generation of the game (tools/gameprep.py,
switch2/generate.py, ~1.4 GB, reused while the binaries are unchanged), then
`make -f Makefile.switch2` with the tools found here. Output: build/switch2/portal2.nro
(and portal2_donk.nro with --donk).

Needs: Python 3.9+, devkitPro with devkitA64 + the ounce devkit (https://github.com/ouncebrew/
ounce-devkit, `sh install.sh`) + the Switch portlibs below, and LLVM (clang + llvm-objdump).
On Windows run it from devkitPro's MSYS2 shell, or from any shell with make on PATH.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
WINDOWS = sys.platform == 'win32'
EXE = '.exe' if WINDOWS else ''
PORTLIBS = ['switch-sdl2', 'switch-freetype', 'switch-harfbuzz', 'switch-libpng', 'switch-bzip2', 'switch-zlib',
            'switch-openal-soft']


def fail(message):
    sys.exit(f'build: {message}')


API_MAIN = 'https://api.github.com/repos/pirobut/portal2-switch2/commits/main'


def update_sources(target, latest=None, data=None, log=print):
    """Puts the latest sources of main in `target` (also over an older download), keeping build/ and
    config/ so a rebuild reuses them. A git clone is left to `git pull`; offline, the sources there are used."""
    import io
    import json
    import urllib.request
    import zipfile
    target = Path(target)
    if (target / '.git').exists():
        return False
    have = (target / 'Makefile.switch2').is_file()
    stamp = target / '.source-commit'
    if latest is None:
        try:
            with urllib.request.urlopen(API_MAIN, timeout=30) as response:
                latest = json.load(response)['sha']
        except (OSError, ValueError, KeyError):
            if not have:
                raise
            log('could not reach GitHub: using the sources already there')
            return False
    if have and stamp.is_file() and stamp.read_text().strip() == latest:
        return False
    log(f'downloading the latest sources ({latest[:7]}) into {target}')
    if data is None:
        with urllib.request.urlopen(f'https://github.com/pirobut/portal2-switch2/archive/{latest}.zip') as response:
            data = response.read()
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        for info in archive.infolist():
            name = info.filename.split('/', 1)[1] if '/' in info.filename else ''
            if not name or info.is_dir() or '..' in name.split('/'):
                continue
            to = target / name
            to.parent.mkdir(parents=True, exist_ok=True)
            to.write_bytes(archive.read(info))
    stamp.write_text(latest + '\n')
    return True


def bootstrap():
    """Run alone (downloaded from a release): put the latest sources in ./portal2-switch2, then run their build.py."""
    target = Path.cwd() / 'portal2-switch2'
    update_sources(target, log=lambda line: print('build: ' + line))
    sys.exit(subprocess.call([sys.executable, str(target / 'switch2/build.py'), *sys.argv[1:]]))


def devkitpro(given):
    """devkitPro folder as a path native tools accept (C:/devkitPro on Windows, not MSYS2's /opt/devkitpro)."""
    candidates = [given, os.environ.get('DEVKITPRO'), 'C:/devkitPro' if WINDOWS else '/opt/devkitpro']
    for c in filter(None, candidates):
        if WINDOWS and c.startswith('/opt/'):
            c = 'C:/devkitPro' + c[len('/opt/devkitpro'):]
        path = Path(c)
        if (path / 'libounce/switch2_rules').is_file():
            return path.as_posix()
        if (path / 'devkitA64').is_dir():
            fail(f'{path} has devkitA64 but not the ounce devkit: run `sh install.sh` of '
                 'https://github.com/ouncebrew/ounce-devkit'
                 + (" in devkitPro's MSYS2 shell, or run this script with --setup" if WINDOWS else ''))
    fail('devkitPro not found: install it (https://devkitpro.org/wiki/Getting_Started) or pass --devkitpro')


OUNCE_INSTALL = 'https://raw.githubusercontent.com/ouncebrew/ounce-devkit/main/install.sh'
DEVKITPRO_INSTALLER = 'https://github.com/devkitPro/installer/releases/latest'


def msys_setup_script(install_sh, have_ounce):
    """Commands for devkitPro's MSYS2 bash: devkitA64, make, the portlibs, then ounce-devkit's install.sh."""
    lines = ['set -e', 'pacman -Sy --needed --noconfirm curl make devkitA64 switch-tools ' + ' '.join(PORTLIBS)]
    if not have_ounce:
        lines.append(f'sh "$(cygpath -u \'{Path(install_sh).as_posix()}\')"')
    return '\n'.join(lines)


def windows_setup(given_dkp, given_llvm):
    """Windows only: installs what is missing with devkitPro's MSYS2 (ounce-devkit's install.sh does not run
    in cmd or PowerShell) and LLVM with winget. devkitPro itself needs its own installer."""
    dkp = Path(given_dkp or os.environ.get('DEVKITPRO') or 'C:/devkitPro')
    if dkp.as_posix().startswith('/opt/devkitpro'):
        dkp = Path('C:/devkitPro' + dkp.as_posix()[len('/opt/devkitpro'):])
    bash = dkp / 'msys2/usr/bin/bash.exe'
    if not bash.is_file():
        fail(f'devkitPro is not installed ({bash} missing). Run the devkitPro installer from '
             f'{DEVKITPRO_INSTALLER} (keep "Switch Development" ticked), then try again.')
    have_ounce = (dkp / 'libounce/switch2_rules').is_file()
    install_sh = ROOT / 'build/toolbin/ounce-install.sh'
    if not have_ounce:
        import urllib.request
        print(f'setup: downloading {OUNCE_INSTALL}', flush=True)
        install_sh.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(OUNCE_INSTALL) as response:
            install_sh.write_bytes(response.read())
    print('setup: installing devkitA64, make, the Switch libraries'
          + ('' if have_ounce else ' and the Switch 2 SDK (ounce-devkit)') + ' with MSYS2 pacman', flush=True)
    env = dict(os.environ, MSYSTEM='MSYS', CHERE_INVOKING='1')
    if subprocess.call([str(bash), '-lc', msys_setup_script(install_sh, have_ounce)], env=env):
        fail('setup: MSYS2 pacman failed, see the lines above (close any open MSYS2 window and try again)')
    try:
        llvm(given_llvm)
    except SystemExit:
        winget = shutil.which('winget')
        if not winget:
            fail('LLVM is missing and winget is not available: install LLVM from '
                 'https://github.com/llvm/llvm-project/releases (the Windows installer), then try again')
        print('setup: installing LLVM with winget (Windows may ask for permission)', flush=True)
        if subprocess.call([winget, 'install', '-e', '--id', 'LLVM.LLVM', '--accept-package-agreements',
                            '--accept-source-agreements']):
            fail('setup: winget could not install LLVM, see the lines above')
    print('setup: done', flush=True)

def llvm(given):
    """Folder holding clang and llvm-objdump (one LLVM for both)."""
    candidates = [given, os.environ.get('LLVM_DIR')]
    if sys.platform == 'darwin':
        candidates += ['/opt/homebrew/opt/llvm/bin', '/usr/local/opt/llvm/bin']
    if WINDOWS:
        candidates += [os.path.expandvars(r'%ProgramFiles%\LLVM\bin')]
    else:
        versions = sorted(Path('/usr/lib').glob('llvm-*/bin'), key=lambda p: int(p.parent.name[5:] or 0)
                          if p.parent.name[5:].isdigit() else 0)
        candidates += [str(p) for p in reversed(versions)]
    found = shutil.which('clang')
    if found:
        candidates.append(str(Path(found).resolve().parent))
    for c in filter(None, candidates):
        path = Path(c)
        if (path / f'clang{EXE}').is_file() and (path / f'llvm-objdump{EXE}').is_file():
            return path
    fail('LLVM not found (clang and llvm-objdump in one folder): install it (macOS: brew install llvm; '
         'Linux: apt install clang llvm; Windows: https://github.com/llvm/llvm-project/releases) or pass --llvm')


def objdump_on_path(llvm_bin, env):
    """The generator runs `objdump` with LLVM's --x86-asm-syntax=intel. macOS's objdump is LLVM's;
    elsewhere `objdump` is usually GNU's, so put LLVM's first on PATH under that name."""
    if sys.platform == 'darwin':
        return
    shim = ROOT / 'build/toolbin'
    shim.mkdir(parents=True, exist_ok=True)
    target, source = shim / f'objdump{EXE}', llvm_bin / f'llvm-objdump{EXE}'
    if not target.exists():
        try:
            target.symlink_to(source)
        except OSError:   # Windows without symlink rights
            shutil.copy2(source, target)
    env['PATH'] = str(shim) + os.pathsep + env['PATH']


def make_program(dkp):
    found = shutil.which('make') or shutil.which('mingw32-make')
    if not found and WINDOWS and Path(dkp, 'msys2/usr/bin/make.exe').is_file():
        found = str(Path(dkp, 'msys2/usr/bin/make.exe'))
    return found or fail('make not found: on Windows use devkitPro\'s MSYS2 shell; on Linux/macOS install make')


def write_config(game_dir):
    path = ROOT / 'config/local.json'
    config = json.loads(path.read_text()) if path.exists() else {}
    if game_dir:
        game = Path(game_dir).expanduser().resolve()
        for name in ('bin/linux32/engine.so', 'portal2_linux'):
            if not (game / name).is_file():
                fail(f'{game}: no {name}. Pick the Portal 2 folder Steam installed, with the Linux files '
                     f'of depot 661 merged in (not the game/ copy of an SD card)')
        config.update(game_root=str(game), linux_root=str(game), steam_appid=620)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(config, indent=1) + '\n')
    if not config.get('linux_root'):
        fail('no game folder yet: pass --game-dir <Portal 2 Linux files>')


def quoted(path):
    """Path for a make variable: forward slashes, quoted if it has spaces (the recipe runs in sh)."""
    text = Path(path).as_posix()
    return f'"{text}"' if ' ' in text else text


def main():
    if not (ROOT / 'Makefile.switch2').is_file():
        bootstrap()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--game-dir', help='Portal 2 Linux files (bin/linux32, portal2/...); remembered in config/local.json')
    ap.add_argument('--devkitpro', help='default: $DEVKITPRO, else /opt/devkitpro (C:/devkitPro on Windows)')
    ap.add_argument('--llvm', help='folder with clang and llvm-objdump (default: searched)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 1,
                    help='parallel compiles (big shards take ~4.7 GB of RAM each; default: CPU count)')
    ap.add_argument('--donk', action='store_true', help='also portal2_donk.nro (host titles without system resource)')
    ap.add_argument('--pgo', help='profile of the translated code (switch2/pgo_mac.py), same LLVM version as --llvm')
    ap.add_argument('--skip-gen', action='store_true', help='reuse build/game/gen as is')
    ap.add_argument('--check', action='store_true', help='only check the tools and the game folder, build nothing')
    ap.add_argument('--setup', action='store_true', help='Windows: install the missing build tools first '
                    '(MSYS2 pacman, ounce-devkit, LLVM with winget)')
    args = ap.parse_args()
    if args.setup:
        if WINDOWS:
            windows_setup(args.devkitpro, args.llvm)
        else:
            print('setup: automatic only on Windows; elsewhere install the tools of the README, step 2')

    dkp = devkitpro(args.devkitpro)
    llvm_bin = llvm(args.llvm)
    make = make_program(dkp)
    write_config(args.game_dir)
    env = dict(os.environ, DEVKITPRO=dkp)
    env['PATH'] = os.pathsep.join([str(Path(dkp, 'devkitA64/bin')), str(Path(dkp, 'tools/bin')), env['PATH']])
    objdump_on_path(llvm_bin, env)
    print(f'build: devkitPro {dkp}, LLVM {llvm_bin}, make {make}, {args.jobs} jobs')
    if not Path(dkp, 'portlibs/switch/lib/libSDL2.a').is_file():
        fail('Switch portlibs missing: ' + ('run this script with --setup' if WINDOWS
                                            else f'dkp-pacman -S {" ".join(PORTLIBS)}'))
    if args.check:
        print('build: everything needed is installed')
        return

    if not args.skip_gen:
        for script in ('tools/gameprep.py', 'switch2/generate.py'):
            command = [sys.executable, str(ROOT / script)] + (['--game', 'portal2'] if 'gameprep' in script else [])
            subprocess.run(command, cwd=ROOT, env=env, check=True)

    targets = ['portal2'] + (['portal2_donk'] if args.donk else [])
    variables = [f'DEVKITPRO={dkp}', f'GAME_CC={quoted(llvm_bin / f"clang{EXE}")}', f'PYTHON={quoted(sys.executable)}']
    if args.pgo:
        variables.append(f'GAME_PGO={Path(args.pgo).resolve().as_posix()}')
    subprocess.run([make, '-f', 'Makefile.switch2', f'-j{args.jobs}', *targets, *variables], cwd=ROOT, env=env, check=True)
    for t in targets:
        print(f'build: {ROOT / "build/switch2" / (t + ".nro")}')


if __name__ == '__main__':
    main()
