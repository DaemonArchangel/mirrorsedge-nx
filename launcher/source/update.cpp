// Mirror's Edge launcher: its own update and the game's (update.h).
// The launcher: GitHub answers the latest release's download URL with a redirect to /releases/download/<tag>/<asset>,
// so the tag gives the version without the API. On the Switch libcurl uses the system's TLS service, which checks the
// certificates against the console's own store.
// The game: the same release carries manifest.txt ("version <build>", then "file <size> <path>" lines, paths in
// switch/mirrorsedge-nx/, each also the name of a release asset) and those files.
#include "update.h"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <sstream>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace {

constexpr const char* kLatest =
    "https://github.com/DaemonArchangel/mirrorsedge-nx/releases/latest/download/mirrorsedge-launcher.nro";
constexpr const char* kGameLatest =
    "https://github.com/DaemonArchangel/mirrorsedge-nx/releases/latest/download/manifest.txt";
constexpr const char* kTagPath = "https://github.com/DaemonArchangel/mirrorsedge-nx/releases/download/launcher-v";
constexpr const char* kBuildFile = "game_build.txt";  // in the game's folder: the build there

int Progress(void* p, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t);

CURL* Easy(const std::string& url, void* progress) {
  CURL* c = curl_easy_init();
  if (!c) return nullptr;
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_USERAGENT, "mirrorsedge-launcher/" LAUNCHER_VERSION);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);  // nothing for 30 s: stop
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);  // the progress call also stops a transfer on Cancel
  curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, Progress);
  curl_easy_setopt(c, CURLOPT_XFERINFODATA, progress);
  return c;
}

// An NRO: "NRO0" at 0x10 and the file at least as long as the size at 0x18 says.
bool LooksLikeNro(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  unsigned char h[0x1C] = {};
  const bool read = std::fread(h, 1, sizeof(h), f) == sizeof(h);
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::fclose(f);
  const uint32_t want = uint32_t(h[0x18]) | uint32_t(h[0x19]) << 8 | uint32_t(h[0x1A]) << 16 | uint32_t(h[0x1B]) << 24;
  return read && std::memcmp(h + 0x10, "NRO0", 4) == 0 && want > 0 && size >= long(want);
}

int Progress(void* p, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t) {
  return Update::OnProgress(p, total, now) ? 0 : 1;
}

// Not online: why (a name lookup or a connection without a network can take a while to give up).
std::string Offline() {
#ifdef __SWITCH__
  NifmInternetConnectionStatus status = NifmInternetConnectionStatus_ConnectingUnknown1;
  if (R_FAILED(nifmInitialize(NifmServiceType_User))) return "no network service";
  const bool online = R_SUCCEEDED(nifmGetInternetConnectionStatus(nullptr, nullptr, &status)) &&
                      status == NifmInternetConnectionStatus_Connected;
  nifmExit();
  if (!online) return "not connected to the internet";
#endif
  return "";
}

size_t Append(char* data, size_t size, size_t n, void* out) {
  std::string& s = *static_cast<std::string*>(out);
  if (s.size() + size * n > (1 << 20)) return 0;  // a manifest is small: more is not one
  s.append(data, size * n);
  return size * n;
}

// A path the manifest may name: relative, inside the game's folder, plain characters only.
bool SafePath(const std::string& p) {
  if (p.empty() || p.size() > 200 || p.front() == '/' || p.back() == '/') return false;
  for (const char c : p)
    if (!std::isalnum(static_cast<unsigned char>(c)) && !std::strchr("._-/", c)) return false;
  std::stringstream parts(p);
  for (std::string part; std::getline(parts, part, '/');)
    if (part.empty() || part == "." || part == "..") return false;
  return true;
}

std::string FirstLine(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return "";
  char line[128] = {};
  const bool got = std::fgets(line, sizeof(line), f) != nullptr;
  std::fclose(f);
  std::string s = got ? line : "";
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

uint64_t FileSize(const std::string& path) {
  std::error_code ec;
  const auto n = std::filesystem::file_size(path, ec);
  return ec ? UINT64_MAX : uint64_t(n);
}

std::string ReadAll(const std::string& path) {
  std::string s;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) s.append(buf, n);
    std::fclose(f);
  }
  return s;
}

