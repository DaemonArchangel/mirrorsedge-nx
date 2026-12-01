// Mirror's Edge launcher: finding the player's game files on the SD card and putting them in game_root.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The executable this port was recompiled from (default.xex of the Xbox 360 disc, media id 426CA5A2). Any other
// default.xex runs different code and data than the NRO was built for.
constexpr uint32_t kTitleId = 0x45410850;
constexpr uint32_t kXexCrc32 = 0x701DBF5A;

// What default.xex is.
enum class XexCheck { kMissing, kNotXex, kOtherGame, kOtherVersion, kGood };
const char* XexCheckText(XexCheck c);

struct Paths {
  std::string sd;         // "sdmc:/" on the Switch, a folder standing in for it elsewhere
  std::string game_dir;   // <sd>switch/mirrorsedge-nx/
  std::string game_root;  // <game_dir>game_root
  std::string game_nro;   // <game_dir>mirrorsedge-nx.nro
  std::string nand_dir;   // the game's folder in system memory: nand:/mirrorsedge-nx/ (the user partition)
  std::string nand_root;  // <nand_dir>game_root: the game uses it before the SD card's when it is there
};
Paths MakePaths(const std::string& sd);

// The installed game.
struct Installed {
  XexCheck xex = XexCheck::kMissing;
  bool has_tdgame = false;
  bool on_nand = false;  // in system memory (nand_root)
  bool ready() const { return xex == XexCheck::kGood && has_tdgame; }
};
Installed CheckInstalled(const Paths& p);

// A place the game's files can come from: a disc image (one .iso, or name.iso.1, name.iso.2 ... on a FAT32 card)
// or an extracted disc (a folder with default.xex and TdGame).
struct Source {
  enum Kind { kImage, kFolder } kind = kImage;
  std::string name;                 // the file or folder name
  std::string where;                // the folder it is in, from the SD root ("the SD root" for that)
  std::string dir;                  // kFolder: the folder holding default.xex
  bool loose = false;               // kFolder: dir is a scanned folder itself, so only default.xex and TdGame move
  std::vector<std::string> parts;   // kImage: the image's files in order
  uint64_t bytes = 0;               // the game's files (what an install writes)
  uint32_t files = 0;
  XexCheck xex = XexCheck::kMissing;
  std::string error;                // why the image could not be read
  bool usable() const { return error.empty() && xex == XexCheck::kGood; }
};
std::vector<Source> FindSources(const Paths& p);

// Bytes free on the card that holds `path`; UINT64_MAX when unknown.
uint64_t FreeBytes(const std::string& path);

// The install, run on a thread of its own. An image is extracted into game_root.partial, which becomes game_root
// when every file is written; a folder is moved (renamed, nothing copied). A game_root already there is kept as
// game_root.old (game_root.old2 ...): nothing of the player's is deleted.
class Install {
 public:
  ~Install();
  void Start(const Paths& p, const Source& s);
  // Copies game_root from the SD card into system memory (to_nand) or back (game_root.partial there, game_root once
  // every file is in and checked), then deletes the old copy. System memory keeps 2 GB free for the system.
  void StartMove(const Paths& p, bool to_nand);
  bool moving() const { return move_; }
  void Cancel() { cancel_ = true; }
  bool running() const { return !finished_; }
  bool ok() const { return ok_; }
  uint64_t done_bytes() const { return done_bytes_; }
  uint64_t total_bytes() const { return total_bytes_; }
  std::string current() const;
  std::string message() const;  // the result once finished

 private:
  void Run(Paths p, Source s);
  bool FromImage(const Paths& p, const Source& s, std::string* msg);
  bool FromFolder(const Paths& p, const Source& s, std::string* msg);
  bool Move(const Paths& p, bool to_nand, std::string* msg);
  void SetCurrent(const std::string& name);

  std::thread thread_;
  std::atomic<bool> cancel_{false}, finished_{true}, ok_{false}, move_{false};
  std::atomic<uint64_t> done_bytes_{0}, total_bytes_{0};
  mutable std::mutex mutex_;
  std::string current_, message_;
};

// Extracts a disc image into a folder (the Linux build's --extract, and its test). Returns an error, empty on success.
std::string ExtractImage(const std::vector<std::string>& parts, const std::string& out_dir);
