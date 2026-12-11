"""switch2/installer.py without its window: game folder checks, SD plan, resumable copy, SD kit."""
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('installer', ROOT / 'switch2/installer.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


def touch(path, data=b'x'):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


class InstallerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.game, self.repo, self.sd = base / 'Portal 2', base / 'repo', base / 'sd'
        for name in ('portal2/gameinfo.txt', 'portal2/pak01_dir.vpk', 'bin/linux32/engine.so', 'portal2/bin/linux32/client.so', 'portal2_linux',
                     'platform/a', 'update/a', 'portal2_dlc1/a', 'portal2_dlc2/a', 'portal2_french/a',
                     'portal2_dlc1_french/a', 'portal2_osx/a', 'sdk_content/a'):
            touch(self.game / name)
        touch(self.repo / 'build/switch2/portal2.nro')
        touch(self.repo / 'build/game/prep/layout.json')
        self.sd.mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def test_game_folder(self):
        self.assertIsNone(installer.game_problem(self.game))
        self.assertEqual(installer.languages(self.game), ['english', 'french'])
        (self.game / 'portal2_linux').unlink()   # the game/ copy of an SD card has no program
        self.assertIn('download_depot 620 661', installer.game_problem(self.game))
        self.assertIn('not the Portal 2 folder', installer.game_problem(self.sd))

    def test_plan_and_resumable_copy(self):
        plan = installer.sd_plan(self.repo, self.game, self.sd, 'french')
        copied = installer.copy_plan(plan, log=lambda _: None)
        target = self.sd / 'switch/portal2'
        for name in ('portal2.nro', 'prep/layout.json', 'linux/bin/linux32/engine.so', 'linux/portal2/bin/linux32/client.so',
                     'game/portal2/pak01_dir.vpk', 'game/portal2_french/a', 'game/portal2_dlc1_french/a'):
            self.assertTrue((target / name).is_file(), name)
        self.assertFalse((target / 'game/sdk_content').exists())
        self.assertFalse((target / 'game/portal2_osx').exists())
        self.assertEqual(installer.copy_plan(plan, log=lambda _: None), 0)   # second run: nothing to redo
        self.assertGreater(copied, 0)
        touch(self.game / 'platform/a', b'changed')
        self.assertEqual(installer.copy_plan(plan, log=lambda _: None), 1)
        english = installer.sd_plan(self.repo, self.game, self.sd, 'english', with_game=False)
        self.assertFalse(any((self.sd / 'switch/portal2/game') in dst.parents for _, dst in english))

    def test_missing_build_is_reported(self):
        (self.repo / 'build/switch2/portal2.nro').unlink()
        with self.assertRaises(FileNotFoundError):
            installer.copy_plan(installer.sd_plan(self.repo, self.game, self.sd), log=lambda _: None)

    def test_kit_keeps_existing_settings(self):
        data = io.BytesIO()
        with zipfile.ZipFile(data, 'w') as kit:
            kit.writestr('README.txt', 'x')
            kit.writestr('switch/portal2/env.txt', 'kit')
            kit.writestr('switch/portal2/fonts/DejaVuSans.ttf', 'font')
            kit.writestr('switch/portal2/../../evil.txt', 'no')
        touch(self.sd / 'switch/portal2/env.txt', b'mine')
        self.assertEqual(installer.install_kit(self.sd, data.getvalue(), log=lambda _: None), 1)
        self.assertEqual((self.sd / 'switch/portal2/env.txt').read_bytes(), b'mine')
        self.assertTrue((self.sd / 'switch/portal2/fonts/DejaVuSans.ttf').is_file())
        self.assertFalse((self.sd / 'README.txt').exists())
        self.assertFalse((self.sd.parent / 'evil.txt').exists())


if __name__ == '__main__':
    unittest.main()


class UpdateSourcesTest(unittest.TestCase):
    """installer.py and build.py, run alone, refresh an older ./portal2-switch2 instead of reusing it."""

    def archive(self, text):
        data = io.BytesIO()
        with zipfile.ZipFile(data, 'w') as z:
            z.writestr('portal2-switch2-abc/', '')
            z.writestr('portal2-switch2-abc/Makefile.switch2', text)
            z.writestr('portal2-switch2-abc/switch2/build.py', text)
            z.writestr('portal2-switch2-abc/../evil', 'x')
        return data.getvalue()

    def test_both_scripts(self):
        bspec = importlib.util.spec_from_file_location('build', ROOT / 'switch2/build.py')
        build = importlib.util.module_from_spec(bspec)
        bspec.loader.exec_module(build)
        for module in (installer, build):
            with tempfile.TemporaryDirectory() as tmp:
                target = Path(tmp) / 'portal2-switch2'
                quiet = lambda line: None
                self.assertTrue(module.update_sources(target, 'a' * 40, self.archive('old'), quiet))
                touch(target / 'build/switch2/portal2.nro', b'built')
                self.assertFalse(module.update_sources(target, 'a' * 40, b'not used', quiet))
                self.assertTrue(module.update_sources(target, 'b' * 40, self.archive('new'), quiet))
                self.assertEqual((target / 'switch2/build.py').read_text(), 'new')
                self.assertEqual((target / 'build/switch2/portal2.nro').read_bytes(), b'built')
                self.assertFalse((Path(tmp) / 'evil').exists())
                (target / '.git').mkdir()
                self.assertFalse(module.update_sources(target, 'c' * 40, b'not used', quiet))
