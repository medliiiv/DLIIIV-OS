#!/usr/bin/env python3
"""Fetch third-party single-header stb libraries and Inter / JetBrains Mono TTF fonts."""
import os
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
FONTS = ROOT / "assets" / "fonts"
SRC.mkdir(parents=True, exist_ok=True)
FONTS.mkdir(parents=True, exist_ok=True)


def download(url: str, dst: Path):
    if dst.exists() and dst.stat().st_size > 1000:
        print(f"Cached: {dst.name}")
        return
    print(f"Downloading {url} -> {dst.name}")
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=60) as r, open(dst, "wb") as f:
        while True:
            chunk = r.read(262144)
            if not chunk:
                break
            f.write(chunk)


def main():
    download("https://raw.githubusercontent.com/nothings/stb/master/stb_image.h", SRC / "stb_image.h")
    download("https://raw.githubusercontent.com/nothings/stb/master/stb_truetype.h", SRC / "stb_truetype.h")
    download("https://raw.githubusercontent.com/freddy2312/SH1106-PiHole-Statistics/main/VCR_OSD_MONO_1.001.ttf", FONTS / "VCR_OSD_MONO.ttf")

    inter_zip = FONTS / "Inter-4.1.zip"
    jb_zip = FONTS / "JBMono.zip"
    download("https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip", inter_zip)
    download("https://github.com/JetBrains/JetBrainsMono/releases/download/v2.304/JetBrainsMono-2.304.zip", jb_zip)

    with zipfile.ZipFile(inter_zip) as zf:
        for name in zf.namelist():
            bn = os.path.basename(name)
            if bn in ("Inter-Regular.ttf", "Inter-SemiBold.ttf", "InterDisplay-Bold.ttf"):
                (FONTS / bn).write_bytes(zf.read(name))
                print(f"Extracted {bn}")

    with zipfile.ZipFile(jb_zip) as zf:
        for name in zf.namelist():
            bn = os.path.basename(name)
            if bn == "JetBrainsMono-SemiBold.ttf":
                (FONTS / bn).write_bytes(zf.read(name))
                print(f"Extracted {bn}")


if __name__ == "__main__":
    main()
