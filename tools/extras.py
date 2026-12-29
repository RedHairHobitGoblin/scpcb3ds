"""Everything rooms hold besides their mesh: runs FillRoom (blitz.py) and reads the rmesh point entities.

fill.txt  D doors, I items, O r\\Objects positions
ents.txt  E decals, C cameras and monitors, F smoke emitters, V vents, L lights, S sound emitters, N screens, T trigger boxes
plus the textures these need (romfs/fx), loading screens, achievement icons and overlays.
"""

import math
import os
import re
import struct

from PIL import Image

import blitz

ROOM_SCALE = blitz.ROOM_SCALE
VARIANTS = 4  # rooms with random content are run this many times; the game picks one per room


def g(v):
    s = f"{v:.4f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def case_names(src):
    names = []
    for line in src.split("\n"):
        m = re.match(r'^\t\tCase (".*)$', line.split(";")[0].rstrip())
        if m:
            names += re.findall(r'"([^"]+)"', m.group(1))
    return names


def button_field(d, i):
    b = d.f[("buttons", i)]
    if not isinstance(b, blitz.Entity) or b.freed:
        return "-"
    x, y, z = b.pos
    return f"{g(x)},{g(y)},{g(-z)},{g(b.yaw())}"


def door_lines(n, var, o):
    number = {id(d): k[1] for k, d in o["room"].f.items() if isinstance(k, tuple) and k[0] == "roomdoors" and isinstance(d, blitz.Obj)}
    index = {id(d): i for i, d in enumerate(o["doors"])}
    out = []
    for d in o["doors"]:
        x, y, z = d.f["frameobj"].pos
        code = d.f["code"].replace(blitz.ACCESS_CODE, "ACCESS")
        if n == "room2tunnel" and code == "1000":
            code = "ACCESS3"  # (AccessCode * 3) Mod 10000
        code = re.sub(r"\s+", "_", code) or "-"
        linked = d.f.get("linkeddoor")
        auto = d.f["autoclose"] if "_auto" in d.f or not d.f["open"] or d.f["dir"] else -1  # -1: one in eight, picked by the game
        out.append("D\t" + "\t".join([n, str(var), g(x), g(y), g(-z), str(int(d.f["angle"])), str(int(bool(d.f["open"]))),
                   str(d.f["dir"]), str(d.f["keycard"]), str(int(bool(d.f.get("locked", 0)))), code, str(number.get(id(d), -1)),
                   str(auto), str(index[id(linked)] if isinstance(linked, blitz.Obj) and id(linked) in index else -1),
                   str(int(blitz.num(d.f.get("timer", 0)))), button_field(d, 0), button_field(d, 1)]))
    return out


def item_lines(n, var, o):
    out = []
    for it in o["items"]:
        x, y, z = it.f["collider"].pos
        out.append(f"I\t{n}\t{var}\t{g(x)}\t{g(y)}\t{g(-z)}\t{it.f['itemtemplate'].f['name'].lower()}\t{it.f['tempname'].lower()}"
                   f"\t{g(blitz.num(it.f['state']))}")
    return out


def decal_lines(n, var, o):
    out = []
    for d in o["decals"]:
        x, y, z = d.f["obj"].pos
        p, yaw, _r = d.f["ang"]
        out.append(f"E\t{n}\t{var}\t{d.f['id']}\t{g(x)}\t{g(y)}\t{g(-z)}\t{g(p)}\t{g(yaw)}\t{g(blitz.num(d.f['size']))}"
                   f"\t{g(blitz.num(d.f['alpha']))}\t{int(blitz.num(d.f['blendmode']))}")
    return out


def with_variants(outs, n, make):
    """Compares a few runs of the room; content that never changes gets variant -1."""
    runs = [make(n, k, outs[k]) for k in range(VARIANTS)]
    strip = lambda ls: [re.sub(r"^(\w\t[^\t]+\t)-?\d+", r"\1", x) for x in ls]
    if all(strip(r) == strip(runs[0]) for r in runs):
        return make(n, -1, outs[0])
    return [x for r in runs for x in r]


def forward3ds(e):
    f = e.forward()
    return f[0], f[1], -f[2]


