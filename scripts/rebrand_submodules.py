"""Apply the RespeGram rebrand to checked-out submodules.

The main repository is committed already rebranded, but submodule commits are
upstream ones. This script rewrites each submodule working tree with the same
mapping the main tree uses, so the remote build sees one consistent source.
"""

import os
import subprocess
import sys
import time

sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SKIP_DIR_NAMES = {".git", "node_modules", "__pycache__", "build", ".gradle", ".idea"}
SKIP_REL_FILES = {".gitmodules"}
MAX_TEXT = 24 * 1024 * 1024

MAP = [
    ("STATICGRAM.TOP", "RESPEGRAM.RU"),
    ("Staticgram.top", "Respegram.ru"),
    ("staticgram.top", "respegram.ru"),
    ("STATICGRAM", "RESPEGRAM"),
    ("StaticGram", "RespeGram"),
    ("Staticgram", "Respegram"),
    ("staticgram", "respegram"),
    ("TELEGRAM", "RESPEGRAM"),
    ("Telegram", "RespeGram"),
    ("telegram", "respegram"),
]
BMAP = [(a.encode(), b.encode()) for a, b in MAP]


def rename_part(name):
    out = name
    for a, b in MAP:
        out = out.replace(a, b)
    return out


def rebrand_tree(base):
    content_changed = 0
    renamed = 0
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIR_NAMES]
        for fn in filenames:
            p = os.path.join(dirpath, fn)
            if fn in SKIP_REL_FILES or fn == ".git":
                continue
            try:
                size = os.path.getsize(p)
                if size == 0 or size > MAX_TEXT:
                    continue
                with open(p, "rb") as f:
                    data = f.read()
                if b"\x00" in data[:8192]:
                    continue
                new = data
                for a, b in BMAP:
                    if a in new:
                        new = new.replace(a, b)
                if new != data:
                    with open(p, "wb") as f:
                        f.write(new)
                    content_changed += 1
            except Exception:
                continue

    all_dirs = []
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIR_NAMES]
        all_dirs.append(dirpath)
    for dirpath in sorted(all_dirs, key=len, reverse=True):
        for fn in sorted(os.listdir(dirpath), key=len, reverse=True):
            if fn in SKIP_DIR_NAMES or fn in SKIP_REL_FILES:
                continue
            new = rename_part(fn)
            if new == fn:
                continue
            old_p = os.path.join(dirpath, fn)
            new_p = os.path.join(dirpath, new)
            if os.path.exists(new_p):
                continue
            try:
                os.rename(old_p, new_p)
                renamed += 1
            except Exception:
                continue
    return content_changed, renamed


def submodule_paths():
    try:
        out = subprocess.check_output(
            ["git", "-C", ROOT, "config", "-f", os.path.join(ROOT, ".gitmodules"),
             "--get-regexp", r"^submodule\..*\.path$"],
            text=True,
            stderr=subprocess.DEVNULL,
        )
    except Exception as exc:
        print("cannot read .gitmodules:", exc)
        return []
    paths = []
    for line in out.splitlines():
        parts = line.split(None, 1)
        if len(parts) == 2:
            paths.append(parts[1].strip())
    return paths


def main():
    t0 = time.time()
    total_content = 0
    total_renamed = 0
    for rel in submodule_paths():
        base = os.path.join(ROOT, rel.replace("/", os.sep))
        if not os.path.isdir(base):
            print("missing submodule dir:", rel)
            continue
        c, r = rebrand_tree(base)
        total_content += c
        total_renamed += r
        if c or r:
            print(f"{rel}: files={c} renamed={r}")
    print(f"done: files={total_content} renamed={total_renamed} in {time.time() - t0:.1f}s")


if __name__ == "__main__":
    main()
