#!/usr/bin/env python3
"""Summarize selected runtime-log windows. Swap and ring streams are independent."""
import argparse
import json
import math
import re
from pathlib import Path

NUMBER = r"(\d+(?:\.\d+)?)"
PACING = re.compile(r"\[me-pacing\] swap samples (\d+) p50 upper "+NUMBER+
                    r" ms p95 upper "+NUMBER+r" ms p99 upper "+NUMBER+
                    r" ms over36 (\d+) over50 (\d+) over250 (\d+) max "+NUMBER+r" ms")
RING = re.compile(r"\[native\] ring thread: "+NUMBER+r" ms of work per Swap \("+NUMBER+
                  r" us per draw, (\d+) draws per Swap; Draw/Copy "+NUMBER+
                  r" us per draw, the rest "+NUMBER+r" us per draw\), "+NUMBER+r" ms per Swap waiting")
SPLIT = re.compile(r"\[native\] ring split \(banjo_ring_decoder [^)]*\): the executor \(ring thread\) "+
                   NUMBER+r" ms of work per Swap \("+NUMBER+r" us per draw\); the decoder "+NUMBER+
                   r" ms per Swap \(the line above\), of it "+NUMBER+r" waiting")

def parse(text):
    pacing = [dict(samples=int(n), p50_ms=float(p50), p95_ms=float(p95), p99_ms=float(p99),
                   over36=int(a), over50=int(b), over250=int(c), max_ms=float(mx))
              for n,p50,p95,p99,a,b,c,mx in PACING.findall(text)]
    ring = [dict(work_ms=float(w), us_per_draw=float(u), draws_per_swap=int(n),
                 draw_copy_us=float(d), other_us=float(o), wait_ms=float(t))
            for w,u,n,d,o,t in RING.findall(text)]
    split = [dict(executor_ms=float(e), executor_us_per_draw=float(u), decoder_ms=float(d),
                  decoder_wait_ms=float(w)) for e,u,d,w in SPLIT.findall(text)]
    return pacing,ring,split

def summarize(text, pacing_skip, pacing_count, ring_skip, ring_count, split_skip=0, split_count=0):
    p,r,s = parse(text)
    p = p[pacing_skip:pacing_skip+pacing_count]
    r = r[ring_skip:ring_skip+ring_count]
    s = s[split_skip:split_skip+split_count]
    valid_p = [x for x in p if x["samples"] > 0 and
               0 <= x["over250"] <= x["over50"] <= x["over36"] <= x["samples"] and
               0 <= x["p50_ms"] <= x["p95_ms"] <= x["p99_ms"] <= math.ceil(x["max_ms"])]
    n = sum(x["samples"] for x in valid_p)
    worst_p99 = max((x["p99_ms"] for x in valid_p), default=None)
    worst_max = max((x["max_ms"] for x in valid_p), default=None)
    # This is an intentionally conservative per-window screen, not a pooled percentile.
    complete = len(p)==pacing_count and len(valid_p)==pacing_count
    def average(xs,key):
        return round(sum(x[key] for x in xs)/len(xs),3) if xs else None
    def worst(xs,key):
        return max((x[key] for x in xs),default=None)
    return {
        "pacing": {"selected":len(p),"valid":len(valid_p),"samples":n,
                   "worst_window_p99_upper_ms":worst_p99,"worst_interval_ms":worst_max,
                   "over36":sum(x["over36"] for x in valid_p),
                   "over50":sum(x["over50"] for x in valid_p),
                   "over250":sum(x["over250"] for x in valid_p),
                   "pacing_screen_pass":bool(complete and n>=1800 and worst_p99 is not None and
                                             worst_p99<=35 and not any(x["over50"] for x in valid_p)),
                   "windows":p},
        "ring":{"selected":len(r),"complete":len(r)==ring_count and ring_count>0,
                "mean_window_work_ms":average(r,"work_ms"),"worst_window_work_ms":worst(r,"work_ms"),
                "mean_window_us_per_draw":average(r,"us_per_draw"),
                "mean_window_draws_per_swap":average(r,"draws_per_swap"),
                "mean_window_draw_copy_us":average(r,"draw_copy_us"),
                "mean_window_other_us":average(r,"other_us"),"windows":r},
        "split":{"selected":len(s),"complete":len(s)==split_count and split_count>0,
                 "mean_window_executor_ms":average(s,"executor_ms"),
                 "mean_window_decoder_ms":average(s,"decoder_ms"),
                 "mean_window_decoder_wait_ms":average(s,"decoder_wait_ms"),"windows":s},
        "caveat":"Independently select matching gameplay intervals. These are window summaries, not aligned samples, pooled percentiles, GPU timings or physical display cadence. Check clocks in rex_profile.log separately."
    }

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("log",type=Path)
    for name in ("pacing","ring"):
        ap.add_argument("--"+name+"-skip",type=int,required=True)
        ap.add_argument("--"+name+"-count",type=int,required=True)
    ap.add_argument("--split-skip",type=int,default=0)
    ap.add_argument("--split-count",type=int,default=0)
    ap.add_argument("--require-pacing-pass",action="store_true")
    a=ap.parse_args()
    if min(a.pacing_skip,a.ring_skip,a.split_skip,a.split_count)<0 or min(a.pacing_count,a.ring_count)<=0:
        ap.error("invalid window selection")
    result=summarize(a.log.read_text(encoding="utf-8",errors="replace"),a.pacing_skip,a.pacing_count,
                     a.ring_skip,a.ring_count,a.split_skip,a.split_count)
    print(json.dumps(result,indent=2,allow_nan=False))
    return int(a.require_pacing_pass and not result["pacing"]["pacing_screen_pass"])

if __name__=="__main__":
    raise SystemExit(main())
