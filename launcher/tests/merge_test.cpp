// MergeSettings check: g++ -std=c++17 -Isource tests/merge_test.cpp source/update.cpp -lcurl && ./a.out
#include <cassert>
#include <cstdio>
#include "update.h"
int main() {
  const std::string mine =
      "# mine\nlanguage = \"Russian\"\nmirrorsedge_coalesced_sha1 = \"aaa\"\nmirrorsedge_occlusion_small_units = 48\n"
      "my_extra = 1\n\n[input_p1]\na = \"B\"\n";
  const std::string release =
      "# release\nlanguage = \"System\"\nmirrorsedge_occlusion_small_units = 0\nnew_key = 2\n\n[input_p1]\na = \"\"\n";
  const std::string m = MergeSettings(mine, release);
  std::fputs(m.c_str(), stdout);
  assert(m.find("language = \"Russian\"") != std::string::npos);      // the player's menu choice
  assert(m.find("small_units = 0") != std::string::npos);            // the release's tuning
  assert(m.find("small_units = 48") == std::string::npos);
  assert(m.find("new_key = 2") != std::string::npos);
  assert(m.find("coalesced_sha1 = \"aaa\"") != std::string::npos);  // kept although the release has none
  assert(m.find("my_extra = 1") != std::string::npos);
  assert(m.find("a = \"B\"") != std::string::npos && m.find("a = \"\"") == std::string::npos);  // their buttons
  std::puts("ok");
}