def fixed_lines(n, o):
    out = []
    for s in o["cams"]:
        x, y, z = s.f["obj"].pos
        sx, sy, sz = s.f["scrobj"].pos
        out.append("C\t" + "\t".join([n, g(x), g(y), g(-z), g(blitz.num(s.f["angle"])), g(blitz.num(s.f["turn"])),
                   g(s.f["cameraobj"].pitch()), str(int(bool(s.f["followplayer"]))), str(int(blitz.num(s.f["coffineffect"]))),
                   str(int(bool(s.f["screen"]))), g(sx), g(sy), g(-sz), g(s.f["scrobj"].yaw()),
                   str(int(bool(s.f["allowsaving"]) and bool(s.f["screen"]))), str(int(s.f["monitorobj"].hidden))]))
    for e in o["emitters"]:
        x, y, z = e.f["obj"].pos
        dx, dy, dz = forward3ds(e.f["obj"])
        out.append("F\t" + "\t".join([n] + [g(v) for v in (x, y, -z, dx, dy, dz)] + [g(blitz.num(e.f[k])) for k in
                   ("randangle", "speed", "sizechange", "achange", "gravity", "size", "minimage", "lifetime")]))
    for e in o["devil"]:
        x, y, z = e.f["obj"].pos
        out.append(f"V\t{n}\t{g(x)}\t{g(y)}\t{g(-z)}\t{e.f['particleid']}\t{g(e.f['maxtimer'])}")
    return out


def object_lines(n, o):
    out = []
    for k, e in sorted((k, e) for k, e in o["room"].f.items() if isinstance(k, tuple) and k[0] == "objects"):
        if isinstance(e, blitz.Obj) and "obj" in e.f:
            e = e.f["obj"]
        if isinstance(e, blitz.Entity) and not e.freed:
            x, y, z = e.pos
            out.append(f"O\t{n}\t{k[1]}\t{g(x)}\t{g(y)}\t{g(-z)}\t{g(e.yaw())}\t{g(e.pitch())}")
    return out


def rmesh_entities(path, read_str, read_i):
    """Point entities and trigger boxes of a .rmesh, in 3DS room-local coordinates."""
    lights, sounds, screens, boxes = [], [], [], []
    vec = lambda f: struct.unpack("<3f", f.read(12))
    with open(path, "rb") as f:
        header = read_str(f)
        for _ in range(read_i(f)):
            for _j in range(2):
                if f.read(1)[0]:
                    read_str(f)
            f.seek(read_i(f) * 31, 1)
            f.seek(read_i(f) * 12, 1)
        for _ in range(read_i(f)):
            f.seek(read_i(f) * 12, 1)
            f.seek(read_i(f) * 12, 1)
        if header == "RoomMesh.HasTriggerBox":
            for _ in range(read_i(f)):
                pts = []
                for _s in range(read_i(f)):
                    pts += [vec(f) for _v in range(read_i(f))]
                    f.seek(read_i(f) * 12, 1)
                name = read_str(f)
                lo = [min(p[i] for p in pts) * ROOM_SCALE for i in range(3)]
                hi = [max(p[i] for p in pts) * ROOM_SCALE for i in range(3)]
                boxes.append((name, lo[0], lo[1], -hi[2], hi[0], hi[1], -lo[2]))
        for _ in range(read_i(f)):
            kind = read_str(f)
            if kind == "screen":
                p, img = vec(f), read_str(f)
                if any(p):
                    screens.append((*[v * ROOM_SCALE for v in p], img))
            elif kind == "waypoint":
                vec(f)
            elif kind in ("light", "spotlight"):
                p = vec(f)
                rng = struct.unpack("<f", f.read(4))[0] / 2000.0
                col = [int(float(c)) for c in (read_str(f).split() + ["0", "0", "0"])[:3]]
                k = min(struct.unpack("<f", f.read(4))[0] * 0.8, 1.0)
                if kind == "spotlight":
                    read_str(f)
                    f.read(8)
                if any(p):
                    lights.append((*[v * ROOM_SCALE for v in p], rng, *[int(c * k) for c in col]))
            elif kind == "soundemitter":
                p = vec(f)
                sid, r = struct.unpack("<if", f.read(8))
                sounds.append((sid, *[v * ROOM_SCALE for v in p], r))
            elif kind == "playerstart":
                vec(f)
                read_str(f)
            elif kind == "model":
                name = read_str(f)
                f.read(36 if name else 12)
            else:
                raise ValueError(kind)
    return lights, sounds, screens, boxes


