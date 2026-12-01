// Mirror's Edge launcher: its own update and the game's, both from the latest release of the GitHub repository (tag
// launcher-v<version>): asset mirrorsedge-launcher.nro, and the game's build listed in asset manifest.txt. The game's
// build runs only on the player's own game files.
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

// The release's mirrorsedge.toml merged into the player's: the release's lines and values, except the player's choices,
// which stay (the game menu's keys, input_* and menu_*, the Coalesced.ini checksum, every [section]: the button maps), and
// the player's keys the release does not set, which are kept after its own.
std::string MergeSettings(const std::string& mine, const std::string& release);

// a > b, for dotted numbers ("1.2.10" > "1.2.9").
bool NewerVersion(const std::string& a, const std::string& b);

class Update {
 public:
  enum State { kIdle, kChecking, kUpToDate, kFound, kDownloading, kDone, kFailed };
  enum Kind { kLauncher, kGame };
  explicit Update(Kind kind = kLauncher) : kind_(kind) {}
  ~Update();
  // On a thread: kUpToDate, kFound or kFailed. kGame: `dir` is the game's folder (its game_build.txt says which build
  // is there).
  void Check(const std::string& dir = "");
  // On a thread (kDone or kFailed): kLauncher, the release's NRO over `self`; kGame, the build's files into `dir`.
  void Download(const std::string& self = "");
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
  std::string dir_;                                        // kGame
  std::vector<std::pair<std::string, uint64_t>> files_;  // kGame: path in dir_, size
};
