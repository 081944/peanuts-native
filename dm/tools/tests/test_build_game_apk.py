"""Dedicated APK build variants and signing validation without invoking Gradle."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).resolve().parents[3] / 'scripts' / 'build_game_apk.py'
spec = importlib.util.spec_from_file_location('build_game_apk', SCRIPT)
builder = importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)
TITLE = '01004B10157F2000'


class GameApkBuild(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.game = self.root / 'android/games' / TITLE
        (self.game / 'assets').mkdir(parents=True)
        profile = self.root / 'dm/games' / TITLE
        profile.mkdir(parents=True)
        (profile / 'game.tsv').write_text('', encoding='utf-8')
        self.config = dict(slug='sample', label='Sample', game='/game', pack='/pack', save='/save',
                           version='1.0.0', generic_host=False)
        (self.game / 'assets/peanuts-auto.json').write_text(json.dumps(self.config), encoding='utf-8')
        self.write_config()
        for variant in ('debug', 'release'):
            folder = self.root / 'android/app/build/outputs/apk' / variant
            folder.mkdir(parents=True)
            (folder / 'sample.apk').write_bytes(variant.encode())

    def write_config(self):
        (self.game / 'config.json').write_text(json.dumps(self.config), encoding='utf-8')

    def invoke(self, *args, env=None):
        with patch.object(builder, 'REPO', self.root), patch('sys.argv', ['build_game_apk.py', '--game', TITLE, *args]), \
                patch.object(builder.os, 'environ', dict(builder.os.environ) | dict.fromkeys(('NX_SIGN_STORE', 'NX_SIGN_ALIAS', 'NX_SIGN_PASS'), '') | (env or {})), \
                patch.object(builder.subprocess, 'run') as run, contextlib.redirect_stdout(io.StringIO()):
            result = builder.main()
        return result, run

    def test_debug_uses_compiled_host_and_debug_artifact(self):
        result, run = self.invoke()
        self.assertEqual(result, 0)
        cmd = run.call_args.args[0]
        self.assertIn('assembleDebug', cmd)
        self.assertIn('-PnxGenericHost=false', cmd)
        self.assertNotIn('-PnxRelease=true', cmd)
        self.assertEqual((self.game / 'out/sample.apk').read_bytes(), b'debug')

    def test_release_requires_signing_before_gradle(self):
        with self.assertRaisesRegex(SystemExit, 'release signing requires environment variables'):
            self.invoke('--release')

    def test_release_rejects_missing_keystore(self):
        with self.assertRaisesRegex(SystemExit, 'existing keystore'):
            self.invoke('--release', env=dict(NX_SIGN_STORE=str(self.root / 'absent'),
                                             NX_SIGN_ALIAS='test', NX_SIGN_PASS='test'))

    def test_release_selects_release_artifact_without_overwriting_debug(self):
        store = self.root / 'test.keystore'
        store.write_bytes(b'synthetic fixture')
        self.invoke()
        result, run = self.invoke('--release', env=dict(NX_SIGN_STORE=str(store), NX_SIGN_ALIAS='test', NX_SIGN_PASS='test'))
        self.assertEqual(result, 0)
        cmd = run.call_args.args[0]
        self.assertIn('assembleRelease', cmd)
        self.assertIn('-PnxRelease=true', cmd)
        self.assertNotIn('test.keystore', ' '.join(cmd))
        self.assertEqual((self.game / 'out/sample-release.apk').read_bytes(), b'release')
        self.assertEqual((self.game / 'out/sample.apk').read_bytes(), b'debug')

    def test_generic_host_requires_boolean(self):
        self.config['generic_host'] = 'false'
        self.write_config()
        with self.assertRaisesRegex(SystemExit, 'generic_host must be a boolean'):
            self.invoke()

    def test_release_accepts_project_signing_configuration(self):
        folder = self.root / '.local/signing'
        folder.mkdir(parents=True)
        (folder / 'release.json').write_text('{}', encoding='utf-8')
        _, run = self.invoke('--release')
        self.assertIn('-PnxRelease=true', run.call_args.args[0])

    def test_partial_environment_does_not_mix_with_project_signing(self):
        folder = self.root / '.local/signing'
        folder.mkdir(parents=True)
        (folder / 'release.json').write_text('{}', encoding='utf-8')
        with self.assertRaisesRegex(SystemExit, 'NX_SIGN_ALIAS, NX_SIGN_PASS'):
            self.invoke('--release', env=dict(NX_SIGN_STORE='override'))


if __name__ == '__main__':
    unittest.main()
