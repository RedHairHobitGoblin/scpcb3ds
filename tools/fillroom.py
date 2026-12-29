"""Reads the item templates (InitItemTemplates in Items.bb)."""

import math
import re

ROOM_SCALE = 8.0 / 2048.0


def _split_args(s):
    args, depth, cur, quote = [], 0, "", False
    for ch in s:
        if ch == '"':
            quote = not quote
        if not quote:
            if ch == "(":
                depth += 1
            elif ch == ")":
                if depth == 0:
                    break
                depth -= 1
            elif ch == "," and depth == 0:
                args.append(cur.strip())
                cur = ""
                continue
        cur += ch
    args.append(cur.strip())
    return args


_ENV = {
    "RoomScale": ROOM_SCALE, "True": 1, "False": 0, "Null": 0,
    "Sin": lambda d: math.sin(math.radians(d)), "Cos": lambda d: math.cos(math.radians(d)),
    "Float": float, "Int": lambda v: int(round(v)), "Abs": abs,
    "Min": min, "Max": max, "Floor": math.floor, "Ceil": math.ceil,
}


def _eval(expr):
    e = expr.strip()
    if not e:
        return None
    if e.startswith('"') and e.endswith('"'):
        return e[1:-1]
    e = re.sub(r"\br\\(x|y|z|angle)\b", "0", e)
    e = re.sub(r"\br\\zone\b", "0", e)
    e = e.replace("#", "").replace("%", "")
    if "\\" in e or "Rand" in e or "Rnd" in e:
        return None
    e = re.sub(r"\bAnd\b", " and ", e)
    e = re.sub(r"\bOr\b", " or ", e)
    e = re.sub(r"\bNot\b", " not ", e)
    try:
        return eval(e, {"__builtins__": {}}, dict(_ENV))
    except Exception:
        return None


def _statements(line):
    """Split a Blitz line on ':' separators outside strings, dropping comments."""
    out, cur, quote = [], "", False
    for ch in line:
        if ch == '"':
            quote = not quote
        if not quote and ch == ";":
            break
        if not quote and ch == ":":
            out.append(cur)
            cur = ""
            continue
        cur += ch
    out.append(cur)
    return [s.strip() for s in out if s.strip()]


def parse_item_templates(items_path):
    """CreateItemTemplate(name, tempname, objpath, invimgpath, imgpath, scale, texturepath)."""
    out = []
    with open(items_path, encoding="latin1") as f:
        for line in f:
            for st in _statements(line):
                snd = re.match(r"^it\\sound\s*=\s*(\d+)$", st)
                if snd and out:
                    out[-1]["sound"] = int(snd.group(1))
                    continue
                tint = re.match(r"^EntityColor it\\obj\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)$", st)
                if tint and out:
                    out[-1]["tint"] = tuple(int(v) for v in tint.groups())
                    continue
                m = re.search(r"CreateItemTemplate\((.*)$", st)
                if not m:
                    continue
                a = _split_args(m.group(1))
                vals = [_eval(x) for x in a]
                if len(vals) < 6 or not all(isinstance(v, str) for v in vals[:5]) or vals[5] is None:
                    continue
                out.append({
                    "name": vals[0], "tempname": vals[1], "obj": vals[2].replace("\\", "/"),
                    "inv": vals[3].replace("\\", "/"), "img": vals[4].replace("\\", "/"),
                    "scale": float(vals[5]), "sound": 1, "tint": None,
                    "tex": (vals[6] or "").replace("\\", "/") if len(vals) > 6 and isinstance(vals[6], str) else "",
                })
    return out
