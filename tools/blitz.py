"""A small Blitz3D interpreter, enough to run MapSystem.bb's FillRoom for one room.

Running the original code (instead of matching its lines) keeps the loops, conditions, random
picks and later moves of buttons, monitors and emitters. `run_fill_room` returns what the room
would hold with its origin at 0,0,0 and angle 0, in Blitz room-local coordinates.
"""

import math
import random
import re

ROOM_SCALE = 8.0 / 2048.0

TOKEN = re.compile(r'''\s*(?:(?P<str>"[^"]*")|(?P<num>\d+\.\d*|\.\d+|\d+)|(?P<id>[A-Za-z_]\w*[#%$]?)'''
                   r'''|(?P<op><>|<=|>=|=<|=>|[-+*/^=<>(),:\\\[\].~]))''')
KEYWORDS = {"if", "then", "else", "elseif", "endif", "for", "to", "step", "next", "select", "case", "default", "end",
            "local", "global", "exit", "return", "each", "new", "and", "or", "xor", "not", "mod", "true", "false", "null",
            "while", "wend", "delete", "function"}


def tokenize(text):
    out = []
    for line in text.split("\n"):
        quote, cut = False, len(line)
        for i, ch in enumerate(line):
            if ch == '"':
                quote = not quote
            elif ch == ";" and not quote:
                cut = i
                break
        line, pos = line[:cut].rstrip(), 0
        while pos < len(line):
            m = TOKEN.match(line, pos)
            if not m:
                raise SyntaxError(f"cannot read {line[pos:]!r}")
            pos = m.end()
            if m.group("str") is not None:
                out.append(("str", m.group("str")[1:-1]))
            elif m.group("num") is not None:
                n = m.group("num")
                out.append(("num", float(n) if "." in n else int(n)))
            elif m.group("id") is not None:
                w = m.group("id")
                low = w.lower().rstrip("#%$")
                out.append(("kw", low) if low in KEYWORDS and w[-1] not in "#%$" else ("id", w))
            else:
                out.append(("op", {"=<": "<=", "=>": ">="}.get(m.group("op"), m.group("op"))))
        out.append(("nl", None))
    # "End If" / "Else If" / "End Select" / "End Function"
    merged = []
    for t in out:
        if merged and merged[-1] == ("kw", "end") and t in (("kw", "if"), ("kw", "select"), ("kw", "function")):
            merged[-1] = ("kw", "end" + t[1])
        elif merged and merged[-1] == ("kw", "else") and t == ("kw", "if"):
            merged[-1] = ("kw", "elseif")
        else:
            merged.append(t)
    return merged


class Obj:
    """Any Blitz type instance; unset fields read as 0 and field arrays are dicts."""

    def __init__(self, kind, **kw):
        self.kind = kind
        self.f = dict(kw)


def rot(pitch, yaw, roll):
    """Blitz RotateEntity as a matrix (rows act on column vectors): yaw, then pitch, then roll."""
    p, y, r = (math.radians(a) for a in (pitch, yaw, roll))
    cy, sy, cp, sp, cr, sr = math.cos(y), math.sin(y), math.cos(p), math.sin(p), math.cos(r), math.sin(r)
    my = ((cy, 0, -sy), (0, 1, 0), (sy, 0, cy))
    mx = ((1, 0, 0), (0, cp, -sp), (0, sp, cp))
    mz = ((cr, -sr, 0), (sr, cr, 0), (0, 0, 1))
    return mul(mul(my, mx), mz)


def mul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)) for i in range(3))


def apply(m, v):
    return tuple(sum(m[i][k] * v[k] for k in range(3)) for i in range(3))


class Entity:
    """Position and rotation are kept global: FillRoom runs with the room at the origin."""

    def __init__(self, mesh=None, parent=None):
        self.mesh, self.parent = mesh, parent
        self.pos = parent.pos if isinstance(parent, Entity) else (0.0, 0.0, 0.0)
        self.m = parent.m if isinstance(parent, Entity) else rot(0, 0, 0)
        self.scale = (1.0, 1.0, 1.0)
        self.freed = self.hidden = self.collide = False
        self.alpha, self.tex = 1.0, None

    def forward(self):
        return apply(self.m, (0, 0, 1))

    def pitch(self):
        # EntityPitch is positive looking down
        return -math.degrees(math.asin(max(-1.0, min(1.0, self.forward()[1]))))

    def yaw(self):
        f = self.forward()
        return math.degrees(math.atan2(-f[0], f[2]))


