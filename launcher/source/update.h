// Mirror's Edge launcher: its own update, from the latest release of the GitHub repository (tag launcher-v<version>,
// asset mirrorsedge-launcher.nro).
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#ifndef LAUNCHER_VERSION
#define LAUNCHER_VERSION "0.0.0"
#endif

// a > b, for dotted numbers ("1.2.10" > "1.2.9").
bool NewerVersion(const std::string& a, const std::string& b);

class Update {
 public:
  enum State { kIdle, kChecking, kUpToDate, kFound, kDownloading, kDone, kFailed };
  ~Update();
  void Check();                             // on a thread: kUpToDate, kFound or kFailed
  void Download(const std::string& self);  // on a thread: the release's NRO over `self` (kDone or kFailed)
  void Stop();  // stops a check or download and waits for its thread (before the launcher exits)
  State state() const { return state_; }
  bool busy() const { return state_ == kChecking || state_ == kDownloading; }
  std::string version() const;  // the release's, once found
  std::string message() const;  // why it failed
  uint64_t done_bytes() const { return done_; }
  uint64_t total_bytes() const { return total_; }
  static bool OnProgress(void* self, long long total, long long now);  // libcurl's progress: false stops it

 private:
  void RunCheck();
  void RunDownload(std::string self);
  void Fail(const std::string& why);

  std::thread thread_;
  std::atomic<State> state_{kIdle};
  std::atomic<bool> cancel_{false};
  std::atomic<uint64_t> done_{0}, total_{0};
  mutable std::mutex mutex_;
  std::string version_, url_, message_;
};