def convert_ents(upstream, romfs, rooms, tex_key, read_str, read_i):
    """rooms: [(name, rmesh path, ini info)]"""
    src = blitz.fill_room_source(os.path.join(upstream, "MapSystem.bb"))
    # remember which doors had AutoClose set by hand
    src = re.sub(r"(\w+(?:\\RoomDoors\[\d+\])?)\\AutoClose\s*=\s*(True|False)", r"\1\\AutoClose = \2 : \1\\_auto = 1", src)
    fill, ents = [], []
    done = {n for n in case_names(src)}
    for n in case_names(src):
        low, tokens = n.lower(), blitz.room_tokens(src, n)
        outs = [blitz.run_fill_room(tokens, n, seed=k) for k in range(VARIANTS)]
        fill += with_variants(outs, low, door_lines)
        fill += with_variants(outs, low, item_lines)
        fill += object_lines(low, outs[0])
        ents += with_variants(outs, low, decal_lines)
        ents += fixed_lines(low, outs[0])
    for name, path, _info in rooms:
        low = name.lower()
        if not os.path.exists(path):
            continue
        lights, sounds, screens, boxes = rmesh_entities(path, read_str, read_i)
        for x, y, z, r, cr, cg, cb in lights[:20]:  # MaxRoomLights
            ents.append(f"L\t{low}\t{g(x)}\t{g(y)}\t{g(-z)}\t{g(r)}\t{cr}\t{cg}\t{cb}")
        for sid, x, y, z, r in sounds[:8]:  # MaxRoomEmitters
            ents.append(f"S\t{low}\t{sid}\t{g(x)}\t{g(y)}\t{g(-z)}\t{g(r)}")
        for x, y, z, img in screens:
            ents.append(f"N\t{low}\t{g(x)}\t{g(y)}\t{g(-z)}\t{tex_key(img)}")
        for nm, *b in boxes:
            ents.append(f"T\t{low}\t{nm}\t" + "\t".join(g(v) for v in b))
    for row in read_ini(os.path.join(upstream, "Data", "rooms.ini")):
        yes = lambda k: int(row.get(k, "").lower() in ("true", "1"))
        if yes("disabledecals") or yes("usevolumelighting"):
            ents.append(f"K\t{row['name'].lower()}\t{yes('disabledecals')}\t{yes('usevolumelighting')}")
    fill.sort(key=lambda s: "DIO".index(s[0]))
    with open(os.path.join(romfs, "fill.txt"), "w", newline="\n") as f:
        f.write("\n".join(fill) + "\n")
    with open(os.path.join(romfs, "ents.txt"), "w", newline="\n") as f:
        f.write("\n".join(ents) + "\n")
    count = lambda ls, k: sum(x[0] == k for x in ls)
    print("fill:", {k: count(fill, k) for k in "DIO"}, "ents:", {k: count(ents, k) for k in "ECFVLSNTK"}, f"{len(done)} rooms run")


# --- textures ---------------------------------------------------------------

DECALS = [f"decal{i}.png" for i in range(1, 8)] + ["items/INVpaperstrips.jpg"] + [f"decalpd{i}.jpg" for i in range(1, 6)] + \
         ["bullethole1.jpg", "bullethole2.jpg", "blooddrop1.png", "blooddrop2.png", "decal8.png", "decalpd6.dc", "decal19.png", "decal427.png"]
PARTICLES = ["smoke.png", "flash.jpg", "dust.jpg", "npcs/hg.pt", "map/sun.jpg", "bloodsprite.png", "smoke2.png", "spark.jpg", "particle.png",
             "Spark.png"]