class ExitLoop(Exception):
    pass


class Interp:
    def __init__(self, src, funcs, consts):
        self.t = src if isinstance(src, list) else tokenize(src)
        self.i = 0
        self.funcs, self.vars, self.types = funcs, dict(consts), {}

    # --- tokens
    def peek(self, k=0):
        return self.t[self.i + k] if self.i + k < len(self.t) else ("eof", None)

    def take(self, kind=None, val=None):
        t = self.peek()
        if (kind and t[0] != kind) or (val is not None and t[1] != val):
            raise SyntaxError(f"expected {kind} {val}, got {t} near {self.t[max(0, self.i - 8):self.i + 6]}")
        self.i += 1
        return t

    def at(self, kind, val=None):
        t = self.peek()
        return t[0] == kind and (val is None or t[1] == val)

    # --- expressions: each parses to a closure
    def expr(self):
        if self.at("kw", "not"):
            self.take()
            e = self.expr1()
            return lambda: 0 if truth(e()) else 1
        return self.expr1()

    def binary(self, sub, ops):
        lhs = sub()
        while self.peek()[1] in ops and self.peek()[0] in ("op", "kw"):
            fn = ops[self.take()[1]]
            lhs = (lambda a, b, fn: lambda: fn(a(), b()))(lhs, sub(), fn)
        return lhs

    def expr1(self):
        return self.binary(self.expr2, {"and": lambda a, b: num(a) and num(b), "or": lambda a, b: num(a) or num(b),
                                        "xor": lambda a, b: int(num(a)) ^ int(num(b))})

    def expr2(self):
        eq = lambda a, b: norm(a) == norm(b)
        return self.binary(self.expr3, {
            "=": lambda a, b: int(eq(a, b)), "<>": lambda a, b: int(not eq(a, b)), "<": lambda a, b: int(num(a) < num(b)),
            ">": lambda a, b: int(num(a) > num(b)), "<=": lambda a, b: int(num(a) <= num(b)),
            ">=": lambda a, b: int(num(a) >= num(b))})

    def expr3(self):
        def add(a, b):
            return text(a) + text(b) if isinstance(a, str) or isinstance(b, str) else num(a) + num(b)
        return self.binary(self.expr4, {"+": add, "-": lambda a, b: num(a) - num(b)})

    def expr4(self):
        def div(a, b):
            a, b = num(a), num(b)
            return int(a / b) if isinstance(a, int) and isinstance(b, int) else a / b
        return self.binary(self.unary, {"*": lambda a, b: num(a) * num(b), "/": div,
                                        "mod": lambda a, b: math.fmod(num(a), num(b)) if isinstance(num(a), float) else int(math.fmod(num(a), num(b)))})

    def unary(self):
        if self.at("op", "-"):
            self.take()
            e = self.unary()
            return lambda: -num(e())
        if self.at("op", "+"):
            self.take()
            return self.unary()
        return self.power()

    def power(self):
        return self.binary(self.primary, {"^": lambda a, b: num(a) ** num(b)})

    def primary(self):
        k, v = self.peek()
        if k in ("num", "str"):
            self.take()
            return lambda: v
        if k == "kw" and v in ("true", "false", "null"):
            self.take()
            c = {"true": 1, "false": 0, "null": None}[v]
            return lambda: c
        if k == "kw" and v == "new":
            self.take()
            kind = self.take("id")[1]
            return lambda: Obj(kind)
        if k == "op" and v == "(":
            self.take()
            e = self.expr()
            self.take("op", ")")
            return e
        if k == "id":
            return self.lvalue()[0]
        raise SyntaxError(f"bad expression at {self.t[self.i:self.i + 6]}")

    def args(self):
        out = []
        while not self.at("op", ")"):
            out.append(self.expr())
            if self.at("op", ","):
                self.take()
        self.take("op", ")")
        return out

    def lvalue(self):
        """Returns (getter, setter); a call has no setter."""
        raw = self.take("id")[1]
        name = raw.lower().rstrip("#%$")
        if raw[-1] in "#%$":
            self.types.setdefault(name, raw[-1])
        if self.at("op", ".") and self.peek(1)[0] == "id":
            self.take()
            self.take()
            self.types[name] = "obj"
        if self.at("op", "("):
            self.take()
            a = self.args()
            if name in self.funcs:
                fn = self.funcs[name]
                get = lambda: fn(*[x() for x in a])
                put = None
            else:
                key = lambda: (name,) + tuple(int(num(x())) for x in a)
                get = lambda: self.vars.get(key(), 0)
                put = lambda val: self.vars.__setitem__(key(), val)
        elif self.at("op", "["):
            self.take()
            i = self.expr()
            self.take("op", "]")
            get = lambda: self.vars.get((name, int(num(i()))), 0)
            put = lambda val: self.vars.__setitem__((name, int(num(i()))), val)
        else:
            get = lambda: self.vars.get(name, 0)

            def put(val):
                ty = self.types.get(name, "%")
                self.vars[name] = coerce(val, ty)
        while self.at("op", "\\"):
            self.take()
            field = self.take("id")[1].lower().rstrip("#%$")
            idx = None
            if self.at("op", "["):
                self.take()
                idx = self.expr()
                self.take("op", "]")
            base = get
            key = (lambda f, i: lambda: (f, int(num(i())))) (field, idx) if idx else (lambda f: lambda: f)(field)
            get = (lambda b, k: lambda: field_get(b(), k()))(base, key)
            put = (lambda b, k: lambda val: field_set(b(), k(), val))(base, key)
        return get, put

    # --- statements
    def skip_ends(self):
        while self.at("nl") or self.at("op", ":"):
            self.take()

    def block(self, stops):
        out = []
        while True:
            self.skip_ends()
            k, v = self.peek()
            if k == "eof" or (k == "kw" and v in stops):
                return out
            out.append(self.statement())

    def line_block(self):
        """Statements up to the end of the line, for a one-line If."""
        out = []
        while not self.at("nl") and not self.at("eof") and not (self.peek()[0] == "kw" and self.peek()[1] in ("else", "elseif", "endif")):
            if self.at("op", ":"):
                self.take()
                continue
            out.append(self.statement())
        return out

    def statement(self):
        k, v = self.peek()
        if k == "kw":
            self.take()
            if v == "if":
                return self.if_stmt()
            if v == "for":
                return self.for_stmt()
            if v == "select":
                return self.select_stmt()
            if v in ("local", "global"):
                acts = []
                while True:
                    get, put = self.lvalue()
                    if self.at("op", "="):
                        self.take()
                        acts.append((put, self.expr()))
                    if not self.at("op", ","):
                        break
                    self.take()
                return lambda: [p(e()) for p, e in acts]
            if v == "exit":
                def leave():
                    raise ExitLoop()
                return leave
            if v == "delete":
                self.expr()
                return lambda: None
            raise SyntaxError(f"statement {v}")
        start = self.i
        get, put = self.lvalue()
        if self.at("op", "="):
            self.take()
            e = self.expr()
            return lambda: put(e())
        if self.i > start + 1 and (self.at("nl") or self.at("op", ":") or self.at("eof") or self.peek()[0] == "kw"):
            return get  # a call written with parentheses
        # a command: Name arg, arg ...
        self.i = start
        name = self.take("id")[1].lower().rstrip("#%$")
        a = []
        while not (self.at("nl") or self.at("op", ":") or self.at("eof") or (self.peek()[0] == "kw" and self.peek()[1] in ("else", "endif"))):
            a.append(self.expr())
            if self.at("op", ","):
                self.take()
        fn = self.funcs.get(name)
        if fn is None:
            raise SyntaxError(f"unknown command {name}")
        return lambda: fn(*[x() for x in a])

    def if_stmt(self):
        branches = []
        cond = self.expr()
        if self.at("kw", "then"):
            self.take()
        if not self.at("nl"):
            branches.append((cond, self.line_block()))
            if self.at("kw", "else"):
                self.take()
                branches.append((lambda: 1, self.line_block()))
            elif self.at("kw", "endif"):
                self.take()
        else:
            branches.append((cond, self.block(("elseif", "else", "endif"))))
            while not self.at("kw", "endif"):
                if self.take()[1] == "elseif":
                    c = self.expr()
                    if self.at("kw", "then"):
                        self.take()
                    branches.append((c, self.block(("elseif", "else", "endif"))))
                else:
                    branches.append((lambda: 1, self.block(("endif",))))
            self.take()

        def run():
            for c, body in branches:
                if truth(c()):
                    for s in body:
                        s()
                    return
        return run

    def for_stmt(self):
        get, put = self.lvalue()
        self.take("op", "=")
        if self.at("kw", "each"):
            self.take()
            kind = self.take("id")[1].lower()
            body = self.block(("next",))
            self.take()

            def run_each():
                try:
                    for o in list(self.vars.get(("each", kind), [])):
                        put(o)
                        for s in body:
                            s()
                except ExitLoop:
                    pass
            return run_each
        a = self.expr()
        self.take("kw", "to")
        b = self.expr()
        st = lambda: 1
        if self.at("kw", "step"):
            self.take()
            st = self.expr()
        body = self.block(("next",))
        self.take()

        def run():
            put(a())
            try:
                while (num(get()) <= num(b())) if num(st()) >= 0 else (num(get()) >= num(b())):
                    for s in body:
                        s()
                    put(num(get()) + num(st()))
            except ExitLoop:
                pass
        return run

    def select_stmt(self):
        subject = self.expr()
        cases = []
        self.skip_ends()
        while not self.at("kw", "endselect"):
            if self.take("kw")[1] == "default":
                vals = None
            else:
                vals = [self.expr()]
                while self.at("op", ","):
                    self.take()
                    vals.append(self.expr())
            cases.append((vals, self.block(("case", "default", "endselect"))))
        self.take()

        def run():
            v = norm(subject())
            for vals, body in cases:
                if vals is None or any(norm(x()) == v for x in vals):
                    for s in body:
                        s()
                    return
        return run


