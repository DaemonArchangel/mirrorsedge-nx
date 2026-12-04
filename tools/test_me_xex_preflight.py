import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("me_xex_preflight", Path(__file__).with_name("me_xex_preflight.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

def fixture(media=0x426CA5A2, version=3, title=0x45410850, offset=32):
    return b"XEX2" + struct.pack(">5I", 0,0,0,0,1) + struct.pack(">II",m.EXECUTION_ID,offset) + struct.pack(
        ">IIIIBBBBI",media,version,version,title,0,0,1,1,0)

class XexTests(unittest.TestCase):
    def check(self, data):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)/"default.xex"
            p.write_bytes(data)
            self.assertEqual(len(m.sha256(p)),64)
            return m.read_execution_id(p)
    def test_revision(self):
        self.assertTrue(self.check(fixture())["expected_revision"])
    def test_wrong_version(self):
        self.assertFalse(self.check(fixture(version=4))["expected_revision"])
    def test_wrong_title_media(self):
        self.assertFalse(self.check(fixture(title=0))["expected_revision"])
        self.assertFalse(self.check(fixture(media=0))["expected_revision"])
    def test_malformed(self):
        for data in (b"",b"XEX1"+fixture()[4:],fixture()[:-1],fixture(offset=4),fixture(offset=9999)):
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.check(data)

if __name__ == "__main__":
    unittest.main()