// "key = value" -> key (empty for comments, blank lines and sections).
std::string KeyOf(const std::string& line) {
  const size_t a = line.find_first_not_of(" \t");
  if (a == std::string::npos || line[a] == '#' || line[a] == '[') return "";
  const size_t eq = line.find('=', a);
  if (eq == std::string::npos) return "";
  size_t b = eq;
  while (b > a && (line[b - 1] == ' ' || line[b - 1] == '\t')) --b;
  return line.substr(a, b - a);
}

bool PlayersKey(const std::string& k) {
  static const char* const kMenu[] = {"language", "frame_cap", "banjo_renut_render_height_handheld",
                                      "banjo_renut_render_height_docked", "banjo_renut_dynamic_resolution_handheld",
                                      "banjo_renut_dynamic_resolution_docked", "banjo_renut_smaa", "msaa_level",
                                      "four_core_mode", "mirrorsedge_coalesced_sha1"};
  if (k.rfind("input_", 0) == 0 || k.rfind("menu_", 0) == 0) return true;
  for (const char* m : kMenu)
    if (k == m) return true;
  return false;
}

// The top-level lines and the [section] part (from the first section header on).
std::pair<std::vector<std::string>, std::string> Split(const std::string& text) {
  std::vector<std::string> top;
  std::string sections;
  std::stringstream in(text);
  bool in_sections = false;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t a = line.find_first_not_of(" \t");
    if (!in_sections && a != std::string::npos && line[a] == '[') in_sections = true;
    if (in_sections) sections += line + "\n";
    else top.push_back(line);
  }
  return {top, sections};
}

}  // namespace

std::string MergeSettings(const std::string& mine, const std::string& release) {
  const auto [my_top, my_sections] = Split(mine);
  const auto [new_top, new_sections] = Split(release);
  std::vector<std::pair<std::string, std::string>> my_keys;  // in the player's order
  for (const std::string& l : my_top)
    if (const std::string k = KeyOf(l); !k.empty()) my_keys.emplace_back(k, l);
  auto my_line = [&](const std::string& k) -> const std::string* {
    for (const auto& [key, line] : my_keys)
      if (key == k) return &line;
    return nullptr;
  };
  std::string out;
  std::vector<std::string> set;
  for (const std::string& l : new_top) {
    const std::string k = KeyOf(l);
    if (!k.empty()) set.push_back(k);
    const std::string* m = k.empty() || !PlayersKey(k) ? nullptr : my_line(k);
    out += (m ? *m : l) + "\n";
  }
  bool header = false;
  for (const auto& [key, line] : my_keys) {
    if (std::find(set.begin(), set.end(), key) != set.end()) continue;
    if (!header) out += "\n# Yours, kept by the launcher's update:\n";
    header = true;
    out += line + "\n";
  }
  const std::string& sections = my_sections.empty() ? new_sections : my_sections;
  if (!sections.empty()) out += "\n" + sections;
  return out;
}

bool Update::OnProgress(void* self, long long total, long long now) {
  Update* u = static_cast<Update*>(self);
  if (total > 0 && u->kind_ == kLauncher) u->total_ = uint64_t(total);  // the game's total is the manifest's
  u->done_ = u->base_ + uint64_t(now);
  return !u->cancel_;
}

bool NewerVersion(const std::string& a, const std::string& b) {
  unsigned x[3] = {}, y[3] = {};
  std::sscanf(a.c_str(), "%u.%u.%u", &x[0], &x[1], &x[2]);
  std::sscanf(b.c_str(), "%u.%u.%u", &y[0], &y[1], &y[2]);
  return std::lexicographical_compare(y, y + 3, x, x + 3);
}

Update::~Update() { Stop(); }

void Update::Stop() {
  cancel_ = true;
  if (thread_.joinable()) thread_.join();
}

std::string Update::version() const {
  std::lock_guard<std::mutex> l(mutex_);
  return version_;
}

std::string Update::message() const {
  std::lock_guard<std::mutex> l(mutex_);
  return message_;
}

void Update::Fail(const std::string& why) {
  {
    std::lock_guard<std::mutex> l(mutex_);
    message_ = why;
  }
  state_ = kFailed;
}

void Update::Check(const std::string& dir) {
  if (busy()) return;
  if (thread_.joinable()) thread_.join();
  cancel_ = false;
  dir_ = dir;
  state_ = kChecking;
  thread_ = std::thread(kind_ == kGame ? &Update::RunGameCheck : &Update::RunCheck, this);
}

