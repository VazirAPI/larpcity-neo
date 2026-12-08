"""Black-box ZIP compatibility and collection privacy tests; no game files needed."""
import pathlib
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

PROBE = pathlib.Path(sys.argv.pop(1)).resolve()


class ZipLogsTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.bin = self.root / 'bin'
        self.bin.mkdir()
        self.env = dict(os.environ, ZIP_TEST_BIN=str(self.bin), USERNAME='Alice')
        self.env.pop('LARP_DATA_DIR', None)

    def run_zip(self):
        result = subprocess.run([PROBE, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        archives = list(self.root.rglob('*.zip'))
        self.assertEqual(len(archives), 1)
        return zipfile.ZipFile(archives[0])

    def put(self, name, content):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding='utf-8')

    def test_scoped_collection_and_redaction(self):
        self.put('logs/play.LOG', r'C:\Users\Alice\game c:/USERS/aLiCe/cache C:\Users\Alice2\keep')
        self.put('bin/logs/play.LOG', 'second log')
        self.put('options.ini', 'video=high')
        self.put('controls.ini', 'jump=A')
        self.put('data/1234/crashes.log', 'crash')
        self.put('data/1234/settings.ini', 'volume=80')
        self.put('data/1234/saves/profile.dat', 'private save')
        self.put('logs/secrets.txt', 'private')
        self.put('game/game.log', 'unrelated')
        self.put('logs/nested/other.log', 'unrelated')
        with self.run_zip() as archive:
            self.assertIsNone(archive.testzip())
            self.assertEqual(set(archive.namelist()), {'logs/play.LOG', 'bin/logs/play.LOG', 'options.ini',
                'controls.ini', 'data/1234/crashes.log', 'data/1234/settings.ini'})
            self.assertEqual(archive.read('logs/play.LOG').decode(),
                r'C:\Users\<user>\game c:/USERS/<user>/cache C:\Users\Alice2\keep')
            self.assertEqual(archive.read('bin/logs/play.LOG'), b'second log')

    def test_data_directory_override_and_unicode_filenames(self):
        self.put('external/abcd/crashes.log', 'override')
        self.put('data/ignored/crashes.log', 'wrong directory')
        self.put('logs/\u00e9.log', 'utf8')
        self.env['LARP_DATA_DIR'] = str(self.root / 'external')
        with self.run_zip() as archive:
            self.assertEqual(set(archive.namelist()), {'data/abcd/crashes.log', 'logs/\u00e9.log'})
            self.assertEqual(archive.read('data/abcd/crashes.log'), b'override')

    def test_empty_archive_is_valid(self):
        with self.run_zip() as archive:
            self.assertEqual(archive.namelist(), [])

    def test_profile_path_at_end_of_message_is_redacted(self):
        self.put('logs/play.log', r'(C:\Users\Alice), C:\Users\Alice-Smith\keep')
        with self.run_zip() as archive:
            self.assertEqual(archive.read('logs/play.log'),
                             rb'(C:\Users\<user>), C:\Users\Alice-Smith\keep')

    def test_missing_installation_does_not_create_directories(self):
        self.env['ZIP_TEST_BIN'] = str(self.root / 'missing' / 'bin')
        result = subprocess.run([PROBE, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertFalse((self.root / 'missing').exists())

    @unittest.skipUnless(os.name == 'nt', 'native executable discovery targets Windows')
    def test_native_command_uses_executable_location(self):
        executable = self.bin / PROBE.name
        shutil.copyfile(PROBE, executable)
        self.put('logs/play.log', 'native command')
        self.env.pop('ZIP_TEST_BIN')
        result = subprocess.run([executable, 'zip-logs'], env=self.env, cwd=self.temp.name,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        archives = list((self.root / 'logs').glob('*.zip'))
        self.assertEqual(len(archives), 1)
        with zipfile.ZipFile(archives[0]) as archive:
            self.assertEqual(archive.read('logs/play.log'), b'native command')

    def test_oversized_input_fails_without_partial_archive(self):
        path = self.root / 'logs' / 'large.log'
        path.parent.mkdir()
        with path.open('wb') as stream:
            stream.truncate(64 * 1024 * 1024 + 1)
        result = subprocess.run([PROBE, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn('size limit', result.stderr)
        self.assertEqual(list(self.root.rglob('*.zip')), [])

    def test_command_is_available(self):
        result = subprocess.run([PROBE, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_rejects_unexpected_arguments(self):
        result = subprocess.run([PROBE, 'zip-logs', '--output', 'elsewhere'], capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn('unexpected argument', result.stderr)


if __name__ == '__main__':
    unittest.main()
