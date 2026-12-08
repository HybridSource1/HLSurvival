#!/usr/bin/env python3
"""
Copy HL2's NPC models into the HL Survival mod folder.

HL2MP ships player models under the same file names as HL2's NPC models
(models/combine_soldier.mdl, models/police.mdl, models/humans/group03/...).
HL Survival loads HL2MP first (for its UI), so without this the Combine,
Metrocops and rebels get HL2MP's player versions and A-pose / never fire.
Files in the mod folder win over every VPK, so copying HL2's versions there fixes it.

Usage:
  Put this script in the game folder (next to mod_hlsurvival) and run it
  (double-click, or: python3 extract_npc_models.py). It finds Source SDK Base
  2013 Multiplayer in your Steam libraries by itself.

  Or give the paths yourself:
  python3 extract_npc_models.py <path to hl2_misc_dir.vpk> <path to mod_hlsurvival>

Example (Linux):
  python3 extract_npc_models.py \
    "$HOME/.local/share/Steam/steamapps/common/Source SDK Base 2013 Multiplayer/hl2/hl2_misc_dir.vpk" \
    "$HOME/Desktop/game/mod_hlsurvival"
"""
import fnmatch, os, struct, sys

PATTERNS = [
    "models/combine_soldier*",
    "models/combine_super_soldier*",
    "models/police*",
    "models/humans/*",
]

def read_cstr(f):
    out = bytearray()
    while True:
        c = f.read(1)
        if not c or c == b"\0":
            return out.decode("latin-1")
        out += c

def steam_libraries():
    homes = [os.path.expanduser(p) for p in ("~/.local/share/Steam", "~/.steam/steam", "~/.steam/root",
             "~/.var/app/com.valvesoftware.Steam/.local/share/Steam")]
    homes += ["C:/Program Files (x86)/Steam", "C:/Program Files/Steam"]
    libs = []
    for h in homes:
        vdf = os.path.join(h, "steamapps", "libraryfolders.vdf")
        if os.path.isfile(vdf):
            for line in open(vdf, encoding="utf-8", errors="ignore"):
                parts = line.strip().split('"')
                if len(parts) >= 4 and parts[1] == "path":
                    libs.append(parts[3].replace("\\\\", "/"))
        if os.path.isdir(h):
            libs.append(h)
    seen, out = set(), []
    for l in libs:
        k = os.path.realpath(l)
        if k not in seen:
            seen.add(k); out.append(l)
    return out

def find_vpks():
    """Every HL2 content pack that can hold the NPC models, best first."""
    out = []
    for lib in steam_libraries():
        sdk = os.path.join(lib, "steamapps", "common", "Source SDK Base 2013 Multiplayer")
        for rel in ("hl2/hl2_misc_dir.vpk", "hl2_complete/hl2_complete_misc_dir.vpk"):
            p = os.path.join(sdk, rel)
            if os.path.isfile(p) and p not in out:
                out.append(p)
    return out

def main():
    if len(sys.argv) == 3:
        vpks, mod = [sys.argv[1]], sys.argv[2]
    else:
        here = os.path.dirname(os.path.abspath(__file__))
        mod = os.path.join(here, "mod_hlsurvival")
        if not os.path.isdir(mod):
            mod = os.path.join(os.path.dirname(here), "game", "mod_hlsurvival")
        if not os.path.isdir(mod):
            sys.exit("Can't find mod_hlsurvival next to this script. Put the script in the game folder.")
        vpks = find_vpks()
        if not vpks:
            sys.exit("Can't find Source SDK Base 2013 Multiplayer. Run with the paths: " + __doc__)
        print("Mod folder:  " + mod)

    written = set()
    for dir_vpk in vpks:
        print("Reading " + dir_vpk)
        n = extract(dir_vpk, mod, written)
        print("  copied %d files" % n)

    for key in ("models/combine_soldier.mdl", "models/combine_soldier_anims.mdl", "models/combine_super_soldier.mdl",
                "models/police.mdl", "models/humans/group03/male_07.mdl"):
        print("  %-40s %s" % (key, "OK" if key in written else "NOT FOUND"))
    print("Done: %d files in %s" % (len(written), mod))

def extract(dir_vpk, mod, written):
    if not dir_vpk.endswith("_dir.vpk"):
        sys.exit("Give the *_dir.vpk file (e.g. hl2_misc_dir.vpk)")
    base = dir_vpk[:-len("_dir.vpk")]
    with open(dir_vpk, "rb") as f:
        sig, ver, tree = struct.unpack("<III", f.read(12))
        if sig != 0x55AA1234:
            sys.exit("Not a VPK file")
        if ver == 2:
            f.read(16)
        header = f.tell()
        data_start = header + tree
        entries = []
        while True:
            ext = read_cstr(f)
            if not ext: break
            while True:
                path = read_cstr(f)
                if not path: break
                while True:
                    name = read_cstr(f)
                    if not name: break
                    crc, preload, arc, off, length, term = struct.unpack("<IHHIIH", f.read(18))
                    pre = f.read(preload)
                    full = (path.strip() + "/" if path.strip() not in ("", " ") else "") + name + "." + ext
                    entries.append((full, arc, off, length, pre))
        count = 0
        for full, arc, off, length, pre in entries:
            low = full.lower()
            if not any(fnmatch.fnmatch(low, p) for p in PATTERNS):
                continue
            if low in written:
                continue
            written.add(low)
            data = pre
            if length:
                if arc == 0x7FFF:
                    f.seek(data_start + off); data += f.read(length)
                else:
                    with open("%s_%03d.vpk" % (base, arc), "rb") as a:
                        a.seek(off); data += a.read(length)
            dst = os.path.join(mod, low)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as o: o.write(data)
            count += 1
    return count

if __name__ == "__main__":
    try:
        main()
    finally:
        if len(sys.argv) != 3 and sys.stdin and sys.stdin.isatty():
            input("Press Enter to close...")