void Update::RunCheck() {
  if (const std::string why = Offline(); !why.empty()) return Fail(why);
  CURL* c = Easy(kLatest, this);
  if (!c) return Fail("no network library");
  curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
  const CURLcode r = curl_easy_perform(c);
  long code = 0;
  char* location = nullptr;
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_getinfo(c, CURLINFO_REDIRECT_URL, &location);
  const std::string url = location ? location : "";
  curl_easy_cleanup(c);
  if (code == 404) {  // no release yet
    std::lock_guard<std::mutex> l(mutex_);
    version_ = LAUNCHER_VERSION;
    state_ = kUpToDate;
    return;
  }
  if (r != CURLE_OK) return Fail(curl_easy_strerror(r));
  const size_t at = url.find(kTagPath);
  if (at != 0) return Fail("unexpected answer from GitHub");
  const size_t from = at + std::strlen(kTagPath), to = url.find('/', from);
  std::lock_guard<std::mutex> l(mutex_);
  version_ = url.substr(from, to == std::string::npos ? std::string::npos : to - from);
  url_ = url;
  state_ = NewerVersion(version_, LAUNCHER_VERSION) ? kFound : kUpToDate;
}

// The latest release's manifest: kFound when its build is not the one in dir_. The release is pinned by its tag (the
// redirect of the latest download), so every file comes from the same one.
void Update::RunGameCheck() {
  if (const std::string why = Offline(); !why.empty()) return Fail(why);
  std::string base;
  {
    CURL* c = Easy(kGameLatest, this);
    if (!c) return Fail("no network library");
    curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
    const CURLcode r = curl_easy_perform(c);
    long code = 0;
    char* location = nullptr;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_getinfo(c, CURLINFO_REDIRECT_URL, &location);
    base = location ? location : "";
    curl_easy_cleanup(c);
    if (code == 404) return Fail("no game build in the latest release");
    if (r != CURLE_OK) return Fail(curl_easy_strerror(r));
    const size_t slash = base.rfind('/');
    if (base.find(kTagPath) != 0 || slash == std::string::npos)
      return Fail("unexpected answer from GitHub");
    base.resize(slash + 1);
  }
  std::string text;
  CURL* c = Easy(base + "manifest.txt", this);
  if (!c) return Fail("no network library");
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);  // GitHub serves assets from another host
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, Append);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &text);
  const CURLcode r = curl_easy_perform(c);
  curl_easy_cleanup(c);
  if (r != CURLE_OK) return Fail(std::string("manifest.txt: ") + curl_easy_strerror(r));
  std::string version;
  std::vector<std::pair<std::string, uint64_t>> files;
  uint64_t total = 0;
  std::stringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("version ", 0) == 0) {
      version = line.substr(8);
      continue;
    }
    unsigned long long size = 0;
    char path[256] = {};
    if (std::sscanf(line.c_str(), "file %llu %255s", &size, path) != 2) continue;
    if (!SafePath(path) || std::strchr(path, '/') || std::string(path) == kBuildFile || size > (8ull << 30))
      return Fail(std::string("the release lists a file the launcher won't write: ") + path);
    files.emplace_back(path, uint64_t(size));
    total += size;
  }
  if (version.empty() || version.size() > 64 || files.empty()) return Fail("the release's manifest.txt is empty");
  const bool same = FirstLine(dir_ + kBuildFile) == version;
  std::lock_guard<std::mutex> l(mutex_);
  version_ = version, url_ = base, files_ = files;
  total_ = total;
  state_ = same ? kUpToDate : kFound;
}

void Update::Download(const std::string& self) {
  if (state_ != kFound) return;
  if (thread_.joinable()) thread_.join();
  cancel_ = false;
  done_ = base_ = 0;
  if (kind_ == kLauncher) total_ = 0;
  state_ = kDownloading;
  thread_ = std::thread(&Update::RunDownload, this, self);
}

