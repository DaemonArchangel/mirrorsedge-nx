// Mirror's Edge launcher: its own update (update.h). GitHub answers the latest release's download URL with a redirect
// to /releases/download/<tag>/<asset>: the tag gives the version without the API. On the Switch libcurl uses the
// system's TLS service, which checks the certificates against the console's own store.
#include "update.h"

#include <curl/curl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace {

constexpr const char* kLatest =
    "https://github.com/etonedemid/mirrorsedge-nx/releases/latest/download/mirrorsedge-launcher.nro";
constexpr const char* kTagPath = "/releases/download/launcher-v";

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

}  // namespace

namespace {
int Progress(void* p, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t) {
  return Update::OnProgress(p, total, now) ? 0 : 1;
}
}  // namespace

bool Update::OnProgress(void* self, long long total, long long now) {
  Update* u = static_cast<Update*>(self);
  if (total > 0) u->total_ = uint64_t(total);
  u->done_ = uint64_t(now);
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

void Update::Check() {
  if (busy()) return;
  if (thread_.joinable()) thread_.join();
  cancel_ = false;
  state_ = kChecking;
  thread_ = std::thread(&Update::RunCheck, this);
}

void Update::RunCheck() {
#ifdef __SWITCH__
  // Offline: say so at once (a name lookup without a network can take a while to give up).
  NifmInternetConnectionStatus status = NifmInternetConnectionStatus_ConnectingUnknown1;
  if (R_FAILED(nifmInitialize(NifmServiceType_User))) return Fail("no network service");
  const bool online = R_SUCCEEDED(nifmGetInternetConnectionStatus(nullptr, nullptr, &status)) &&
                      status == NifmInternetConnectionStatus_Connected;
  nifmExit();
  if (!online) return Fail("not connected to the internet");
#endif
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
  if (at == std::string::npos) return Fail("unexpected answer from GitHub");
  const size_t from = at + std::strlen(kTagPath), to = url.find('/', from);
  std::lock_guard<std::mutex> l(mutex_);
  version_ = url.substr(from, to == std::string::npos ? std::string::npos : to - from);
  url_ = url;
  state_ = NewerVersion(version_, LAUNCHER_VERSION) ? kFound : kUpToDate;
}

void Update::Download(const std::string& self) {
  if (state_ != kFound) return;
  if (thread_.joinable()) thread_.join();
  cancel_ = false;
  done_ = total_ = 0;
  state_ = kDownloading;
  thread_ = std::thread(&Update::RunDownload, this, self);
}

// The release's NRO into <self>.new, checked, then put in place of <self> (the old one is <self>.old until the new one
// is there). The running launcher is in memory: hbloader read the whole file, and main closed romfs.
void Update::RunDownload(std::string self) {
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
