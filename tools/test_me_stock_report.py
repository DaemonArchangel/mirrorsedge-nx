import importlib.util
import pathlib
import unittest

spec = importlib.util.spec_from_file_location("me_stock_report", pathlib.Path(__file__).with_name("me_stock_report.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

def window(fps=30, mode="normal", clocks="1020.0,460.8,1600.0", seconds=10):
    line = f"==== {seconds:.1f} s | mode: {mode} | game {fps:.1f} fps | CPU total 240% | faults/s:\n"
    line += "     audio: 10 client blocks mixed, 0 requests without data,\n"
    if clocks:
        a,b,c = clocks.split(",")
        line += f"     clocks: CPU {a} MHz, GPU {b} MHz, memory {c} MHz | process cores 4\n"
    return line

class ReportTests(unittest.TestCase):
    def report(self, text, skip=0, limit=6):
        return m.summarize(m.parse(text), [1020,460.8,1600], skip, limit)
    def test_pass(self):
        r = self.report(window(mode="startup", seconds=0.1)+window()*6)
        self.assertTrue(r["window_screen_pass"])
        self.assertEqual(r["weighted_fps"],30)
    def test_slow(self):
        self.assertFalse(self.report(window()*5+window(fps=24))["window_screen_pass"])
    def test_invalid(self):
        for bad in (window(clocks=None), window(clocks="1224,614,2333"), window(mode="no draws")):
            self.assertFalse(self.report(window()*5+bad)["window_screen_pass"])
    def test_insufficient(self):
        self.assertFalse(self.report(window()*5)["window_screen_pass"])
        self.assertFalse(self.report("")["window_screen_pass"])
    def test_skip(self):
        self.assertTrue(self.report(window(fps=10)+window()*6, skip=1)["window_screen_pass"])
    def test_weighting(self):
        r = self.report(window(fps=20,seconds=20)+window(fps=30)*5)
        self.assertAlmostEqual(r["weighted_fps"],27.143,places=3)
    def test_truncated(self):
        self.assertFalse(self.report(window()*5+window().split("     audio:")[0])["window_screen_pass"])

if __name__ == "__main__":
    unittest.main()
