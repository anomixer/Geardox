#!/usr/bin/env python3
"""Static server for the Geardox wasm build, with ROM and 3dfx driver bootstrap.

Used by the local development server and by this fork's GitHub Pages build,
which bootstraps the same assets so the hosted demo works with no setup. The
binaries are downloaded at build time and are never committed to git.

Before serving, tries to make a usable MT-32 ROM set available at dist/roms/
and a known-good Glide DOS driver at dist/3dfx/, so the page can offer both for
selection. If a download fails the page just falls back to its manual picker.

    python serve.py [port]
"""
import hashlib
import http.server
import json
import os
import socketserver
import sys
import urllib.request
import zipfile
import io

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "dist")
ROMS = os.path.join(ROOT, "roms")
DRIVERS = os.path.join(ROOT, "3dfx")

# dosbox-staging ships a known-compatible Glide 2.42 DOS driver with its
# license and readme. Pin the commit so the downloaded bytes stay stable.
GLIDE_BASE = (
    "https://raw.githubusercontent.com/dosbox-staging/dosbox-staging/"
    "d174edcda8044524ab196c48bb92d4fe9c855166/"
    "contrib/resources/drives/y/3dfx"
)
GLIDE_FILES = [
    ("glide2x.ovl", "glide2x.ovl"),
    ("license.txt", "GLIDE-LICENSE.txt"),
    ("readme.txt", "GLIDE-README.txt"),
]

ROM_URL = (
    "https://archive.org/download/"
    "mame-versioned-roland-mt-32-and-cm-32l-rom-files/"
    "MT-32_v1.07_legacy_ROM_files.zip"
)

# One known-good set. The archive contains exactly these two names.
SETS = [
    {
        "name": "MT-32 1.07 (Roland legacy)",
        "files": ["MT32_CONTROL.ROM", "MT32_PCM.ROM"],
    }
]

# SHA256 of the exact bytes we expect. A changed upstream file must never be
# handed to the core as a "bundled" asset: a corrupt/wrong ROM would silently
# break MT-32. On mismatch the set is withheld and the page falls back to the
# manual picker. Update these only together with a deliberate URL/version bump.
EXPECTED_SHA256 = {
    "MT32_CONTROL.ROM": "a73a06c23ed38370e58a11fb1b86f7ea4c547061a60d7aa62bae446235fd2dff",
    "MT32_PCM.ROM": "d9164063f293410cf33f2f64cdcea6893b44723fe41938e07ec9aef58b406238",
    "glide2x.ovl": "6981a7bd77445be7b360ca367af1e527927db396546db15b69803b16a67676a9",
}


def sha256_matches_bytes(data, filename):
    expected = EXPECTED_SHA256.get(filename)
    if not expected:
        return True  # no pin recorded: fall back to the size-only check
    return hashlib.sha256(data).hexdigest() == expected


def sha256_matches(path, filename):
    if not EXPECTED_SHA256.get(filename):
        return True
    try:
        with open(path, "rb") as source:
            return sha256_matches_bytes(source.read(), filename)
    except OSError:
        return False


def have_set(rom_set):
    for name in rom_set["files"]:
        path = os.path.join(ROMS, name)
        if not os.path.isfile(path) or os.path.getsize(path) == 0:
            return False
        if not sha256_matches(path, name):
            print(f"Warning: {name} failed SHA256 verification; ignoring it.")
            return False

    return True


def bootstrap_roms():
    os.makedirs(ROMS, exist_ok=True)

    if not all(have_set(s) for s in SETS):
        print("MT-32 ROMs not found in dist/roms/ - downloading from archive.org ...")
        try:
            request = urllib.request.Request(ROM_URL, headers={"User-Agent": "Geardox-wasm/1.0"})
            with urllib.request.urlopen(request, timeout=40) as response:
                payload = response.read()

            with zipfile.ZipFile(io.BytesIO(payload)) as archive:
                for rom_set in SETS:
                    for name in rom_set["files"]:
                        data = archive.read(name)
                        path = os.path.join(ROMS, name)
                        if not sha256_matches_bytes(data, name):
                            raise ValueError(f"{name} SHA256 mismatch after download")
                        with open(path, "wb") as target:
                            target.write(data)

            print("MT-32 ROMs ready in dist/roms/ (SHA256 verified)")
        except Exception as exc:  # keep the server useful when offline
            print(f"Could not download MT-32 ROMs: {exc}")
            print("The page will ask you to provide them manually.")

    available = [s for s in SETS if have_set(s)]
    with open(os.path.join(ROMS, "manifest.json"), "w", encoding="utf-8") as manifest:
        json.dump({"sets": available}, manifest, ensure_ascii=False)

    print(f"MT-32 ROM sets offered by the page: {len(available)}")
    bootstrap_glide()


def have_glide():
    for source, dest in GLIDE_FILES:
        path = os.path.join(DRIVERS, dest)
        if not os.path.isfile(path) or os.path.getsize(path) == 0:
            return False
        if source in EXPECTED_SHA256 and not sha256_matches(path, source):
            print(f"Warning: {dest} failed SHA256 verification; ignoring it.")
            return False

    return True


def bootstrap_glide():
    os.makedirs(DRIVERS, exist_ok=True)

    if not have_glide():
        print("3dfx Glide driver not found in dist/3dfx/ - downloading from dosbox-staging ...")
        try:
            for source, dest in GLIDE_FILES:
                request = urllib.request.Request(
                    f"{GLIDE_BASE}/{source}", headers={"User-Agent": "Geardox-wasm/1.0"}
                )
                with urllib.request.urlopen(request, timeout=40) as response:
                    payload = response.read()
                if not sha256_matches_bytes(payload, source):
                    raise ValueError(f"{source} SHA256 mismatch after download")
                with open(os.path.join(DRIVERS, dest), "wb") as target:
                    target.write(payload)

            print("3dfx Glide driver ready in dist/3dfx/ (SHA256 verified)")
        except Exception as exc:  # keep the server useful when offline
            print(f"Could not download the 3dfx Glide driver: {exc}")
            print("The page will ask you to provide GLIDE2X.OVL manually.")

    # The core expects the exact name GLIDE2X.OVL in <system>/geardox/3dfx.
    available = [{
        "name": "Glide 2.42 DOS driver (dosbox-staging)",
        "files": [{"src": "glide2x.ovl", "dest": "GLIDE2X.OVL"}],
        "license": "GLIDE-LICENSE.txt",
    }] if have_glide() else []
    with open(os.path.join(DRIVERS, "manifest.json"), "w", encoding="utf-8") as manifest:
        json.dump({"sets": available}, manifest, ensure_ascii=False)

    print(f"3dfx driver sets offered by the page: {len(available)}")


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".js": "text/javascript",
        ".html": "text/html; charset=utf-8",
        ".rom": "application/octet-stream",
        ".ovl": "application/octet-stream",
        ".json": "application/json",
    }

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ROOT, **kwargs)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    bootstrap_roms()
    os.chdir(ROOT)
    with socketserver.TCPServer(("127.0.0.1", PORT), Handler) as httpd:
        print(f"http://127.0.0.1:{PORT}/  ->  {ROOT}")
        httpd.serve_forever()
