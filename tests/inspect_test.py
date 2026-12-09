"""Exercise the complete inspect CLI on PE fixtures without executing them."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest
PROBE = pathlib.Path(sys.argv.pop(1)).resolve()
PE_TOOL = pathlib.Path(sys.argv.pop(1)).resolve()
def minimal_pe():
    data = bytearray(1024)
    struct.pack_into('<H',data,0,0x5a4d)
    struct.pack_into('<I',data,0x3c,0x80)
    struct.pack_into('<IHHIIIHH',data,0x80,0x4550,0x8664,1,0,0,0,240,0x22)
    opt = 0x98
    struct.pack_into('<H',data,opt,0x20b)
    struct.pack_into('<I',data,opt+16,0x1000)
    struct.pack_into('<Q',data,opt+24,0x140000000)
    struct.pack_into('<II',data,opt+32,0x1000,0x200)
    struct.pack_into('<II',data,opt+56,0x2000,0x200)
    struct.pack_into('<HHQQ',data,opt+68,3,0x160,0x100000,0x1000)
    struct.pack_into('<I',data,opt+108,16)
    struct.pack_into('<8sIIIIIIHHI',data,opt+240,b'.text',1,0x1000,512,512,0,0,0,0,0x60000020)
    data[512] = 0xc3
    return data

class InspectTest(unittest.TestCase):
    def run_inspect(self, *args):
        return subprocess.run([PROBE, 'inspect', *map(str,args)], capture_output=True, text=True, encoding='utf-8', timeout=15)
    def test_minimal_fixture_and_readonly_access(self):
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / '\u00e9-fixture.exe'
            data = minimal_pe()
            path.write_bytes(data)
            result = self.run_inspect(path,'--imports','--exports')
            self.assertEqual(result.returncode,0,result.stderr)
            for expected in ['kind           exe','subsystem      3 (windows-cui)',
                             'entry rva      0x1000','.text','imports        0 functions from 0 DLLs','exports        0']:
                self.assertIn(expected,result.stdout)
            stable = subprocess.run([PE_TOOL,path], capture_output=True,text=True,encoding='utf-8',timeout=15)
            self.assertEqual(stable.returncode,0,stable.stderr)
            self.assertIn('image_base 140000000 entry 1000 size 2000 headers 200 subsystem 3 dll 0',stable.stdout)
            self.assertEqual(path.read_bytes(),data)
            self.assertEqual(list(pathlib.Path(temp).iterdir()),[path])
    def test_missing_and_malformed_inputs_report_context(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = subprocess.run([PE_TOOL,temp],capture_output=True,timeout=15)
            self.assertEqual(directory.returncode,1)
            path = pathlib.Path(temp)/'bad.exe'
            missing = self.run_inspect(path)
            self.assertEqual(missing.returncode,1)
            self.assertIn('reading',missing.stderr)
            path.write_bytes(b'not a PE file')
            malformed = self.run_inspect(path)
            self.assertEqual(malformed.returncode,1)
            self.assertIn('parsing',malformed.stderr)
            self.assertEqual(malformed.stdout,'')
    def test_invalid_cli_and_help(self):
        self.assertEqual(self.run_inspect().returncode,2)
        self.assertEqual(self.run_inspect('file.exe','--imports=true').returncode,2)
        help_result=self.run_inspect('--help')
        self.assertEqual(help_result.returncode,0)
        self.assertIn('larp inspect',help_result.stdout)
    def assert_rejected_image(self, data):
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / 'malformed.exe'
            path.write_bytes(data)
            result = self.run_inspect(path, '--imports', '--exports')
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn('parsing', result.stderr)
            self.assertEqual(result.stdout, '')
            self.assertEqual(path.read_bytes(), data)
            self.assertEqual(list(pathlib.Path(temp).iterdir()), [path])

    def test_optional_header_and_directory_bounds(self):
        for optional_size, directory_count in [(111, 0), (112, 1), (240, 17), (240, 0xffffffff)]:
            with self.subTest(optional_size=optional_size, directory_count=directory_count):
                data = minimal_pe()
                struct.pack_into('<H', data, 0x94, optional_size)
                struct.pack_into('<I', data, 0x98+108, directory_count)
                self.assert_rejected_image(data)
        self.assert_rejected_image(minimal_pe()[:0x98+239])
        for directory in [0, 1]:
            with self.subTest(outside_directory=directory):
                data = minimal_pe()
                struct.pack_into('<II', data, 0x98+112+directory*8, 0xfffffff0, 64)
                self.assert_rejected_image(data)

    def test_section_rva_overflow_and_image_bounds(self):
        for rva, virtual_size, raw_size, image_size in [
                (0xfffffff0, 32, 512, 0xffffffff),
                (0x1000, 0x1001, 512, 0x2000),
                (0x1000, 0, 512, 0x1100)]:
            with self.subTest(rva=rva, virtual_size=virtual_size):
                data = minimal_pe()
                struct.pack_into('<IIII', data, 0x98+240+8, virtual_size, rva, raw_size, 512)
                struct.pack_into('<I', data, 0x98+56, image_size)
                self.assert_rejected_image(data)

    def test_section_raw_padding_and_exact_image_boundary_are_allowed(self):
        for virtual_size, image_size in [(1, 0x1001), (0, 0x1200)]:
            with self.subTest(virtual_size=virtual_size), tempfile.TemporaryDirectory() as temp:
                data = minimal_pe()
                struct.pack_into('<I', data, 0x98+240+8, virtual_size)
                struct.pack_into('<I', data, 0x98+56, image_size)
                path = pathlib.Path(temp) / 'boundary.exe'
                path.write_bytes(data)
                result = self.run_inspect(path)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn('sections', result.stdout)

    def import_fixture(self):
        data = minimal_pe()
        struct.pack_into('<I', data, 0x98+240+8, 512)
        data[512:] = bytes(512)
        struct.pack_into('<II', data, 0x98+112+8, 0x1000, 40)
        struct.pack_into('<IIIII', data, 512, 0x1060, 0, 0, 0x1040, 0x10a0)
        data[576:587] = b'module.dll\0'
        struct.pack_into('<Q', data, 608, 0x1080)
        data[642:651] = b'Function\0'
        return data

    def export_fixture(self):
        data = minimal_pe()
        struct.pack_into('<I', data, 0x98+240+8, 512)
        data[512:] = bytes(512)
        struct.pack_into('<II', data, 0x98+112, 0x1000, 512)
        struct.pack_into('<IIHHIIIIIII', data, 512, 0,0,0,0,0,1,1,1,0x1040,0x1044,0x1048)
        struct.pack_into('<IIH', data, 576, 0x1800, 0x1080, 0)
        data[640:649] = b'Exported\0'
        return data

    def test_import_export_controls_and_unterminated_strings(self):
        for factory, symbol in [(self.import_fixture, 'Function'), (self.export_fixture, 'Exported')]:
            with self.subTest(valid=symbol), tempfile.TemporaryDirectory() as temp:
                path = pathlib.Path(temp) / 'valid.exe'
                path.write_bytes(factory())
                result = self.run_inspect(path, '--imports', '--exports')
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(symbol, result.stdout)
        for kind in ['import_dll', 'import_symbol', 'export_symbol', 'forwarder']:
            with self.subTest(unterminated=kind):
                data = self.import_fixture() if kind.startswith('import') else self.export_fixture()
                data[1008:] = b'A' * 16  # no terminator before the file-backed section ends
                if kind == 'import_dll': struct.pack_into('<I', data, 512+12, 0x11f0)
                elif kind == 'import_symbol': struct.pack_into('<Q', data, 608, 0x11ee)
                elif kind == 'export_symbol': struct.pack_into('<I', data, 580, 0x11f0)
                else: struct.pack_into('<I', data, 576, 0x11f0)
                self.assert_rejected_image(data)

    def test_overlapping_sections_keep_first_file_backed_mapping(self):
        # The released parser permits overlap; retain its first-section mapping rule.
        data = self.import_fixture()
        struct.pack_into('<H', data, 0x86, 2)
        data.extend(b'X' * 512)
        struct.pack_into('<8sIIIIIIHHI', data, 0x98+240+40,
                         b'.second',512,0x1000,512,1024,0,0,0,0,0x40000040)
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / 'overlap.exe'
            path.write_bytes(data)
            result = self.run_inspect(path, '--imports')
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('module.dll', result.stdout)
            self.assertIn('Function', result.stdout)

if __name__ == '__main__': unittest.main()
