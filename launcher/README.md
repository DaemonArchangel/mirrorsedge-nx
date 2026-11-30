# Mirror's Edge launcher

A small Switch homebrew app that sets up the game's files and then starts `mirrorsedge-nx.nro`. It reads the
player's own copy of the game: a disc image or an extracted disc. It updates itself from this repository's releases,
and the game's build from your PC on the same network.

Its pictures are in `romfs/`, built into the NRO:
- `background.jpg`: the right part of a screenshot of this port running (the city, no character).
- `Switch_A.png`, `Switch_B.png`, `Switch_Plus.png`: from Xelu's Free Controller & Key Prompts by Nicolae "Xelu"
  Berbece (thoseawesomeguys.com/prompts), public domain (CC0).
- `fonts/`: TeX Gyre Heros (regular, bold, italic, bold italic) by GUST e-foundry, under the GUST Font License
  (`fonts/GUST-FONT-LICENSE.txt`). It is a free Helvetica clone, close to the italic capitals of the game's menus; the
  game's own font is in its packages and can't ship here.
- `icon.jpg` (the NRO's icon) was made for this launcher.

## Use

1. Put `mirrorsedge-launcher.nro` (from the releases) in `sdmc:/switch/mirrorsedge-launcher/` and the game's SD
   package in `sdmc:/switch/mirrorsedge-nx/` as usual.
2. Copy one of these to the SD card:
   - a disc image, `switch/mirrorsedge-nx/<name>.iso` or at the SD root. A FAT32 card can't hold a file over 4 GB, so
     split the image into numbered parts: `<name>.iso.1`, `<name>.iso.2` ... (`split -b 4000M -d --numeric-suffixes=1
     <name>.iso <name>.iso.` makes them, and 7-Zip's `.001` parts work too).
   - an extracted disc, a folder with `default.xex` and `TdGame/` in `switch/mirrorsedge-nx/` or at the SD root.
3. Start the launcher from a game (hold R as it opens), so the game gets the full memory, and choose Set up game
   files.

An image is extracted into `game_root.partial`, which is renamed to `game_root` once every file is written. If it is
stopped, the next run writes over the same folder. An extracted folder is moved (renamed), not copied. A `game_root`
that is already there is kept as `game_root.old`. The launcher deletes nothing, and the image stays on the card.
`$SystemUpdate` is left out because the game never reads it.

Autoplay (on the main menu, A switches it on and off) starts the game by itself on later starts, as long as its files
check out: the launcher shows only a short start screen; press B on it to get the menu. The choice is kept in
`switch/mirrorsedge-launcher/launcher.ini` (`autoplay = true`).

The launcher looks for a newer version of itself when its menu opens, on the GitHub release this repository marks
latest (tag `launcher-v<version>`, asset `mirrorsedge-launcher.nro`). The menu then offers Update to <version>: it
downloads the NRO next to itself (`.new`), checks that it is an NRO, puts it in place of the running one and starts it.
On the Switch the connection is checked against the console's own certificate store. Without a network the check just
says so.

## Game updates from your PC

The game NRO and its settings are made from the game, so they are never in the releases. `game_server.py` (Python 3,
standard library only) serves a build from your PC to the launcher on the same network:

```
./game_server.py publish build/mirrorsedge-nx.nro mirrorsedge.toml \
    my/Coalesced.ini:game_root/TdGame/Config/Xenon/Cooked/Coalesced.ini
./game_server.py serve
```

`publish` copies the files into `~/.local/share/mirrorsedge-nx-game-server/` (`--dir` for another) and names the
build by the time (`--version` for a name of your own); `FILE:PATH` puts a file at that path in
`sdmc:/switch/mirrorsedge-nx/`, plain `FILE` at its own name. Each publish is a whole build: files left out are not
offered any more (the launcher leaves the ones on the card alone). `serve` answers the launcher's broadcast on UDP port
8765 and serves the files over HTTP on the same port. Anyone on your network can download the build while it runs.

When the menu opens, the launcher looks for the server, and Check for game updates becomes Update game when the build
there is not the one on the card (`switch/mirrorsedge-nx/game_build.txt` says which one is). Update game downloads every
file next to the one it replaces (`.new`), checks its size (and that an NRO is one), and only when all are there puts
them in place. A failure or B leaves the old build as it was. If the broadcast doesn't get through (some routers keep
Wi-Fi and wired devices apart), put the PC's address in `switch/mirrorsedge-launcher/game_server.txt`, for example
`http://192.168.1.20:8765/`. Autoplay skips the menu, so it doesn't look for game updates: press B on the start
screen.

To start the launcher from a HOME menu forwarder that sphaira made for `mirrorsedge-nx.nro` (and keep that title's
clock profile and NPDM), point the forwarder at the launcher with Atmosphere's LayeredFS: put two files in
`sdmc:/atmosphere/contents/<forwarder's title id>/romfs/`, `nextNroPath` and `nextArgv`, each holding
`sdmc:/switch/mirrorsedge-launcher/mirrorsedge-launcher.nro` and nothing else. Deleting that `romfs` folder undoes it.

Only the `default.xex` this port was recompiled from (title 45410850, media id 426CA5A2, CRC32 701DBF5A) is accepted.
Another release's executable has different code and data, so the NRO would not run with it.

## Build

- Switch: `make` (devkitPro with libnx, switch-sdl2, switch-sdl2_image, switch-sdl2_ttf and switch-curl). The
  version is `APP_VERSION` in the Makefile (`make clean` after changing it: make does not rebuild for it); a release is
  tagged `launcher-v<version>`. A console test build
  that sets up its own folder instead of the real one: `make DEFINES='-DLAUNCHER_GAME_DIR=\"switch/<folder>/\"'`.
- Linux, for testing: `make linux` gives `build-linux/mirrorsedge-launcher` (run it from this folder, it reads
  `romfs/`; it needs libcurl). `--sd DIR` stands in for the SD card, `--self FILE` is the NRO an update replaces
  (`make linux APP_VERSION=0.0.1` makes a build that finds the latest release newer);
  `--script a,down,a,wait --shot out.bmp` drives it and saves the last frame (with `SDL_VIDEODRIVER=offscreen`);
  `--extract IMAGE... OUT` only extracts.
- Check: `python3 tests/xdvdfs_test.py` packs a test disc (whole and in three parts), extracts it and compares every
  file. `--pack DIR OUT.iso` packs any folder as an XGD2 image.