// The release's NRO into <self>.new, checked, then put in place of <self> (the old one is <self>.old until the new one
// is there). The running launcher is in memory: hbloader read the whole file, and main closed romfs.
void Update::RunDownload(std::string self) {
  if (kind_ == kGame) return RunGameDownload();
  std::string url;
  {
    std::lock_guard<std::mutex> l(mutex_);
    url = url_;
  }
  const std::string part = self + ".new", old = self + ".old";
  FILE* f = std::fopen(part.c_str(), "wb");
  if (!f) return Fail("can't write " + part);
  std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
  CURL* c = Easy(url, this);
  if (!c) {
    std::fclose(f);
    std::remove(part.c_str());
    return Fail("no network library");
  }
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, f);  // libcurl's own writer is fwrite
  const CURLcode r = curl_easy_perform(c);
  curl_easy_cleanup(c);
  const bool closed = std::fclose(f) == 0;
  if (r != CURLE_OK || !closed) {
    std::remove(part.c_str());
    return Fail(cancel_ ? "stopped" : r != CURLE_OK ? curl_easy_strerror(r) : "can't write " + part);
  }
  if (!LooksLikeNro(part)) {
    std::remove(part.c_str());
    return Fail("the download is not an NRO");
  }
  std::remove(old.c_str());
  if (std::rename(self.c_str(), old.c_str()) != 0) {
    std::remove(part.c_str());
    return Fail("can't move " + self);
  }
  if (std::rename(part.c_str(), self.c_str()) != 0) {
    std::rename(old.c_str(), self.c_str());
    return Fail("can't put the new launcher in place");
  }
  std::remove(old.c_str());
  state_ = kDone;
}

// Every file of the build into <file>.new, each checked; only when all are there do they replace the old ones
// (<file>.old until its new one is in place), and game_build.txt says which build it is. A stop or a failure leaves
// the old build as it was.
void Update::RunGameDownload() {
  std::string base;
  std::vector<std::pair<std::string, uint64_t>> files;
  {
    std::lock_guard<std::mutex> l(mutex_);
    base = url_, files = files_;
  }
  auto drop = [&](size_t n) {
    for (size_t i = 0; i < n && i < files.size(); ++i) std::remove((dir_ + files[i].first + ".new").c_str());
  };
  uint64_t before = 0;
  for (size_t i = 0; i < files.size(); ++i) {
    const auto& [path, size] = files[i];
    const std::string part = dir_ + path + ".new";
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(part).parent_path(), ec);
    FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) {
      drop(i);
      return Fail("can't write " + part);
    }
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
    CURL* c = Easy(base + path, this);
    if (!c) {
      std::fclose(f);
      drop(i + 1);
      return Fail("no network library");
    }
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    base_ = before;
    const CURLcode r = curl_easy_perform(c);
    curl_easy_cleanup(c);
    const bool closed = std::fclose(f) == 0;
    if (r != CURLE_OK || !closed) {
      drop(i + 1);
      return Fail(cancel_ ? "stopped" : r != CURLE_OK ? path + ": " + curl_easy_strerror(r) : "can't write " + part);
    }
    if (FileSize(part) != size) {
      drop(i + 1);
      return Fail(path + " came in at another size than the release listed");
    }
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".nro") == 0 && !LooksLikeNro(part)) {
      drop(i + 1);
      return Fail(path + " is not an NRO");
    }
    before += size;
  }
  for (const auto& [path, size] : files) {
    const std::string to = dir_ + path, part = to + ".new", old = to + ".old";
    std::remove(old.c_str());
    const bool had = FileSize(to) != UINT64_MAX;
    if (had && path == "mirrorsedge.toml") {  // the player's choices stay (MergeSettings)
      const std::string merged = MergeSettings(ReadAll(to), ReadAll(part));
      FILE* f = std::fopen(part.c_str(), "wb");
      const bool wrote = f && std::fwrite(merged.data(), 1, merged.size(), f) == merged.size();
      if (!f || std::fclose(f) != 0 || !wrote) return Fail("can't write " + part);
    }
    if (had && std::rename(to.c_str(), old.c_str()) != 0) return Fail("can't move " + to);
    if (std::rename(part.c_str(), to.c_str()) != 0) {
      if (had) std::rename(old.c_str(), to.c_str());
      return Fail("can't put " + to + " in place");
    }
    std::remove(old.c_str());
  }
  std::string version;
  {
    std::lock_guard<std::mutex> l(mutex_);
    version = version_;
  }
  FILE* f = std::fopen((dir_ + kBuildFile).c_str(), "wb");
  const bool wrote = f && std::fprintf(f, "%s\n", version.c_str()) > 0;
  if (!f || std::fclose(f) != 0 || !wrote) return Fail("can't write " + dir_ + kBuildFile);
  state_ = kDone;
}
