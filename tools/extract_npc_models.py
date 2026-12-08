#!/usr/bin/env python3
"""
Copy HL2's NPC models into the HL Survival mod folder.

HL2MP ships player models under the same file names as HL2's NPC models
(models/combine_soldier.mdl, models/police.mdl, models/humans/group03/...).
HL Survival loads HL2MP first (for its UI), so without this the Combine,
Metrocops and rebels get HL2MP's player versions and A-pose / never fire.
Files in the mod folder win over every VPK, so copying HL2's versions there fixes it.

Usage:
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

def main():
    if len(sys.argv) != 3:
        print(__doc__); sys.exit(1)
    dir_vpk, mod = sys.argv[1], sys.argv[2]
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
            data = pre
            if length:
                if arc == 0x7FFF:
                    f.seek(data_start + off); data += f.read(length)
                else:
                    with open("%s_%03d.vpk" % (base, arc), "rb") as a:
                        a.seek(off); data += a.read(length)
            dst = os.path.join(mod, full)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as o: o.write(data)
            count += 1
    print("Copied %d files into %s" % (count, mod))

if __name__ == "__main__":
    main()
