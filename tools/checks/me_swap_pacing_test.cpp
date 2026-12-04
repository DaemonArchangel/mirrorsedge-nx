#include "me/me_swap_pacing.h"
#include <cassert>
int main() {
  me::perf::SwapPacing p;
  assert(p.PercentileUpperUs(99) == 0);
  for (int i=0; i<98; ++i) p.Add(33333);
  p.Add(36001);
  p.Add(250001);
  assert(p.count == 100 && p.over36 == 2 && p.over50 == 1 && p.overflow == 1);
  assert(p.PercentileUpperUs(50) == 34000);
  assert(p.PercentileUpperUs(99) == 37000);
  assert(p.PercentileUpperUs(100) == 250001);
  assert(p.PercentileUpperUs(101) == 0);
  p = {};
  p.Add(0); p.Add(36000); p.Add(50000); p.Add(250000);
  assert(p.count == 4 && p.over36 == 2 && p.over50 == 1 && p.overflow == 0);
  assert(p.PercentileUpperUs(100) == 250000);
  p = {};
  p.Add(UINT64_MAX);
  assert(p.overflow == 1 && p.PercentileUpperUs(99) == UINT64_MAX);
}
