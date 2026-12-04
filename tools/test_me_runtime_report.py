import importlib.util
from pathlib import Path
import unittest

spec=importlib.util.spec_from_file_location("me_runtime_report",Path(__file__).with_name("me_runtime_report.py"))
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

P="[me-pacing] swap samples 300 p50 upper 34.000 ms p95 upper 34.000 ms p99 upper 35.000 ms over36 0 over50 0 over250 0 max 34.500 ms\n"
R="[native] ring thread: 32.00 ms of work per Swap (16.00 us per draw, 2000 draws per Swap; Draw/Copy 11.00 us per draw, the rest 5.00 us per draw), 1.00 ms per Swap waiting for the game (WAIT_REG_MEM)\n"
S="[native] ring split (banjo_ring_decoder on): the executor (ring thread) 30.00 ms of work per Swap (15.00 us per draw); the decoder 12.00 ms per Swap (the line above), of it 2.00 waiting for the executor's answers\n"

class RuntimeTests(unittest.TestCase):
    def test_good(self):
        x=m.summarize((P+R+S)*6,0,6,0,6,0,6)
        self.assertTrue(x["pacing"]["pacing_screen_pass"])
        self.assertEqual(x["ring"]["mean_window_work_ms"],32)
        self.assertEqual(x["split"]["mean_window_executor_ms"],30)
    def test_hitch(self):
        x=m.summarize(P*5+P.replace("over36 0 over50 0","over36 1 over50 1").replace("max 34.500","max 70.000")+R,0,6,0,1)
        self.assertFalse(x["pacing"]["pacing_screen_pass"])
    def test_bad_counts(self):
        x=m.summarize(P*5+P.replace("over250 0","over250 1")+R,0,6,0,1)
        self.assertEqual(x["pacing"]["valid"],5)
        self.assertFalse(x["pacing"]["pacing_screen_pass"])
    def test_missing(self):
        x=m.summarize(P*5,0,6,0,1)
        self.assertFalse(x["pacing"]["pacing_screen_pass"])
        self.assertFalse(x["ring"]["complete"])
    def test_skip_and_independence(self):
        x=m.summarize(P*7+R+S,1,6,0,1,0,1)
        self.assertTrue(x["pacing"]["pacing_screen_pass"])
        self.assertEqual(x["ring"]["selected"],1)
        self.assertEqual(x["split"]["selected"],1)
    def test_p99(self):
        p=P.replace("p99 upper 35.000","p99 upper 40.000").replace("max 34.500","max 41.000")
        self.assertFalse(m.summarize(p*6+R,0,6,0,1)["pacing"]["pacing_screen_pass"])

if __name__=="__main__":
    unittest.main()
