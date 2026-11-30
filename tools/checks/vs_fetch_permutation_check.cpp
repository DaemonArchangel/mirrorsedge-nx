// Host check of VertexShaderIdentityMatchesPermuted (app/src/me/me_vertex_fetch_selection.h) with the fetch words of
// console run 20's VS word diff for library entry n8331 (D3D reordered its 8 declared fetches, ALU words identical).
//   g++ -std=c++20 -I app/src/me tools/checks/vs_fetch_permutation_check.cpp -o /tmp/vsperm && /tmp/vsperm
#include <cassert>
#include <cstdio>
#include <vector>

#include "me_vertex_fetch_selection.h"

using namespace me::native;

int main() {
  // {loaded, library} for words 15..38 (instructions 5..12).
  const uint32_t pairs[][2]{
      {0x05F83000, 0x00003000}, {0x00393A88, 0x00000688}, {0x00000003, 0}, {0x2BF80000, 0}, {0x00062447, 0x00000447},
      {0x00000006, 0}, {0x03F86000, 0x00006000}, {0x40062688, 0x00000688}, {0x00000106, 0}, {0x03F85000, 0x00005000},
      {0x4006060A, 0x00000688}, {0x00000206, 0}, {0x03F84000, 0x00004000}, {0x401F3FC1, 0x00000FC8}, {0x00000306, 0},
      {0x03F82000, 0x00004000}, {0x401F3FC1, 0x0000007F}, {0x00000306, 0}, {0x03F84000, 0x00002000},
      {0x401F323F, 0x0000023F}, {0x00000406, 0}, {0x03F82000, 0x00002000}, {0x401F307F, 0x00000FC8}, {0x00000506, 0}};
  std::vector<uint32_t> loaded(132, 0x12345678), library(132, 0x12345678);
  for (size_t i = 0; i < 24; ++i) loaded[15 + i] = pairs[i][0], library[15 + i] = pairs[i][1];
  const std::vector<uint32_t> fetches{5, 6, 7, 8, 9, 10, 11, 12};
  const auto same = [](uint32_t i) { return i; };
  const auto check = [&](const std::vector<uint32_t>& l, const std::vector<uint32_t>& f) {
    return VertexShaderIdentityMatchesPermuted({ShaderIdentityStage::Vertex, l}, {ShaderIdentityStage::Vertex, library},
                                               f, same);
  };
  assert(!VertexShaderIdentityMatches({ShaderIdentityStage::Vertex, loaded}, {ShaderIdentityStage::Vertex, library},
                                      fetches, same));
  assert(check(loaded, fetches));
  auto alu = loaded;  // An ALU word differs.
  alu[60] ^= 1;
  assert(!check(alu, fetches));
  auto twice = loaded;  // Two library fetches (r2 zw and r2 xy) find the same loaded r2 xy fetch only.
  twice[37] = 0x401F3FC1;
  assert(!check(twice, fetches));
  auto src = loaded;  // A fetch reads another source register.
  src[33] ^= 1u << 5;
  assert(!check(src, fetches));
  assert(!check(loaded, {5, 6, 7, 8, 9, 10, 11}));  // Slot 12 then is a non-declared word that differs.
  std::puts("vs_fetch_permutation_check: ok");
}