def rgba(path):
    """Blitz texture flag 2: without an alpha channel, alpha is the brightness."""
    im = Image.open(path)
    if im.mode in ("RGBA", "LA", "PA") or "transparency" in im.info:
        return im.convert("RGBA")
    im = im.convert("RGB")
    im.putalpha(im.convert("L"))
    return im


def put(im, dst, size, alpha, convert_texture):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = dst + ".png"
    im.save(tmp)
    convert_texture(tmp, dst, 1024, alpha, flip=False, size=size)
    os.remove(tmp)


def cover(im, w, h):
    """Scales an image to cover w x h and crops the middle."""
    k = max(w / im.width, h / im.height)
    im = im.resize((max(w, round(im.width * k)), max(h, round(im.height * k))), Image.LANCZOS)
    x, y = (im.width - w) // 2, (im.height - h) // 2
    return im.crop((x, y, x + w, y + h))


def convert_fx(upstream, romfs, convert_texture):
    gfx, fx = os.path.join(upstream, "GFX"), os.path.join(romfs, "fx")
    n = 0
    for i, name in enumerate(DECALS):
        put(rgba(os.path.join(gfx, name)), os.path.join(fx, f"d{i}.t3d"), (128, 128) if i not in (13, 14, 15, 16) else (32, 32), True, convert_texture)
        n += 1
    for i, name in enumerate(PARTICLES):
        size = (32, 32) if name in ("dust.jpg", "spark.jpg") else (64, 64)
        put(rgba(os.path.join(gfx, name)), os.path.join(fx, f"p{i}.t3d"), size, True, convert_texture)
        n += 1
    for key, name in (("light", "light1.jpg"), ("glow", "lightsprite.jpg"), ("tesla", "map/tesla.jpg"), ("static", "monitortexture.jpg"),
                      ("glass", "map/glass.png"), ("eyes", "npcs/oldmaneyes.jpg")):
        put(rgba(os.path.join(gfx, name)), os.path.join(fx, key + ".t3d"), (64, 64), True, convert_texture)
        n += 1
    # full-colour pictures shown on monitors and full screen
    for key, name in [(f"gore{i}", f"895pics/pic{i + 1}.jpg") for i in range(6)] + \
                     [("ai0", "AIface.jpg"), ("ai1", "AIface2.jpg"), ("lock1", "map/LockdownScreen.jpg"), ("lock2", "map/LockdownScreen2.jpg"),
                      ("lock3", "map/LockdownScreen3.jpg")]:
        put(Image.open(os.path.join(gfx, name)).convert("RGB"), os.path.join(fx, key + ".t3d"), (128, 128), False, convert_texture)
        n += 1
    for key, name, width in (("slscreen", "SL_monitors.jpg", 512), ("slcheck", "SL_monitors_checkpoint.jpg", 256)):  # strips of frames
        put(Image.open(os.path.join(gfx, name)).convert("RGB"), os.path.join(fx, key + ".t3d"), (width, 64), False, convert_texture)
        n += 1
    for key, name in (("106face", "npcs/106face.jpg"), ("kneel", "kneelmortal.pd")):
        im = Image.open(os.path.join(gfx, name)).convert("RGB")
        put(im, os.path.join(fx, key + ".t3d"), (256, 256), False, convert_texture)
        n += 1
    for side in ("back", "left", "front", "right", "up"):
        put(Image.open(os.path.join(gfx, "map", "sky", f"sky_{side}.jpg")).convert("RGB"), os.path.join(fx, f"sky{side}.t3d"), (256, 256), False, convert_texture)
        n += 1
    for key, name in (("hand", "handsymbol.png"), ("hand2", "handsymbol2.png")):
        put(Image.open(os.path.join(gfx, name)).convert("RGB"), os.path.join(fx, key + ".t3d"), (64, 64), False, convert_texture)
        n += 1
    # overlays: the original stretches a square sprite over a 4:3 view, so crop to 5:3 and squash into 256 x 128
    for key, name in (("gasmask", "GasmaskOverlay.jpg"), ("infect", "InfectOverlay.jpg"), ("nvg", "NightVisionOverlay.jpg"),
                      ("fog", "fog.jpg"), ("fognv", "fogNV.jpg")):
        put(cover(Image.open(os.path.join(gfx, name)).convert("RGB"), 1000, 600), os.path.join(fx, key + ".t3d"), (256, 128), False, convert_texture)
        n += 1
    print(n, "effect textures")

    ach = os.path.join(gfx, "menu", "achievements")
    for f in sorted(os.listdir(ach)):
        put(Image.open(os.path.join(ach, f)).convert("RGB"), os.path.join(romfs, "achv", os.path.splitext(f)[0].lower() + ".t3d"), (64, 64), False, convert_texture)
    write_achievements(upstream, romfs)
    convert_loading(upstream, romfs, convert_texture)
    scr = os.path.join(gfx, "screens")
    for f in sorted(os.listdir(scr)):
        im = Image.open(os.path.join(scr, f)).convert("RGB")
        dst = os.path.join(romfs, "screens", tex_key(f) + ".t3d")
        put(im, dst, (512, 512), False, convert_texture)
        with open(dst, "r+b") as h:
            h.seek(10)
            h.write(struct.pack("<H", round(im.height / im.width * 1000)))
    for i in range(6):
        im = Image.open(os.path.join(gfx, "items", "1025", f"1025_{i}.jpg")).convert("RGB")
        page(im, os.path.join(romfs, "docs", f"1025_{i}.t3d"), convert_texture)
    for i in range(1, 21):
        p = os.path.join(gfx, "items", "1048", f"1048_{i}.jpg")
        if os.path.exists(p):
            page(Image.open(p).convert("RGB"), os.path.join(romfs, "docs", f"1048_{i}.t3d"), convert_texture, 256)


