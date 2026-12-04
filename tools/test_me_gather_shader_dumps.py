import tempfile
import unittest
from pathlib import Path
from me_gather_shader_dumps import gather

class GatherTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.a, self.b, self.out = [root / n for n in ("a", "b", "out")]
        for p in (self.a, self.b, self.out):
            p.mkdir()

    def test_normalization_and_identical_duplicates(self):
        (self.a / "v_abc.bin").write_bytes(b"a")
        (self.b / "vs_iabc.bin").write_bytes(b"a")
        (self.b / "p_abc.bin").write_bytes(b"b")
        (self.b / "ignored.bin").write_bytes(b"x")
        self.assertEqual(gather(self.out, [self.a, self.b]), 2)
        self.assertEqual((self.out / "vs_iabc.bin").read_bytes(), b"a")
        self.assertEqual((self.out / "ps_iabc.bin").read_bytes(), b"b")

    def test_conflict_rejected_without_copying(self):
        (self.a / "v_abc.bin").write_bytes(b"a")
        (self.b / "vs_iabc.bin").write_bytes(b"b")
        with self.assertRaisesRegex(ValueError, "conflicting"):
            gather(self.out, [self.a, self.b])
        self.assertFalse(list(self.out.iterdir()))

    def test_missing_empty_and_existing(self):
        with self.assertRaisesRegex(ValueError, "missing dump"):
            gather(self.out, [self.a / "absent"])
        with self.assertRaisesRegex(ValueError, "no recognized"):
            gather(self.out, [self.a])
        (self.a / "vs_a.bin").touch()
        with self.assertRaisesRegex(ValueError, "empty or invalid"):
            gather(self.out, [self.a])
        (self.out / "keep").write_bytes(b"x")
        with self.assertRaisesRegex(ValueError, "empty directory"):
            gather(self.out, [self.a])
        self.assertEqual((self.out / "keep").read_bytes(), b"x")