def norm(v):
    return 0 if v is None else v


def num(v):
    if v is None:
        return 0
    if isinstance(v, (int, float)):
        return v
    if isinstance(v, str):
        try:
            return float(v)
        except ValueError:
            return 0
    return 1


def truth(v):
    return bool(v) if isinstance(v, (int, float, str)) else v is not None


def text(v):
    return v if isinstance(v, str) else (f"{v:g}" if isinstance(v, float) else str(norm(v)))


def coerce(val, ty):
    if isinstance(val, (Obj, Entity)) or val is None or ty == "obj":
        return val
    if ty == "$":
        return text(val)
    if ty == "#":
        return float(num(val))
    return int(math.floor(num(val) + 0.5)) if isinstance(val, float) else val


def field_get(o, key):
    return o.f.get(key, 0) if isinstance(o, Obj) else 0


def field_set(o, key, val):
    if isinstance(o, Obj):
        o.f[key] = val


ACCESS_CODE = "{ACCESS}"  # AccessCode is picked per game, so it stays a placeholder


def run_fill_room(src, name, seed=0, zone=1):
    """Runs FillRoom for room `name`. Returns {doors, items, decals, emitters, devil, cams, objects, meshes, levers}."""
    rnd = random.Random(f"{name}/{seed}")
    out = {k: [] for k in ("doors", "items", "decals", "emitters", "devil", "cams", "waypoints", "npcs", "buttons")}
    room = Obj("Rooms", x=0.0, y=0.0, z=0.0, angle=0, zone=zone, obj=Entity(), dist=0.0)
    room.f["roomtemplate"] = Obj("RoomTemplates", name=name)
    F = {}

    def fn(f):
        F[f.__name__.rstrip("_").lower()] = f
        return f

    nop = lambda *a: 0
    for n in ("EntityPickMode EntityType EntityRadius ScaleSprite EntityFX EntityBlend SpriteViewMode CatchErrors DebugLog "
              "FreeTexture FreeBrush TextureBlend EntityOrder CameraZoom GenForestGrid PlaceForest LightConeAngles AddLight "
              "CreateScreen BrushTexture PaintSurface AnimateTexture UpdateNormals ResetEntity EntityAutoFade EntityShininess "
              "CameraRange CameraFogRange CameraFogColor CameraFogMode CameraClsColor PositionTexture ScaleTexture "
              "RotateTexture SetAnimTime Animate CameraViewport MaskImage AssignElevatorObj NameEntity Stop").split():
        F[n.lower()] = nop

    @fn
    def Rnd(a, b=None):
        a, b = (0, num(a)) if b is None else (num(a), num(b))
        return rnd.uniform(min(a, b), max(a, b))

    @fn
    def Rand(a, b=None):
        a, b = (1, num(a)) if b is None else (num(a), num(b))
        return rnd.randint(int(min(a, b)), int(max(a, b)))

    F["sin"] = lambda a: math.sin(math.radians(num(a)))
    F["cos"] = lambda a: math.cos(math.radians(num(a)))
    F["floor"] = lambda a: float(math.floor(num(a)))
    F["ceil"] = lambda a: float(math.ceil(num(a)))
    F["int"] = lambda a: int(math.floor(num(a) + 0.5))
    F["float"] = lambda a: float(num(a))
    F["str"] = text
    F["abs"] = lambda a: abs(num(a))
    F["max"] = lambda a, b: max(num(a), num(b))
    F["min"] = lambda a, b: min(num(a), num(b))
    F["lower"] = lambda s: text(s).lower()
    F["left"] = lambda s, n: text(s)[:int(num(n))]
    F["right"] = lambda s, n: text(s)[-int(num(n)):] if num(n) else ""
    F["len"] = lambda s: len(text(s))
    F["instr"] = lambda s, t, a=1: text(s).find(text(t)) + 1
    F["chr"] = lambda c: chr(int(num(c)))

    @fn
    def CreatePivot(parent=None):
        return Entity("pivot", parent)

    def load(path, parent=None, *a):
        return Entity(text(path), parent if isinstance(parent, Entity) else None)
    for n in ("loadmesh_strict", "loadanimmesh_strict", "loadmesh", "loadanimmesh", "loadrmesh", "load_terrain"):
        F[n] = load
    F["loadtexture_strict"] = F["loadtexture"] = F["loadanimtexture"] = lambda path, *a: text(path)
    F["createsprite"] = lambda parent=None: Entity("sprite", parent if isinstance(parent, Entity) else None)
    F["createcamera"] = lambda *a: Entity("camera")
    F["createmesh"] = lambda *a: Entity("mesh")

    @fn
    def CopyEntity(e, parent=None):
        c = Entity(e.mesh if isinstance(e, Entity) else e, parent if isinstance(parent, Entity) else None)
        if isinstance(e, Entity):
            c.scale, c.tex = e.scale, e.tex
        return c
    F["copymesh"] = CopyEntity

    @fn
    def PositionEntity(e, x, y, z, g=0):
        if isinstance(e, Entity):
            x, y, z = num(x), num(y), num(z)
            if not truth(g) and isinstance(e.parent, Entity):
                ps = e.parent.scale if e.parent.mesh not in ("pivot",) else (1, 1, 1)
                v = apply(e.parent.m, (x * ps[0], y * ps[1], z * ps[2]))
                x, y, z = (e.parent.pos[i] + v[i] for i in range(3))
            e.pos = (float(x), float(y), float(z))
        return 0

    @fn
    def RotateEntity(e, p, y, r, g=0):
        if isinstance(e, Entity):
            e.m = rot(num(p), num(y), num(r))
        return 0

    @fn
    def TurnEntity(e, p, y, r, g=0):
        if isinstance(e, Entity):
            q = rot(num(p), num(y), num(r))
            e.m = mul(q, e.m) if truth(g) else mul(e.m, q)
        return 0

    @fn
    def MoveEntity(e, x, y, z):
        if isinstance(e, Entity):
            v = apply(e.m, (num(x), num(y), num(z)))
            e.pos = tuple(e.pos[i] + v[i] for i in range(3))
        return 0

    @fn
    def TranslateEntity(e, x, y, z, g=0):
        if isinstance(e, Entity):
            e.pos = (e.pos[0] + num(x), e.pos[1] + num(y), e.pos[2] + num(z))
        return 0

    @fn
    def EntityParent(e, p=None, g=1):
        if isinstance(e, Entity):
            e.parent = p if isinstance(p, Entity) else None
        return 0

    @fn
    def FreeEntity(e):
        if isinstance(e, Entity):
            e.freed = True
        return 0

    @fn
    def HideEntity(e):
        if isinstance(e, Entity):
            e.hidden = True
        return 0

    @fn
    def ShowEntity(e):
        if isinstance(e, Entity):
            e.hidden = False
        return 0

    @fn
    def ScaleEntity(e, x, y, z, g=0):
        if isinstance(e, Entity):
            e.scale = (num(x), num(y), num(z))
        return 0

    @fn
    def EntityTexture(e, tex, *a):
        if isinstance(e, Entity):
            e.tex = tex
        return 0

    @fn
    def EntityAlpha(e, a):
        if isinstance(e, Entity):
            e.alpha = num(a)
        return 0

    @fn
    def EntityColor(e, r, g, b):
        if isinstance(e, Entity):
            e.color = (num(r), num(g), num(b))
        return 0

    F["entitytype"] = lambda e, t, r=0: setattr(e, "collide", True) if isinstance(e, Entity) else 0
    F["entityx"] = lambda e, g=0: e.pos[0] if isinstance(e, Entity) else 0.0
    F["entityy"] = lambda e, g=0: e.pos[1] if isinstance(e, Entity) else 0.0
    F["entityz"] = lambda e, g=0: e.pos[2] if isinstance(e, Entity) else 0.0
    F["entityyaw"] = lambda e, g=0: e.yaw() if isinstance(e, Entity) else 0.0
    F["entitypitch"] = lambda e, g=0: e.pitch() if isinstance(e, Entity) else 0.0
    F["entityroll"] = lambda e, g=0: 0.0
    F["entitydistance"] = lambda a, b: math.dist(a.pos, b.pos) if isinstance(a, Entity) and isinstance(b, Entity) else 1e9
    F["meshwidth"] = F["meshheight"] = F["meshdepth"] = lambda e: 1.0
    F["countsurfaces"] = lambda e: 0
    F["countchildren"] = lambda e: 0
    F["getsurface"] = F["getsurfacebrush"] = F["getbrushtexture"] = F["getcache"] = F["getchild"] = lambda *a: 0
    F["texturename"] = F["strippath"] = lambda *a: ""
    F["pointentity"] = nop
    F["mapttemp"] = nop
    F["iszombie"] = nop

    @fn
    def CreateDoor(lvl, x, y, z, angle, r, dopen=0, big=0, keycard=0, code="", coll=0):
        big = int(num(big))
        d = Obj("Doors", open=int(truth(dopen)), dir=big, keycard=int(num(keycard)), code=text(code) if code else "", angle=num(angle),
                mtfclose=1, autoclose=0)
        d.f["frameobj"], d.f["obj"], d.f["obj2"] = Entity("doorframe"), Entity("door"), Entity("door")
        for e in (d.f["frameobj"], d.f["obj"], d.f["obj2"]):
            e.pos, e.m = (float(num(x)), float(num(y)), float(num(z))), rot(0, num(angle), 0)
        turn = rot(0, num(angle), 0)
        for i in range(2):
            s = 1 if i == 0 else -1
            off = (-432.0 * ROOM_SCALE * s, 0.7, 192.0 * ROOM_SCALE * s) if big == 1 else (0.6 * s, 0.7, -0.1 * s)
            b = Entity("button", d.f["frameobj"])
            v = apply(turn, off)
            b.pos = (num(x) + v[0], num(y) + v[1], num(z) + v[2])
            yaw = (90 if i == 0 else 270) if big == 1 else (0 if i == 0 else 180)
            b.m = mul(turn, rot(0, yaw, 0))
            d.f[("buttons", i)] = b
        d.f["_first"] = (d.f[("buttons", 0)].pos, d.f[("buttons", 1)].pos)
        out["doors"].append(d)
        return d

    @fn
    def CreateItem(nm, temp, x, y, z, *rest):
        it = Obj("Items", name=text(nm), tempname=text(temp), state=0.0, picked=0)
        it.f["collider"] = Entity("item")
        it.f["collider"].pos = (float(num(x)), float(num(y)), float(num(z)))
        it.f["itemtemplate"] = Obj("ItemTemplates", name=text(nm), tempname=text(temp))
        out["items"].append(it)
        return it

    @fn
    def CreateDecal(id_, x, y, z, pitch, yaw, roll):
        d = Obj("Decals", id=int(num(id_)), size=1.0, alpha=1.0, maxsize=1.0, blendmode=1, fx=0, obj=Entity("sprite"))
        d.f["obj"].pos = (float(num(x)), float(num(y)), float(num(z)))
        d.f["ang"] = (num(pitch), num(yaw), num(roll))
        out["decals"].append(d)
        return d

    @fn
    def CreateEmitter(x, y, z, kind):
        e = Obj("Emitters", type=int(num(kind)), obj=Entity("emitter"), size=0.03, gravity=-0.2, lifetime=200, sizechange=0.005,
                speed=0.004, randangle=20.0, achange=-0.008, minimage=0, maximage=0)
        if num(kind) == 1:
            e.f.update(sizechange=0.008, randangle=40.0, achange=-0.01, minimage=6, maximage=6)
        e.f["obj"].pos = (float(num(x)), float(num(y)), float(num(z)))
        out["emitters"].append(e)
        return e

    @fn
    def CreateDevilEmitter(x, y, z, r, pid, maxtime=2.0):
        e = Obj("DevilEmitters", particleid=int(num(pid)), maxtimer=num(maxtime), obj=Entity("emitter"), isdecongas=0)
        e.f["obj"].pos = (float(num(x)), float(num(y)), float(num(z)))
        out["devil"].append(e)
        return e

    @fn
    def CreateSecurityCam(x, y, z, r, screen=0):
        s = Obj("SecurityCams", screen=int(truth(screen)), angle=0.0, turn=0.0, followplayer=0, coffineffect=0, scrtexture=0,
                allowsaving=int(truth(screen)), renderinterval=12)
        for k in ("obj", "cameraobj", "scrobj", "scroverlay", "monitorobj", "cam"):
            s.f[k] = Entity(k)
        s.f["obj"].pos = s.f["cameraobj"].pos = (float(num(x)), float(num(y)), float(num(z)))
        out["cams"].append(s)
        return s

    @fn
    def CreateNPC(kind, x, y, z):
        n = Obj("NPCs", npctype=kind, collider=Entity("npc"), obj=Entity("npc"))
        n.f["collider"].pos = (float(num(x)), float(num(y)), float(num(z)))
        out["npcs"].append(n)
        return n

    @fn
    def CreateButton(x, y, z, p, yaw, r=0):
        b = Entity("button")
        b.pos, b.m = (float(num(x)), float(num(y)), float(num(z))), rot(num(p), num(yaw), num(r))
        out["buttons"].append(b)
        return b

    @fn
    def CreateWaypoint(x, y, z, d, r):
        w = Obj("WayPoints", x=num(x), y=num(y), z=num(z), door=d)
        out["waypoints"].append(w)
        return w
    F["createdrawportal"] = lambda *a: Obj("DrawPortal")

    consts = {"roomscale": ROOM_SCALE, "r": room, "hit_map": 1, "accesscode": ACCESS_CODE, "clipboard": 0}
    for m in ("doorobj", "buttonobj", "leverobj", "leverbaseobj", "doorframeobj", "monitor", "monitor2", "monitor3", "lightconemodel",
              "buttonkeyobj", "buttoncodeobj", "buttonscannerobj", "camobj", "cambaseobj", "classdobj", "guardobj"):
        consts[m] = Entity(m)
    ip = Interp(src, F, consts)
    ip.types["r"] = "obj"
    ip.types["roomscale"] = "#"
    for s in ip.block(()):
        s()
    out["room"] = room
    out["vars"] = ip.vars
    return out


def room_tokens(src, name):
    """FillRoom cut down to the Case blocks of one room, tokenized."""
    keep, on, inside = [], True, False
    for line in src.split("\n"):
        code = line.split(";")[0].rstrip()
        if re.match(r"^\tSelect r\\RoomTemplate", code):
            inside = True
        elif inside and re.match(r"^\tEnd Select", code):
            inside, on = False, True
        elif inside and re.match(r"^\t\tCase ", code):
            on = name in re.findall(r'"([^"]+)"', code)
        if on:
            keep.append(line)
    return tokenize("\n".join(keep))


def fill_room_source(path):
    with open(path, encoding="latin1") as f:
        text_ = f.read()
    a = text_.index("Function FillRoom(")
    a = text_.index("\n", a) + 1
    return text_[a:text_.index("\nEnd Function", a)]
