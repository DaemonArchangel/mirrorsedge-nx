// Check of StrippedInterpolatorExport (app/src/me/me_shader_identity.h, run 108):
//   c++ -std=c++20 -Iapp/src/me tools/check_stripped_export.cpp -o /tmp/check_stripped_export && /tmp/check_stripped_export
// The export instruction pair is the one run 108 dumped (library form > the form D3D loads with no pixel shader).
#include "me_shader_identity.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>

int main() {
  using namespace me::native;
  std::vector<uint32_t> library{0x10011003, 0x00001200, 0xC2000000, 0xC80F8000, 0x00D0D000, 0xE2000000};
  std::vector<uint32_t> loaded{0x10011003, 0x00001200, 0xC2000000, 0xC8000000, 0x00000000, 0x02000000};
  const std::vector<int> fetches;
  const auto match = [&] {
    return VertexShaderIdentityMatches({ShaderIdentityStage::Vertex, loaded}, {ShaderIdentityStage::Vertex, library},
                                       fetches, [](int i) { return i; });
  };
  assert(match());                                    // interpolator 0 export stripped: same program
  loaded[3] = 0xC80F0000;                             // writes r0 instead: a different program
  assert(!match());
  loaded[3] = 0xC8000000;
  loaded[5] = 0x18000000;                             // vector KILLE: has an effect
  assert(!match());
  loaded[5] = 0x02000000;
  library[3] = 0xC80F803E;                            // position export stripped: never the same program
  assert(!match());
  std::puts("ok");
}
