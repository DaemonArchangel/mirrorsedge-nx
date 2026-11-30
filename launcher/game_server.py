#!/usr/bin/env python3
"""Mirror's Edge launcher: the game's build from your PC, over your own network.

  game_server.py publish FILE[:PATH] ...   copy a build into the server's folder (PATH: where it goes in
                                           sdmc:/switch/mirrorsedge-nx/, the file's name by default)
  game_server.py serve                     serve it; the launcher on the Switch finds it by a broadcast

publish replaces the whole build: files of the last one that are not named again are not offered any more.
Example:
  game_server.py publish build/mirrorsedge-nx.nro mirrorsedge.toml \\
      my/Coalesced.ini:game_root/TdGame/Config/Xenon/Cooked/Coalesced.ini

The launcher's CHECK FOR GAME UPDATES row compares the build's version (publish's --version, the time by default)
with the one it put on the SD card last, and UPDATE GAME downloads the files. The build is made from the game, so it
stays on your network: anyone on it can download it while serve runs. Standard library only.
"""
import argparse
import http.server
import os
import pathlib
import re
import shutil
import socket
import sys
import threading
import time

PORT = 8765  # UDP (the launcher's broadcast) and HTTP
ASK = b"mirrorsedge-nx game server?"
ANSWER = b"mirrorsedge-nx game server %d"
DATA = pathlib.Path(os.environ.get("XDG_DATA_HOME", pathlib.Path.home() / ".local/share"))
DEFAULT_DIR = DATA / "mirrorsedge-nx-game-server"
SAFE = re.compile(r"^[A-Za-z0-9._-]+(/[A-Za-z0-9._-]+)*$")


def publish(folder, specs, version):
    files = []
    for spec in specs:
        src, _, dst = spec.partition(":")
        dst = dst or os.path.basename(src)
        if not SAFE.match(dst) or ".." in dst.split("/") or dst == "manifest.txt" or dst == "game_build.txt":
            sys.exit(f"not a path the launcher will write: {dst}")
        if not os.path.isfile(src):
            sys.exit(f"no file {src}")
        files.append((src, dst))
    folder.mkdir(parents=True, exist_ok=True)
    keep = {"manifest.txt"}
    lines = [f"version {version}"]
    for src, dst in files:
        to = folder / dst
        to.parent.mkdir(parents=True, exist_ok=True)
        tmp = to.with_name(to.name + ".part")
        shutil.copyfile(src, tmp)
        os.replace(tmp, to)
        keep.add(dst)
        lines.append(f"file {to.stat().st_size} {dst}")
        print(f"{dst}: {to.stat().st_size} bytes")
    for old in folder.rglob("*"):  # the last build's files not named again
        if old.is_file() and old.relative_to(folder).as_posix() not in keep:
            old.unlink()
    tmp = folder / "manifest.txt.part"
    tmp.write_text("\n".join(lines) + "\n")
    os.replace(tmp, folder / "manifest.txt")  # last: a launcher never sees a manifest without its files
    print(f"build {version} in {folder}")


def answer_broadcasts(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("", port))
    while True:
        data, peer = s.recvfrom(256)
        if data.strip() == ASK:
            s.sendto(ANSWER % port, peer)
            print(f"{time.strftime('%H:%M:%S')} {peer[0]} asked for the game server", flush=True)


def serve(folder, port):
    if not (folder / "manifest.txt").is_file():
        sys.exit(f"nothing published in {folder} yet: run publish first")
    threading.Thread(target=answer_broadcasts, args=(port,), daemon=True).start()
    handler = lambda *a, **k: http.server.SimpleHTTPRequestHandler(*a, directory=str(folder), **k)
    with http.server.ThreadingHTTPServer(("", port), handler) as httpd:
        print(f"serving {folder} on port {port} (HTTP and the launcher's broadcast)", flush=True)
        httpd.serve_forever()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--dir", type=pathlib.Path, default=DEFAULT_DIR, help=f"the server's folder ({DEFAULT_DIR})")
    sub = p.add_subparsers(dest="cmd", required=True)
    pub = sub.add_parser("publish", help="copy a build into the folder")
    pub.add_argument("files", nargs="+", metavar="FILE[:PATH]")
    pub.add_argument("--version", default=time.strftime("%Y-%m-%d %H:%M:%S"), help="the build's name (the time)")
    srv = sub.add_parser("serve", help="serve the folder")
    srv.add_argument("--port", type=int, default=PORT)
    args = p.parse_args()
    if args.cmd == "publish":
        if not re.match(r"^[ -~]{1,64}$", args.version):
            sys.exit("--version: up to 64 plain characters")
        publish(args.dir, args.files, args.version)
    else:
        serve(args.dir, args.port)


if __name__ == "__main__":
    main()
