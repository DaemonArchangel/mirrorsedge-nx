// Mirror's Edge launcher: its own update, from the latest release of the GitHub repository (tag launcher-v<version>,
// asset mirrorsedge-launcher.nro), and the game's, from the player's PC on the same network (launcher/game_server.py):
// the game NRO is made from the game, so it is never in the releases.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef LAUNCHER_VERSION
#define LAUNCHER_VERSION "0.0.0"
#endif

// a > b, for dotted numbers ("1.2.10" > "1.2.9").
bool NewerVersion(const std::string& a, const std::string& b);

class Update {
 public:
  enum State { kIdle, kChecking, kUpToDate, kFound, kDownloading, kDone, kFailed };
  enum Kind { kLauncher, kGame };
  explicit Update(Kind kind = kLauncher) : kind_(kind) {}
  ~Update();
  // On a thread: kUpToDate, kFound or kFailed. kGame: `dir` is the game's folder (its game_build.txt says which build
  // is there), `server` the PC's address (empty: a broadcast on the network finds it).
  void Check(const std::string& dir = "", const std::string& server = "");
  // On a thread (kDone or kFailed): kLauncher, the release's NRO over `self`; kGame, the build's files into `dir`.
  void Download(const std::string& self = "");
  void Stop();  // stops a check or download and waits for its thread (before the launcher exits)
  State state() const { return state_; }
  bool busy() const { return state_ == kChecking || state_ == kDownloading; }
  std::string version() const;  // the release's, once found
  std::string message() const;  // why it failed
  std::string url() const;      // kGame: the server the build is on
  uint64_t done_bytes() const { return done_; }
  uint64_t total_bytes() const { return total_; }
  static bool OnProgress(void* self, long long total, long long now);  // libcurl's progress: false stops it

 private:
  void RunCheck();
  void RunDownload(std::string self);
  void RunGameCheck();
  void RunGameDownload();
  void Fail(const std::string& why);

  const Kind kind_;
  std::thread thread_;
  std::atomic<State> state_{kIdle};
  std::atomic<bool> cancel_{false};
  std::atomic<uint64_t> done_{0}, total_{0}, base_{0};  // base_: the bytes of the build's files before this one
  mutable std::mutex mutex_;
  std::string version_, url_, message_;
  std::string dir_, server_;                               // kGame
  std::vector<std::pair<std::string, uint64_t>> files_;  // kGame: path in dir_, size
};
