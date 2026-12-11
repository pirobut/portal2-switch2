#!/usr/bin/env python3
"""Graphical installer for Portal 2 on Switch 2 (macOS, Linux, Windows).

    python3 switch2/installer.py        (or alone, downloaded from a release: python3 installer.py)

Pick your Portal 2 folder and an output folder (default: Portal2-Switch2-SD next to the
sources, or the SD card itself), then "Install": it checks the build tools, builds
portal2.nro (switch2/build.py) and copies everything the console needs to
<output>/switch/portal2/, ready to copy to the root of the SD card. Needs tkinter (python.org installers have it; Linux: python3-tk;
Homebrew: brew install python-tk).
"""
import io
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = ROOT.parent / 'Portal2-Switch2-SD'
API_MAIN = 'https://api.github.com/repos/pirobut/portal2-switch2/commits/main'
KIT_URL = 'https://github.com/pirobut/portal2-switch2/releases/latest/download/portal2-switch2-sd-kit.zip'
GAME_DIRS = ('bin', 'platform', 'update', 'portal2', 'portal2_dlc1', 'portal2_dlc2')
NOT_LANGUAGES = {'dlc1', 'dlc2', 'linux', 'osx'}


# ---------------------------------------------------------------- what goes where (no tkinter here: tested)
def languages(game):
    """Voice/text languages present in the Portal 2 folder (portal2_<language>/), English first."""
    found = sorted(p.name[len('portal2_'):] for p in Path(game).glob('portal2_*')
                   if p.is_dir() and p.name[len('portal2_'):] not in NOT_LANGUAGES and not p.name.startswith('portal2_dlc'))
    return ['english'] + found


def game_problem(game):
    """None if `game` is a Portal 2 folder with the Linux files, else what is wrong."""
    game = Path(game)
    if not (game / 'portal2/gameinfo.txt').is_file():
        return 'This is not the Portal 2 folder (no portal2/gameinfo.txt).'
    if not (game / 'bin/linux32/engine.so').is_file() or not (game / 'portal2_linux').is_file():
        return ('The Linux files are missing (bin/linux32/engine.so, portal2_linux). Pick the folder Steam '
                'installed, not the game/ copy of an SD card. In the Steam console '
                '(steam://open/console) type: download_depot 620 661, then copy the content '
                'of depot_661 into your Portal 2 folder.')
    return None


def sd_plan(repo, game, sd, language='english', donk=False, with_game=True):
    """(source, destination) pairs to copy to the SD card; folders are copied whole."""
    repo, game, target = Path(repo), Path(game), Path(sd) / 'switch/portal2'
    plan = [(repo / 'build/switch2/portal2.nro', target / 'portal2.nro'),
            (repo / 'build/game/prep', target / 'prep'),
            (game / 'bin', target / 'linux/bin'),
            (game / 'portal2/bin', target / 'linux/portal2/bin')]
    if donk:
        plan.append((repo / 'build/switch2/portal2_donk.nro', Path(sd) / 'switch/portal2_donk/portal2_donk.nro'))
    if with_game:
        names = list(GAME_DIRS)
        if language != 'english':
            names += [f'portal2_{language}', f'portal2_dlc1_{language}', f'portal2_dlc2_{language}']
        plan += [(game / n, target / 'game' / n) for n in names if (game / n).is_dir()]
    return plan


def same_file(src, dst):
    """Already copied: same size and not older (lets a second run resume a big copy)."""
    try:
        s, d = src.stat(), dst.stat()
    except OSError:
        return False
    return s.st_size == d.st_size and d.st_mtime >= s.st_mtime - 2   # FAT keeps 2 s precision


def files_of(src, dst):
    if src.is_file():
        yield src, dst
        return
    for folder, _, names in os.walk(src):
        for name in names:
            f = Path(folder) / name
            yield f, dst / f.relative_to(src)


def copy_plan(plan, log=print):
    """Copies every pair, skipping files already there. Returns the number of files copied."""
    missing = [str(s) for s, _ in plan if not s.exists()]
    if missing:
        raise FileNotFoundError('missing: ' + ', '.join(missing))
    copied = 0
    for src, dst in plan:
        log(f'copy {src.name} -> {dst}')
        for f, to in files_of(src, dst):
            if same_file(f, to):
                continue
            to.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, to)
            copied += 1
            if copied % 200 == 0:
                log(f'  {copied} files copied...')
    return copied


