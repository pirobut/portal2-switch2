"""switch2/build.py --setup (Windows) with a fake devkitPro: MSYS2 bash gets pacman + ounce-devkit's install.sh."""
import importlib.util
import io
import os
from pathlib import Path
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('build', ROOT / 'switch2/build.py')
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class SetupTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dkp = Path(self.tmp.name) / 'devkitPro'

    def tearDown(self):
        self.tmp.cleanup()

    def test_script_installs_ounce_only_when_missing(self):
        script = build.msys_setup_script('C:/x/ounce-install.sh', have_ounce=False)
        self.assertIn('pacman -Sy --needed --noconfirm curl make devkitA64 switch-tools switch-sdl2', script)
        self.assertIn("sh \"$(cygpath -u 'C:/x/ounce-install.sh')\"", script)
        self.assertNotIn('install.sh', build.msys_setup_script('C:/x/ounce-install.sh', have_ounce=True))

    def test_no_devkitpro_says_how_to_get_it(self):
        with self.assertRaises(SystemExit) as stop:
            build.windows_setup(str(self.dkp), None)
        self.assertIn('devkitPro/installer', str(stop.exception))

    def test_runs_msys_bash_then_winget_for_llvm(self):
        bash = self.dkp / 'msys2/usr/bin/bash.exe'
        bash.parent.mkdir(parents=True)
        bash.touch()
        calls = []

        def call(command, env=None):
            calls.append(command)
            return 0

        missing_llvm = mock.Mock(side_effect=SystemExit('no llvm'))
        with mock.patch.object(build, 'ROOT', Path(self.tmp.name)), \
             mock.patch.object(build.subprocess, 'call', call), \
             mock.patch.object(build, 'llvm', missing_llvm), \
             mock.patch.object(build.shutil, 'which', lambda name: 'C:/winget.exe' if name == 'winget' else None), \
             mock.patch('urllib.request.urlopen', return_value=io.BytesIO(b'#!/bin/sh\n')), \
             mock.patch('sys.stdout', io.StringIO()):
            build.windows_setup(str(self.dkp), None)
        self.assertEqual(calls[0][:2], [str(bash), '-lc'])
        self.assertIn('ounce-install.sh', calls[0][2])
        self.assertTrue((Path(self.tmp.name) / 'build/toolbin/ounce-install.sh').is_file())
        self.assertEqual(calls[1][:5], ['C:/winget.exe', 'install', '-e', '--id', 'LLVM.LLVM'])

    def test_pacman_failure_stops(self):
        bash = self.dkp / 'msys2/usr/bin/bash.exe'
        bash.parent.mkdir(parents=True)
        bash.touch()
        (self.dkp / 'libounce').mkdir()
        (self.dkp / 'libounce/switch2_rules').touch()
        with mock.patch.object(build.subprocess, 'call', return_value=1), mock.patch('sys.stdout', io.StringIO()):
            with self.assertRaises(SystemExit) as stop:
                build.windows_setup(str(self.dkp), None)
        self.assertIn('pacman failed', str(stop.exception))


if __name__ == '__main__':
    unittest.main()
