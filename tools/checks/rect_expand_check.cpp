// Host check of ExpandRectangleShader (app/src/me/masseffect/me_rectangle_spirv.h): expands each given VS SPIR-V
// and writes the result to OUT_DIR/<n>.spv; then run spirv-val --target-env vulkan1.2 on each. Run 23: 308 of 400
// library vertex shaders expand (VertexIndex input now accepted), all valid.
//   g++ -O2 -std=c++20 -include cstring -I app/src/me/masseffect tools/checks/rect_expand_check.cpp -o /tmp/rx
//   /tmp/rx OUT_DIR out/shaders/spirv/vs_*.spv
#include <fstream>
#include <iterator>
#include <string>
#include "me_rectangle_spirv.h"
int main(int argc, char** argv) {
  for (int i = 2; i < argc; ++i) {
    std::ifstream f(argv[i], std::ios::binary);
    std::vector<char> b((std::istreambuf_iterator<char>(f)), {});
    std::vector<uint32_t> w(b.size() / 4);
    std::memcpy(w.data(), b.data(), w.size() * 4);
    auto r = me::native::ExpandRectangleShader(w);
    if (r.words.empty()) continue;
    std::ofstream(std::string(argv[1]) + "/" + std::to_string(i) + ".spv", std::ios::binary)
        .write(reinterpret_cast<const char*>(r.words.data()), r.words.size() * 4);
  }
}