def page(im, dst, convert_texture, w=512):
    put(im, dst, (w, w * 2 if im.height > im.width * 1.25 else w), False, convert_texture)
    with open(dst, "r+b") as h:
        h.seek(10)
        h.write(struct.pack("<H", round(im.height / im.width * 1000)))


def read_ini(path):
    out, cur = [], None
    with open(path, encoding="latin1") as f:
        for line in f:
            line = line.strip()
            m = re.match(r"^\[(.+)\]$", line)
            if m:
                cur = {"name": m.group(1)}
                out.append(cur)
            elif cur is not None and "=" in line and not line.startswith(";"):
                k, v = line.split("=", 1)
                cur[k.strip().lower()] = v.strip()
    return out


def ascii_text(s):
    s = s.replace("\u2019", "'").replace("\u2018", "'").replace("\u201c", '"').replace("\u201d", '"').replace("\x96", "-").replace("\x92", "'") \
         .replace("\x93", '"').replace("\x94", '"').replace("\x85", "...").replace("\xb0", " deg").replace("\t", " ")
    return s.encode("ascii", "replace").decode()


def write_achievements(upstream, romfs):
    rows = read_ini(os.path.join(upstream, "Data", "achievementstrings.ini"))
    with open(os.path.join(romfs, "achievements.txt"), "w", newline="\n") as f:
        for r in rows:
            f.write("\t".join([r['image'].lower(), ascii_text(r['string1']), ascii_text(r['achvdesc'])]) + "\n")
    print(len(rows), "achievements")


def convert_loading(upstream, romfs, convert_texture):
    base = os.path.join(upstream, "Loadingscreens")
    rows = []
    for r in read_ini(os.path.join(base, "loadingscreens.ini")):
        name = r.get("image path", "")
        path = next((os.path.join(base, f) for f in os.listdir(base) if f.lower() == name.lower()), None)
        if not path:
            continue
        key = re.sub(r"\W+", "_", name.lower().rsplit(".", 1)[0])
        im = Image.open(path).convert("RGB")
        put(im, os.path.join(romfs, "loading", key + ".t3d"), (256, 256), False, convert_texture)
        texts = [ascii_text(r[f"text{i}"]) for i in range(1, 6) if r.get(f"text{i}")]
        rows.append("\t".join([key, str(round(im.width / im.height * 1000)), ascii_text(r["name"])] + texts))
    with open(os.path.join(romfs, "loading.txt"), "w", newline="\n") as f:
        f.write("\n".join(rows) + "\n")
    print(len(rows), "loading screens")
