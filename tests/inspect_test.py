"""Exercise the complete inspect CLI on PE fixtures without executing them."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest
PROBE = pathlib.Path(sys.argv.pop(1)).resolve()
PE_TOOL = pathlib.Path(sys.argv.pop(1)).resolve()
class InspectTest(unittest.TestCase):
    def run_inspect(self, *args):
        return subprocess.run([PROBE, 'inspect', *map(str,args)], capture_output=True, text=True, encoding='utf-8', timeout=15)
    def test_minimal_fixture_and_readonly_access(self):
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / '\u00e9-fixture.exe'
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
if __name__ == '__main__': unittest.main()
