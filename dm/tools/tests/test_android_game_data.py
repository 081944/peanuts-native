"""Portable game data: real JSON/file locks across two JVM processes, migration, and cleanup protection."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[3]
SRC = REPO / 'android/app/src/main/java/dev/nxnative/android'
TEST = REPO / 'android/app/src/jvmtest/java/dev/nxnative/android/GameDataJvmTest.java'


def json_jar():
    explicit = os.environ.get('NX_JSON_JAR')
    if explicit and Path(explicit).is_file():
        return explicit
    cache = Path(os.environ.get('GRADLE_USER_HOME', Path.home() / '.gradle')) / 'caches/modules-2/files-2.1/org.json/json'
    return next((str(p) for p in sorted(cache.glob('*/*/json-*.jar'), reverse=True)), None)


@unittest.skipUnless(shutil.which('javac') and shutil.which('java') and json_jar(), 'requires JDK and org.json jar (NX_JSON_JAR or Gradle cache)')
class GameDataJvm(unittest.TestCase):
    def test_portable_game_data(self):
        with tempfile.TemporaryDirectory() as directory:
            temp = Path(directory)
            classes = temp / 'classes'
            sources = [SRC / f'{name}.java' for name in ('GameDataFiles', 'GameSettingsFile', 'StorageScan', 'CopyPlan')]
            r = subprocess.run(['javac', '-Xlint:all', '-Werror', '-encoding', 'UTF-8', '-cp', json_jar(), '-d', str(classes), *map(str, sources), str(TEST)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            r = subprocess.run(['java', '-cp', str(classes) + os.pathsep + json_jar(), 'dev.nxnative.android.GameDataJvmTest', str(temp / 'run')], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn('ok game data', r.stdout)


if __name__ == '__main__':
    unittest.main()
