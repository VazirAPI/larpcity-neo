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
        self.env['USERPROFILE'] = r'C:\Users\Alice'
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
                r'<userprofile>\game <userprofile>/cache C:\Users\Alice2\keep')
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
                             rb'(<userprofile>), C:\Users\Alice-Smith\keep')

    def test_relocated_and_unc_profile_paths_are_redacted(self):
        self.env['USERPROFILE'] = r'D:\People\Alice'
        self.put('logs/play.log', r'D:\People\Alice\game d:/PEOPLE/aLiCe/cache D:\People\Alice2\keep')
        with self.run_zip() as archive:
            self.assertEqual(archive.read('logs/play.log'),
                             rb'<userprofile>\game <userprofile>/cache D:\People\Alice2\keep')
        for path in self.root.rglob('*.zip'): path.unlink()
        self.env['USERPROFILE'] = r'\\server\profiles\Alice'
        self.put('logs/play.log', r'\\SERVER\Profiles\Alice\game //server/profiles/alice/cache')
        with self.run_zip() as archive:
            self.assertEqual(archive.read('logs/play.log'), rb'<userprofile>\game <userprofile>/cache')

    def test_escaped_profile_path_is_redacted(self):
        self.put('logs/play.log', r'{"path":"C:\\Users\\Alice\\game"}')
        with self.run_zip() as archive:
            self.assertNotIn(b'Alice', archive.read('logs/play.log'))

    def test_missing_profile_path_refuses_export(self):
        self.env.pop('USERPROFILE', None)
        self.put('logs/play.log', 'private diagnostic')
        result = subprocess.run([PROBE, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(list(self.root.rglob('*.zip')), [])

    def test_invalid_profile_paths_refuse_export(self):
        self.put('logs/play.log', r'D:\People\Alice\game')
        for profile in ('  ', 'C:', 'relative/profile'):
            self.env['USERPROFILE'] = profile
            result = subprocess.run([PROBE, 'zip-logs'], env=self.env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 1, profile)
            self.assertEqual(list(self.root.rglob('*.zip')), [])

    def test_profile_at_sentence_end_is_redacted_without_matching_other_users(self):
        self.put('logs/play.log', r'profile=C:\Users\Alice. C:\Users\Alice.foo\keep')
        with self.run_zip() as archive:
            self.assertEqual(archive.read('logs/play.log'), rb'profile=<userprofile>. C:\Users\Alice.foo\keep')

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

    @unittest.skipUnless(os.name == 'nt', 'native executable discovery targets Windows')
    def test_native_command_redacts_escaped_profile_path(self):
        executable = self.bin / PROBE.name
        shutil.copyfile(PROBE, executable)
        self.env.pop('ZIP_TEST_BIN')
        self.put('logs/play.log', r'{"path":"C:\\Users\\Alice\\game"}')
        result = subprocess.run([executable, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        with zipfile.ZipFile(next(self.root.rglob('*.zip'))) as archive:
            self.assertNotIn(b'Alice', archive.read('logs/play.log'))

    @unittest.skipUnless(os.name == 'nt', 'Windows Unicode case mapping')
    def test_native_unicode_profile_casefold_with_different_utf8_lengths(self):
        executable = self.bin / PROBE.name
        shutil.copyfile(PROBE, executable)
        self.env.pop('ZIP_TEST_BIN')
        self.env['USERPROFILE'] = 'D:\\People\\\u023Alice'
        self.put('logs/play.log', 'D:\\People\\\u2c65lice\\game')
        result = subprocess.run([executable, 'zip-logs'], env=self.env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        with zipfile.ZipFile(next(self.root.rglob('*.zip'))) as archive:
            self.assertEqual(archive.read('logs/play.log'), rb'<userprofile>\game')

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
