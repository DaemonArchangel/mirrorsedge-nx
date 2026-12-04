# mirrorsedge-nx

Mirror's Edge (Xbox 360, 2008) recompiled to run natively on a Nintendo Switch as homebrew.

**Fork objective: stable 30 FPS at stock clocks on the original Nintendo Switch (Horizon/Atmosphere).**
No required overclock or NAND installation. The original upstream port recommended 1683/998/2333 MHz and NAND;
that is historical guidance, not the fork's target. Supported disc: PAL Xbox 360. Independent fork game builds and
hardware performance are not yet verified. See [development handoff](docs/HANDOFF.md).

<img width="1280" height="720" alt="2026113015522400-A6B5C464EA1419F6369E48D9CFA23E77" src="https://github.com/user-attachments/assets/14e8a8f5-88b9-46f3-bafe-d477eef936a4" />


It's built on renut_nx_ultimate_base (katamari-nx with reNut's renderer). The Mirror's Edge code lives in `app/src/me`,
and `docs/mirrorsedge-notes.md` logs every fix and measurement.

This repository holds no game files and no code generated from them. The one exception is the launcher's background, a
screenshot of the port running (`launcher/romfs/background.jpg`). The original upstream releases hold the launcher
(`mirrorsedge-launcher.nro`), the game's NRO (`mirrorsedge-nx.nro`) and its shader library (`banjo_shaders.mesp` and
its `.idx`: the game's shaders translated for the Switch's GPU). They run only on your own copy of the game: they don't
carry the game's files (`default.xex`, `TdGame/`).

## Running it

You need a Switch running Atmosphere and the Xbox 360 game's files (an extracted disc with `default.xex` and `TdGame/`).

1. Put the NRO, `mirrorsedge.toml` and the shader library (`banjo_shaders.mesp` and its `.idx`) in
   `switch/mirrorsedge-nx/` on the SD card. The upstream release packages include these files. The fork has not published a full game release yet;
   its launcher will check the fork's releases, not upstream's.
2. Copy the game's files into `switch/mirrorsedge-nx/game_root/`, so `game_root/default.xex` and `game_root/TdGame/`
   exist. Or let the launcher do it from your disc image or extracted disc, and start the game from it: get
   `mirrorsedge-launcher.nro` from the releases and see `launcher/README.md`.
3. Start `mirrorsedge-nx.nro` with full RAM: open the homebrew menu through a game (hold R) or use a forwarder. The
   album applet doesn't have enough memory.

The first start takes longer while the game indexes its files and fills the pipeline cache. Settings are in
`mirrorsedge.toml`.

The game's text says Nintendo Switch where it said Xbox 360, and its button prompts show the Switch's buttons (Xelu's
CC0 glyphs). Both are applied as the game runs; the game files are not changed. The Controls screen shows a Switch
instead of the Xbox 360 pad when `switch_pad.dds` is next to the NRO: `tools/me_switch_pad.py` makes it from a photo
of a Switch, and the releases carry one.

## Historical upstream performance (not stock-clock results)

Measured at the start of each chapter in handheld mode, with horizon-oc at CPU 1224 MHz, GPU 614 MHz and RAM 2333 MHz,
and HDR and dynamic shadows cut in a locally edited Coalesced.ini:

| Chapter | Map | fps |
| --- | --- | --- |
| Prologue | Edge_p | 27-29 |
| 1 | Escape_p | 49 |
| 2 | Stormdrain_p | 32 |
| 3 | Cranes_p | 35 |
| 4 | Subway_p | 30 |
| 5 | Mall_p | 37-42 |
| 6 | Factory_p | 29 |
| 7 | Boat_p | 30 |
| 8 | Convoy_p | 34 |
| 9 | Scraper_p | 35 |

The game's own render thread sets the frame rate in most scenes (about 11 us of CPU per draw call), so the CPU clock
matters more than the GPU clock. The SD package runs the disc's unedited Coalesced.ini, which costs a few fps where the
GPU is the limit.

## Building

The [fork build guide](docs/ME_BUILD.md) describes our verified tools and remaining inputs. `docs/building.md`
contains inherited base/Katamari details and `docs/mirrorsedge-notes.md` records upstream game-specific work.
The upstream Switch build used for the numbers above is `ninja -C app/out/switch-pgo-use` (PGO and LTO, profile in
`pgo-inplace/`). Those profiles are not assumed valid for modified builds.

## License

GPL-3.0, see `LICENSE`. Third-party code and its licenses are listed in `THIRD_PARTY_NOTICES.md`. Mirror's Edge is a
trademark of Electronic Arts. This project isn't affiliated with EA or DICE.