def install_kit(sd, data=None, log=print):
    """Fonts and settings of the release's SD kit; existing files (your settings) are kept."""
    if data is None:
        with urllib.request.urlopen(KIT_URL) as response:
            data = response.read()
    added = 0
    with zipfile.ZipFile(io.BytesIO(data)) as kit:
        for name in kit.namelist():
            if not name.startswith('switch/portal2/') or name.endswith('/') or '..' in name:
                continue
            to = Path(sd) / name
            if to.exists():
                continue
            to.parent.mkdir(parents=True, exist_ok=True)
            to.write_bytes(kit.read(name))
            added += 1
    log(f'SD kit: {added} files added (fonts, env.txt, launch.args)')
    return added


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
    """Run alone: put the latest sources in ./portal2-switch2, then start their installer."""
    target = Path.cwd() / 'portal2-switch2'
    update_sources(target, log=lambda line: print('installer: ' + line))
    sys.exit(subprocess.call([sys.executable, str(target / 'switch2/installer.py'), *sys.argv[1:]]))


# ---------------------------------------------------------------- window
def main():
    if not (ROOT / 'Makefile.switch2').is_file():
        bootstrap()
    try:
        import tkinter as tk
        from tkinter import filedialog, messagebox, ttk
    except ImportError:
        sys.exit('installer: tkinter is missing (Linux: sudo apt install python3-tk; Homebrew: brew install python-tk). '
                 'Or build without a window: python3 switch2/build.py --game-dir "/path/to/Portal 2"')

    root = tk.Tk()
    root.title('Portal 2 for Switch 2 - installer')
    root.minsize(720, 520)
    events = queue.Queue()
    busy = tk.BooleanVar(value=False)
    game_var, sd_var, lang_var = tk.StringVar(), tk.StringVar(value=str(DEFAULT_OUTPUT)), tk.StringVar(value='english')
    donk_var, copy_game_var = tk.BooleanVar(value=False), tk.BooleanVar(value=True)
    jobs_var = tk.IntVar(value=max(1, min(os.cpu_count() or 1, 6)))

    frame = ttk.Frame(root, padding=12)
    frame.pack(fill='both', expand=True)
    frame.columnconfigure(1, weight=1)

    def pick(var, title, on_pick=None):
        path = filedialog.askdirectory(title=title)
        if path:
            var.set(path)
            if on_pick:
                on_pick()

    def game_picked():
        problem = game_problem(game_var.get())
        status.config(text=problem or 'Portal 2 folder OK.', foreground='red' if problem else 'green')
        if not problem:
            lang_menu['values'] = languages(game_var.get())

    ttk.Label(frame, text='Portal 2 folder').grid(row=0, column=0, sticky='w')
    ttk.Entry(frame, textvariable=game_var).grid(row=0, column=1, sticky='ew', padx=6)
    ttk.Button(frame, text='Browse...', command=lambda: pick(game_var, 'Portal 2 folder (Steam: Manage > Browse local files)',
                                                            game_picked)).grid(row=0, column=2)
    status = ttk.Label(frame, text='Pick the folder Steam installed Portal 2 in.', wraplength=680)
    status.grid(row=1, column=0, columnspan=3, sticky='w', pady=(2, 8))

    ttk.Label(frame, text='Output folder').grid(row=2, column=0, sticky='w')
    ttk.Entry(frame, textvariable=sd_var).grid(row=2, column=1, sticky='ew', padx=6)
    ttk.Button(frame, text='Browse...', command=lambda: pick(sd_var, 'Output folder (or the root of the SD card)')).grid(row=2, column=2)

    options = ttk.Frame(frame)
    options.grid(row=3, column=0, columnspan=3, sticky='w', pady=8)
    ttk.Label(options, text='Voices/text language').pack(side='left')
    lang_menu = ttk.Combobox(options, textvariable=lang_var, values=['english'], width=12, state='readonly')
    lang_menu.pack(side='left', padx=(4, 16))
    ttk.Checkbutton(options, text='Copy the game files (~12 GB)', variable=copy_game_var).pack(side='left')
    ttk.Checkbutton(options, text='Also portal2_donk.nro', variable=donk_var).pack(side='left', padx=12)
    ttk.Label(options, text='Parallel jobs').pack(side='left')
    ttk.Spinbox(options, from_=1, to=64, textvariable=jobs_var, width=4).pack(side='left', padx=4)

    ttk.Label(frame, wraplength=680, justify='left', text=(
        '"Install everything" does the three steps in order:\n'
        + ('   1. installs the missing build tools with devkitPro\'s MSYS2 and checks them (devkitPro itself must\n'
           '      be installed first: github.com/devkitPro/installer/releases)\n' if os.name == 'nt' else
           '   1. checks the build tools (a few seconds)\n') +
        '   2. builds portal2.nro from your game (10 minutes to an hour the first time)\n'
        '   3. copies portal2.nro and the game into the output folder, in switch/portal2/\n'
        'Then copy that switch folder to the root of your SD card.')).grid(row=4, column=0, columnspan=3, sticky='w')
    buttons = ttk.Frame(frame)
    buttons.grid(row=5, column=0, columnspan=3, sticky='w', pady=(8, 0))
    ttk.Style().configure('Main.TButton', font=('TkDefaultFont', 13, 'bold'), padding=8)
    steps_row = ttk.Frame(frame)
    steps_row.grid(row=6, column=0, columnspan=3, sticky='w', pady=(6, 0))
    ttk.Label(steps_row, text='Or one step at a time:').pack(side='left', padx=(0, 8))
    step_label = ttk.Label(frame, text='Waiting.', font=('TkDefaultFont', 12, 'bold'))
    step_label.grid(row=7, column=0, columnspan=3, sticky='w', pady=(10, 0))
    progress = ttk.Progressbar(frame, mode='indeterminate')
    progress.grid(row=8, column=0, columnspan=3, sticky='ew', pady=8)
    text = tk.Text(frame, height=16, wrap='word', state='disabled')
    text.grid(row=9, column=0, columnspan=3, sticky='nsew')
    frame.rowconfigure(9, weight=1)

    def log(line):
        events.put(('log', line))

    def run_build(extra):
        command = [sys.executable, '-u', str(ROOT / 'switch2/build.py'), '--game-dir', game_var.get(),
                   '--jobs', str(jobs_var.get()), *extra]
        log('$ ' + ' '.join(command))
        process = subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   text=True, errors='replace')
        for line in process.stdout:
            log(line.rstrip())
        if process.wait():
            raise RuntimeError('the build stopped, see the lines above')

    def task(steps):
        """Runs steps one after the other on a worker thread."""
        def work():
            try:
                for name, step in steps:
                    events.put(('step', name))
                    step()
                events.put(('done', 'Finished.'))
            except Exception as error:   # shown in the window, the worker ends
                events.put(('error', str(error)))
        if busy.get():
            return
        if not game_var.get() or game_problem(game_var.get()):
            messagebox.showerror('Portal 2 folder', game_problem(game_var.get() or '.') or 'Pick the Portal 2 folder.')
            return
        busy.set(True)
        progress.start(12)
        threading.Thread(target=work, daemon=True).start()

    def need_sd():
        if not sd_var.get():
            raise RuntimeError('Pick the output folder first.')
        Path(sd_var.get()).mkdir(parents=True, exist_ok=True)

    def copy_step():
        need_sd()
        plan = sd_plan(ROOT, game_var.get(), sd_var.get(), lang_var.get(), donk_var.get(), copy_game_var.get())
        log(f'{copy_plan(plan, log)} files copied to {Path(sd_var.get()) / "switch/portal2"}')
        install_kit(sd_var.get(), log=log)
        log(f'Ready: copy the "switch" folder of {sd_var.get()} to the root of your SD card (merge it with the '
            'switch folder already there), then start kaiHEN, open the homebrew menu from a game while '
            'holding R, then Portal 2.')

    # Windows: build.py --setup installs ounce-devkit and the portlibs through MSYS2 (no Unix shell needed)
    check = ('Step 1/3: checking the build tools...', lambda: run_build(['--setup', '--check'] if os.name == 'nt'
                                                                     else ['--check']))
    build = ('Step 2/3: building portal2.nro (10 minutes to an hour the first time)...',
             lambda: run_build(['--donk'] if donk_var.get() else []))
    copy = ('Step 3/3: copying to the output folder...', copy_step)
    def start(steps):
        if copy in steps and not sd_var.get():
            messagebox.showerror('Output folder', 'Pick the output folder first.')
            return
        last_step[0] = steps[-1]
        task(steps)

    last_step = [None]
    ttk.Button(buttons, text='Install everything (1 + 2 + 3)', style='Main.TButton',
               command=lambda: start([check, build, copy])).pack(side='left')
    for label, step in (('1. Check tools', check), ('2. Build portal2.nro', build), ('3. Copy to output folder', copy)):
        ttk.Button(steps_row, text=label, command=lambda s=step: start([s])).pack(side='left', padx=(0, 8))

    def poll():
        while not events.empty():
            kind, line = events.get()
            if kind == 'step':
                step_label.config(text=line, foreground='')
            elif kind in ('done', 'error'):
                done = ('Done: copy the switch folder of the output folder to your SD card.'
                        if last_step[0] is copy else 'Done.')
                step_label.config(text=done if kind == 'done' else 'Stopped: see the error below.',
                                  foreground='green' if kind == 'done' else 'red')
            text.config(state='normal')
            text.insert('end', line + '\n')
            text.see('end')
            text.config(state='disabled')
            if kind in ('done', 'error'):
                busy.set(False)
                progress.stop()
                if kind == 'error':
                    messagebox.showerror('Installer', line)
        root.after(100, poll)

    log('Pick the Portal 2 folder (and the output folder if you want another one), then "Install everything".\n'
        'The copy can be resumed: files already there are skipped.')
    poll()
    root.mainloop()


if __name__ == '__main__':
    main()
