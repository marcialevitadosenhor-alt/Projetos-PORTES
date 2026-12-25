#!/usr/bin/env python3
"""Cenas 3D do jogo (data.js + .glb) -> wN.scn (big-endian) e worlds.txt. uso: convert_3d.py <Game> <data> [cena...]"""
import sys, io, json, struct, math, pathlib
import numpy as np
from PIL import Image

src, out = map(pathlib.Path, sys.argv[1:3])
ONLY = sys.argv[3:]
FPS = 12
DTYPE = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

def norm_resource(name):
    return str(name).replace("\\\\", "/").replace("\\", "/").lower()

def resources():
    s = (src / "data.js").read_text(encoding="utf-8")
    d = json.JSONDecoder().raw_decode(s[s.index("{"):])[0]
    return d, {norm_resource(r["name"]): r["file"] for r in d["resources"]["resources"]}

_resource_files = None

def resource_path(res, name):
    global _resource_files
    raw = res.get(norm_resource(name), str(name).replace("\\\\", "/").replace("\\", "/"))
    path = src / raw
    if path.is_file():
        return path
    if _resource_files is None:
        _resource_files = {p.name.lower(): p for p in src.rglob("*") if p.is_file()}
    return _resource_files.get(pathlib.PurePosixPath(norm_resource(raw)).name)

def qmat(q):
    x, y, z, w = q
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                     [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                     [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])

def trs(n, over):
    if "matrix" in n and not over:
        return np.array(n["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    m[:3, :3] = qmat(over.get("rotation", n.get("rotation", [0, 0, 0, 1]))) * np.array(over.get("scale", n.get("scale", [1, 1, 1])))
    m[:3, 3] = over.get("translation", n.get("translation", [0, 0, 0]))
    return m

class Glb:
    def __init__(self, path):
        b = path.read_bytes()
        n = struct.unpack_from("<I", b, 12)[0]
        self.j = json.loads(b[20:20 + n])
        self.bin = b[28 + n:]
        self.path = path
        # buffer 0 e o bloco binario; os demais sao arquivos externos ao lado do modelo
        self.buffers = [(path.parent / b["uri"]).read_bytes() if "uri" in b else self.bin for b in self.j.get("buffers", [])]
        if "EXT_meshopt_compression" in self.j.get("extensionsRequired", []) or \
           "KHR_draco_mesh_compression" in self.j.get("extensionsRequired", []):
            raise ValueError("compressao nao suportada")

    def acc(self, i):
        a = self.j["accessors"][i]
        t = np.dtype(DTYPE[a["componentType"]])
        nc, count = NCOMP[a["type"]], a["count"]
        # Accessors sem bufferView e sparse sao validos no glTF: baseiam-se em zeros.
        x = np.zeros((count, nc), dtype=t)
        if "bufferView" in a:
            v = self.j["bufferViews"][a["bufferView"]]
            off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
            stride = v.get("byteStride") or nc * t.itemsize
            raw = np.frombuffer(self.buffers[v["buffer"]], np.uint8,
                                (count - 1) * stride + nc * t.itemsize, off)
            rows = np.lib.stride_tricks.as_strided(raw, (count, nc * t.itemsize), (stride, 1))
            x = np.ascontiguousarray(rows).view(t).reshape(count, nc)
        if "sparse" in a:
            sp = a["sparse"]
            iv = self.j["bufferViews"][sp["indices"]["bufferView"]]
            it = np.dtype(DTYPE[sp["indices"]["componentType"]])
            io = iv.get("byteOffset", 0) + sp["indices"].get("byteOffset", 0)
            ids = np.frombuffer(self.buffers[iv["buffer"]], dtype=it, count=sp["count"], offset=io).astype(np.int64)
            vv = self.j["bufferViews"][sp["values"]["bufferView"]]
            vo = vv.get("byteOffset", 0) + sp["values"].get("byteOffset", 0)
            values = np.frombuffer(self.buffers[vv["buffer"]], dtype=t, count=sp["count"] * nc, offset=vo).reshape(sp["count"], nc)
            x[ids] = values
        if a.get("normalized"):
            if np.issubdtype(t, np.signedinteger):
                x = np.maximum(x.astype(float) / np.iinfo(t).max, -1.0)
            else:
                x = x.astype(float) / np.iinfo(t).max
        return x

    def image(self, tex):
        t = self.j["textures"][tex]
        i = t.get("source", t.get("extensions", {}).get("EXT_texture_webp", {}).get("source"))
        im = self.j["images"][i]
        if "bufferView" in im:
            v = self.j["bufferViews"][im["bufferView"]]
            off = v.get("byteOffset", 0)
            source = io.BytesIO(self.buffers[v["buffer"]][off:off + v["byteLength"]])
        else:
            source = self.path.parent / im["uri"]
        # Copia o pixel data e fecha o arquivo/BytesIO imediatamente; cenas grandes abrem centenas de texturas.
        with Image.open(source) as image_file:
            image = image_file.convert("RGBA").copy()
        return i, image

    def pose(self, anim, time):
        """matriz de mundo de cada no no instante time da animacao."""
        over = {}
        if anim is not None:
            for ch in anim["channels"]:
                node, path = ch["target"].get("node"), ch["target"]["path"]
                if node is None or path == "weights": continue
                sm = anim["samplers"][ch["sampler"]]
                t, v = self.acc(sm["input"])[:, 0], self.acc(sm["output"]).astype(float)
                if sm.get("interpolation") == "CUBICSPLINE": v = v[1::3]
                k = max(0, min(len(t) - 1, int(np.searchsorted(t, time, "right")) - 1))
                val = v[k]
                if k + 1 < len(t) and time > t[k] and sm.get("interpolation") != "STEP":
                    f = (time - t[k]) / max(t[k + 1] - t[k], 1e-6)
                    nxt = v[k + 1]
                    if path == "rotation" and np.dot(val, nxt) < 0: nxt = -nxt
                    val = val * (1 - f) + nxt * f
                    if path == "rotation": val = val / np.linalg.norm(val)
                over.setdefault(node, {})[path] = val
        nodes = self.j["nodes"]
        world = [None] * len(nodes)
        def walk(i, m):
            world[i] = m @ trs(nodes[i], over.get(i, {}))
            for c in nodes[i].get("children", []): walk(c, world[i])
        sc = self.j["scenes"][self.j.get("scene", 0)]
        for r in sc["nodes"]: walk(r, np.eye(4))
        return world

    def parts(self, maxf):
        """[(chave_textura, imagem, uv, rgba, pos[quadros, v, 3])] ja expandidos em triangulos, e o fps."""
        anims = self.j.get("animations", [])
        anim = anims[0] if maxf > 1 and anims else None
        frames, fps = [0.0], 1.0
        if anim:
            dur = max(float(self.acc(s["input"])[-1, 0]) for s in anim["samplers"])
            n = max(1, min(maxf, int(dur * FPS)))
            frames = [dur * i / n for i in range(n)]
            fps = n / dur if dur > 0 else 1.0
        poses = [self.pose(anim, t) for t in frames]
        res = []
        for ni, node in enumerate(self.j["nodes"]):
            if "mesh" not in node or poses[0][ni] is None: continue
            skin = self.j["skins"][node["skin"]] if "skin" in node else None
            ibm = self.acc(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1) if skin and "inverseBindMatrices" in skin else None
            for pr in self.j["meshes"][node["mesh"]]["primitives"]:
                if pr.get("mode", 4) != 4: continue
                at = pr["attributes"]
                p = self.acc(at["POSITION"]).astype(float)
                p = np.c_[p, np.ones(len(p))]
                idx = self.acc(pr["indices"])[:, 0].astype(int) if "indices" in pr else np.arange(len(p))
                pos = []
                for w in poses:
                    if skin:
                        jm = np.stack([w[j] for j in skin["joints"]])
                        if ibm is not None: jm = jm @ ibm
                        ji = self.acc(at["JOINTS_0"]).astype(int)
                        jw = self.acc(at["WEIGHTS_0"]).astype(float)
                        jw = jw / np.maximum(jw.sum(1, keepdims=True), 1e-6)
                        m = (jm[ji] * jw[:, :, None, None]).sum(1)
                        q = np.einsum("vij,vj->vi", m, p)
                    else:
                        q = p @ w[ni].T
                    pos.append(q[idx, :3])
                pos = np.stack(pos)
                mat = self.j["materials"][pr["material"]] if "material" in pr else {}
                pbr = mat.get("pbrMetallicRoughness", {})
                color = np.array(pbr.get("baseColorFactor", [1, 1, 1, 1]), float)
                color[:3] = color[:3] ** (1 / 2.2)  # fator linear -> sRGB
                rgba = np.tile(color, (len(idx), 1))
                if "COLOR_0" in at:
                    c = self.acc(at["COLOR_0"]).astype(float)[idx]
                    rgba[:, :c.shape[1]] *= c ** (1 / 2.2)
                if "KHR_materials_unlit" not in mat.get("extensions", {}):
                    tri = pos[0].reshape(-1, 3, 3)
                    nr = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
                    nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-9)
                    light = 0.6 + 0.4 * np.abs(nr @ np.array([0.35, 0.85, 0.4]))
                    rgba[:, :3] *= np.repeat(light, 3)[:, None]
                # material OPAQUE ignora o alfa; sem isto o shader recortava buracos nos modelos
                opaque = mat.get("alphaMode", "OPAQUE") == "OPAQUE"
                if opaque: rgba[:, 3] = 1
                key, img, uv = None, None, np.zeros((len(idx), 2))
                bt = pbr.get("baseColorTexture")
                if bt:
                    try:
                        i, img = self.image(bt["index"])
                        key = f"{self.path.name}#{i}{opaque}"
                        if opaque: img = img.convert("RGB")
                        uvs = self.acc(at[f"TEXCOORD_{bt.get('texCoord', 0)}"]).astype(float)
                        tt = bt.get("extensions", {}).get("KHR_texture_transform")
                        if tt:
                            c, s = math.cos(tt.get("rotation", 0)), math.sin(tt.get("rotation", 0))
                            sx, sy = tt.get("scale", [1, 1])
                            uvs = (uvs * [sx, sy]) @ np.array([[c, -s], [s, c]]) + tt.get("offset", [0, 0])
                        uv = uvs[idx]
                    except (OSError, KeyError) as e:
                        print("  textura ignorada", self.path.name, e)
                res.append((key, img, uv, rgba, pos))
        return res, fps

class Scene:
    def __init__(self, texmax):
        self.collider = False
        self.texmax, self.tex, self.texids, self.static, self.anim = texmax, [], {}, {}, []
        self.solid, self.start = [], None
        self.texture(None, Image.new("RGBA", (8, 8), "white"))

    def texture(self, key, img):
        if key not in self.texids:
            im = img.convert("RGBA")
            size = [min(self.texmax, max(8, 1 << round(math.log2(v)))) for v in im.size]
            self.texids[key] = len(self.tex)
            self.tex.append(im.resize(size, Image.LANCZOS))
        return self.texids[key]

    def add(self, key, img, uv, rgba, pos, fps):
        t = 0 if img is None else self.texture(key, img)
        if len(pos) > 1:
            self.anim.append((t, fps, uv, rgba, pos))
        else:
            self.static.setdefault(t, []).append((uv, rgba, pos[0]))

    def write(self, path, cam):
        meshes = [(t, 1.0, np.concatenate([g[0] for g in l]), np.concatenate([g[1] for g in l]),
                   np.concatenate([g[2] for g in l])[None]) for t, l in self.static.items()] + self.anim
        # malha parada dividida em celulas de 1500 unidades: a camera descarta o que nao ve
        split = []
        for t, fps, uv, c, p in meshes[:len(self.static)]:
            cell = np.floor(p[0].reshape(-1, 3, 3).mean(1)[:, [0, 2]] / 1500).astype(int)
            keys, which = np.unique(cell, axis=0, return_inverse=True)
            for k in range(len(keys)):
                m = np.repeat(which.ravel() == k, 3)
                split.append((t, fps, uv[m], c[m], p[:, m]))
        meshes = split + meshes[len(self.static):]
        chunks = [(t, fps, uv[i:i + 65535], c[i:i + 65535], p[:, i:i + 65535])
                  for t, fps, uv, c, p in meshes for i in range(0, len(uv), 65535)]
        with open(path, "wb") as f:
            f.write(struct.pack(">4sII6f", b"SCN1", len(self.tex), len(chunks), *cam))
            for im in self.tex:
                r, g, b, a = im.split()
                f.write(struct.pack(">II", *im.size) + Image.merge("RGBA", (a, r, g, b)).tobytes())
            for t, fps, uv, c, p in chunks:
                f.write(struct.pack(">IIIf", t, len(p), len(uv), fps))
                f.write(p.astype(">f4").tobytes())
                col = (np.clip(c, 0, 1) * 255 + .5).astype(np.uint32)
                v = np.empty(len(uv), dtype=[("uv", ">f4", 2), ("c", ">u4")])
                v["uv"] = uv
                v["c"] = col[:, 3] << 24 | col[:, 2] << 16 | col[:, 1] << 8 | col[:, 0]  # x=r na GPU
                f.write(v.tobytes())
        return sum(len(u) for _, _, u, _, _ in chunks) // 3

def rot(rx, ry, rz):
    """Euler 'ZYX' do three.js, em graus."""
    a, b, c = map(math.radians, (rx, ry, rz))
    x = np.array([[1, 0, 0], [0, math.cos(a), -math.sin(a)], [0, math.sin(a), math.cos(a)]])
    y = np.array([[math.cos(b), 0, math.sin(b)], [0, 1, 0], [-math.sin(b), 0, math.cos(b)]])
    z = np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    return z @ y @ x

def place_model(scene, glb, c, inst, maxf):
    parts, fps = glb.parts(maxf)
    if not parts:
        print("  MODELO SEM MALHA:", glb.path.name,
              "nodes=", len(glb.j.get("nodes", [])),
              "meshes=", len(glb.j.get("meshes", [])),
              "scene_nodes=", glb.j.get("scenes", [{}])[glb.j.get("scene", 0)].get("nodes", []),
              "animations=", len(glb.j.get("animations", [])))
        return
    r = rot(c.get("rotationX", 0), c.get("rotationY", 0), c.get("rotationZ", 0))
    turned = [p @ r.T for *_, p in parts]
    lo = np.min([t[0].min(0) for t in turned], 0)
    hi = np.max([t[0].max(0) for t in turned], 0)
    size = np.maximum(hi - lo, 1e-6)
    custom = inst.get("customSize")
    dim = np.array([inst["width"] if custom else c.get("width", 100), inst["height"] if custom else c.get("height", 100),
                    inst.get("depth") or c.get("depth", 100)], float)
    scale = dim / size
    if c.get("keepAspectRatio"):
        scale = np.repeat(scale.min(), 3)
    dim = size * scale
    zero = np.array([-lo[0], hi[1], -lo[2]]) / size
    o = {"ModelOrigin": zero, "ObjectCenter": np.array([.5, .5, .5]), "BottomCenterZ": np.array([.5, .5, 0])}.get(
        c.get("originLocation"), np.zeros(3))
    corner = np.array([inst.get("x", 0), inst.get("y", 0), inst.get("z", 0)], float) - o * dim
    center = corner + dim / 2
    turn = rot(inst.get("rotationX", 0), inst.get("rotationY", 0), inst.get("angle", 0))
    for (key, img, uv, rgba, _), t in zip(parts, turned):
        # coordenadas GDevelop: y para baixo na tela, z para cima
        g = np.stack([(t[..., 0] - lo[0]), (hi[1] - t[..., 1]), (t[..., 2] - lo[2])], -1) * scale + corner
        g = (g - center) @ turn.T + center
        if scene.collider:
            scene.solid.append(g[0][:, [0, 2, 1]])
        else:
            scene.add(key, img, uv, rgba, g[..., [0, 2, 1]], fps)

FACES = {  # cantos (x, y, z) do cubo unitario GDevelop, na ordem sup-esq, sup-dir, inf-dir, inf-esq
    "front": [(0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)], "back": [(1, 0, 0), (0, 0, 0), (0, 1, 0), (1, 1, 0)],
    "left": [(0, 0, 1), (0, 1, 1), (0, 1, 0), (0, 0, 0)], "right": [(1, 1, 1), (1, 0, 1), (1, 0, 0), (1, 1, 0)],
    "top": [(0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)], "bottom": [(0, 1, 1), (1, 1, 1), (1, 1, 0), (0, 1, 0)]}

def place_cube(scene, res, c, inst):
    custom = inst.get("customSize")
    dim = np.array([inst["width"] if custom else c.get("width", 100), inst["height"] if custom else c.get("height", 100),
                    inst.get("depth") or c.get("depth", 100)], float)
    corner = np.array([inst.get("x", 0), inst.get("y", 0), inst.get("z", 0)], float)
    center = corner + dim / 2
    turn = rot(inst.get("rotationX", 0), inst.get("rotationY", 0), inst.get("angle", 0))
    for face, quad in FACES.items():
        if not c.get(f"{face}FaceVisible", True): continue
        name = c.get(f"{face}FaceResourceName", "")
        file = resource_path(res, name) if name else None
        try:
            if file is None and name: raise FileNotFoundError(f"textura de cubo ausente: {name}")
            if file is not None:
                with Image.open(file) as image_file: img = image_file.convert("RGBA").copy()
            else: img = None
        except (OSError, ValueError) as e:
            print("  textura 3D ignorada", name, repr(e)); img = None
        if img is None and scene.collider:
            g = (np.array(quad, float) * dim + corner - center) @ turn.T + center
            scene.solid.append(g[[0, 1, 2, 0, 2, 3]][:, [0, 2, 1]])
        if img is None: continue  # face sem textura: caixas de colisao (NativeBox_*, Player), invisiveis no jogo
        g = (np.array(quad, float) * dim + corner - center) @ turn.T + center
        order = [0, 1, 2, 0, 2, 3]
        uv = np.array([(0, 0), (1, 0), (1, 1), (0, 1)], float)[order]
        shade = {"top": 1.0, "front": .9, "back": .75}.get(face, .7)
        rgba = np.tile([shade] * 3 + [1], (6, 1)).astype(float)
        if img and c.get(f"{face}FaceResourceRepeat"):  # textura repetida em vez de esticada
            q = np.array(quad, float) * dim
            uv = uv * [np.linalg.norm(q[1] - q[0]) / img.width, np.linalg.norm(q[3] - q[0]) / img.height]
        scene.add(file, img, uv, rgba, g[order][:, [0, 2, 1]][None], 1.0)

def camera(scene):
    pts = [g[2] for l in scene.static.values() for g in l] + [p[0] for *_, p in scene.anim]
    p = np.concatenate(pts)
    lo, hi = np.percentile(p, 2, 0), np.percentile(p, 98, 0)
    mid, ext = (lo + hi) / 2, float(max((hi - lo).max(), 1))
    pos = [mid[0], lo[1] + (hi[1] - lo[1]) * .6, hi[2] + ext * .35]
    pitch = math.atan2(mid[1] - pos[1], pos[2] - mid[2])
    return (*pos, 0.0, pitch, ext)

def layout_instances(layout):
    base = list(layout.get("instances", []))
    nested = [i for layer in layout.get("layers", []) for i in layer.get("instances", [])]
    if not nested: return base
    seen, merged = set(), []
    for inst in base + nested:
        marker = inst.get("persistentUuid") or inst.get("instanceId") or json.dumps(inst, sort_keys=True, ensure_ascii=False)
        if marker not in seen:
            seen.add(marker); merged.append(inst)
    return merged

def runtime_script_instances(root, layout, objects):
    """Extrai instancias 3D criadas por eventos GDevelop em code*.js."""
    if layout.get("name") != "luna_end":
        return []
    import re
    created = []
    script_count = 0
    map_count = 0
    call_count = 0
    for path in sorted(root.rglob("code*.js")):
        try:
            source = path.read_text(encoding="utf-8")
        except (OSError, UnicodeError):
            continue
        script_count += 1
        maps = {}
        for m in re.finditer(r'(gdjs\.[A-Za-z0-9_$]+\.mapOf[A-Za-z0-9_$]+)\s*=\s*Hashtable\.newFrom\(\{\s*"([^"]+)"\s*:\s*gdjs\.[A-Za-z0-9_$]+\.(GD[A-Za-z0-9_$]+)Objects\d+', source):
            maps[m.group(1)] = (m.group(2), m.group(3))
        map_count += len(maps)
        for call in re.finditer(r'gdjs\.evtTools\.object\.createObjectOnScene\(runtimeScene,\s*(gdjs\.[A-Za-z0-9_$]+\.mapOf[A-Za-z0-9_$]+),\s*(-?[0-9.]+),\s*(-?[0-9.]+),\s*"[^"]*"\)', source):
            call_count += 1
            map_name, x, y = call.group(1), float(call.group(2)), float(call.group(3))
            info = maps.get(map_name)
            if not info:
                continue
            name, array_name = info
            obj = objects.get(name)
            if not obj or obj.get("type") != "Scene3D::Model3DObject":
                continue
            # O setZ pertence ao mesmo bloco de criação; limitar a busca evita capturar outro evento.
            tail = source[call.end():call.end()+1800]
            zm = re.search(re.escape(array_name) + r'Objects\d+\[i\]\.getBehavior\("Object3D"\)\.setZ\((-?[0-9.]+)\)', tail)
            z = float(zm.group(1)) if zm else 0.0
            created.append({"name": name, "x": x, "y": y, "z": z})
    print("  PARSER LUNA:", script_count, "scripts,", map_count, "mapas,", call_count, "chamadas,", len(created), "instancias 3D")
    # Deduplica cópias idênticas sem apagar instâncias repetidas em posições diferentes.
    unique, seen = [], set()
    for inst in created:
        key = (inst["name"], inst["x"], inst["y"], inst["z"])
        if key not in seen:
            seen.add(key)
            unique.append(inst)
    return unique

def main():
    data, res = resources()
    out.mkdir(parents=True, exist_ok=True)
    globs = {o["name"]: o for o in data["objects"]}
    cache, worlds, conversion_errors = {}, [], []
    dynamic_instances_by_layout = {}
    def glb(name):
        if name not in cache:
            try:
                file = resource_path(res, name)
                if file is None: raise FileNotFoundError(f"recurso 3D ausente: {name}")
                cache[name] = Glb(file)
            except (OSError, ValueError) as e:
                conversion_errors.append(f"modelo {name}: {e}")
                print("  ERRO: modelo nao convertido", name, e); cache[name] = None
        return cache[name]

    def save(title, scene):
        vertices = sum(len(g[0]) for l in scene.static.values() for g in l) + sum(len(a[2]) for a in scene.anim)
        if vertices < 3:
            print(f"  SEM GEOMETRIA VISIVEL: {title} ({vertices} vertices, {len(scene.solid)} malhas de colisao, inicio={scene.start})")
            return
        file = f"w{len(worlds)}.scn"
        tris = scene.write(out / file, camera(scene))
        print(f"{file} {title}: {tris} triangulos, {len(scene.tex)} texturas, {(out / file).stat().st_size >> 20} MB")
        if scene.solid and scene.start:
            tri = np.concatenate(scene.solid).reshape(-1, 9)
            (out / file.replace(".scn", ".col")).write_bytes(struct.pack(">I4f", len(tri), *scene.start) + tri.astype(">f4").tobytes())
            print(f"  colisao: {len(tri)} triangulos")
        worlds.append(f"{title}|{file}\n")

    for l in data["layouts"]:
        instances = layout_instances(l)
        if l["name"] == "luna_end":
            dynamic_instances = runtime_script_instances(src, l, {**globs, **{o["name"]: o for o in l["objects"]}})
            dynamic_instances_by_layout[l["name"]] = dynamic_instances
            print("  INSTANCIAS DINAMICAS:", len(dynamic_instances))
            instances += dynamic_instances
        if l["name"] in ("luna_end", "Only Up", "Only Up Chained"):
            print("  DIAGNOSTICO LAYOUT:", l["name"], "keys=", sorted(l.keys()))
            print("  DIAGNOSTICO LAYERS:", [(v.get("name"), sorted(v.keys()), len(v.get("instances", []))) for v in l.get("layers", [])])
            local_objects = {o["name"]: o for o in l.get("objects", [])}
            print("  DIAGNOSTICO TIPOS LOCAIS:", sorted({o.get("type", "?") for o in local_objects.values()}))
            print("  DIAGNOSTICO OBJETOS 3D:", [(n, o.get("type"), o.get("content", {})) for n, o in local_objects.items() if "3D" in o.get("type", "")][:80])
            print("  DIAGNOSTICO INSTANCIAS:", [(i.get("name"), local_objects.get(i.get("name"), globs.get(i.get("name"), {})).get("type", "nao encontrado")) for i in instances])
            print("  DIAGNOSTICO EVENTOS:", json.dumps(l.get("events", l.get("eventsSheet", {})), ensure_ascii=False)[:12000])
        if ONLY and l["name"] not in ONLY: continue
        objs = {**globs, **{o["name"]: o for o in l["objects"]}}
        three = [(objs[i["name"]], i) for i in instances
                 if objs.get(i["name"], {}).get("type") in ("Scene3D::Model3DObject", "Scene3D::Cube3DObject")]
        # Cube3D-only layouts tambem sao fases 3D validas (nao descartar por falta de Model3D).
        if not three: continue
        # Cenas muito grandes precisam de um orçamento de textura menor no Xbox 360.
        # Mantém geometria, colisões e objetos; reduz somente a resolução máxima
        # das texturas de cenários com mais de 200 objetos 3D.
        tex_budget = 128 if len(three) > 200 else (256 if len(three) > 50 else 512)
        print(f"  orçamento de textura: {tex_budget}px ({len(three)} objetos 3D)")
        scene = Scene(tex_budget)
        for o, inst in three:
            c = o["content"]
            name = o["name"]
            scene.collider = name.endswith("_Collision") or name.startswith("NativeBox") or "Wall" in name and "Ride" in name
            if name == "Player":
                h = float(inst.get("depth") or c.get("depth", 100))
                scene.start = (inst.get("x", 0), inst.get("z", 0) + h, inst.get("y", 0), h)
                continue
            try:
                if o["type"] == "Scene3D::Cube3DObject":
                    place_cube(scene, res, c, inst)
                else:
                    model = glb(c["modelResourceName"])
                    if model is None:
                        raise ValueError(f"modelo ausente: {c.get('modelResourceName')}")
                    # Cenas grandes mantem amostras de animacao; uma unica pose congelava personagens.
                    place_model(scene, model, c, inst, 12 if len(three) <= 50 else 6)
            except (KeyError, ValueError, OSError) as e:
                conversion_errors.append(f"{l['name']}/{o['name']}: {e}")
                print("  ERRO: objeto 3D nao convertido", o["name"], repr(e))
        # fases sem malha de colisao propria: o que aparece parado vira chao e parede
        if not scene.solid:
            scene.solid = [g[2] for lst in scene.static.values() for g in lst]
        if scene.solid and not scene.start:
            p = np.concatenate(scene.solid)
            mid = np.median(p, 0)
            scene.start = (float(mid[0]), float(mid[1]) + 200, float(mid[2]), 150.0)
        visible_vertices = sum(len(g[0]) for group in scene.static.values() for g in group) + sum(len(a[2]) for a in scene.anim)
        print(f"  auditoria {l['name']}: {len(three)} objetos 3D, {visible_vertices} vertices visiveis, {len(scene.solid)} malhas de colisao, inicio={scene.start}")
        if visible_vertices < 300:
            for obj, inst in three:
                content = obj.get("content", {})
                print("    OBJETO 3D:", obj["name"], obj["type"],
                      "modelo=", content.get("modelResourceName"),
                      "pos=", (inst.get("x", 0), inst.get("y", 0), inst.get("z", 0)),
                      "size=", (inst.get("width"), inst.get("height"), inst.get("depth")))
        save(l["name"], scene)

    # visualizador: cada modelo animado do jogo, sozinho, com a primeira animacao do proprio arquivo
    for path in sorted(src.glob("*.glb")):
        if ONLY and path.name not in ONLY: continue
        g = glb(path.name)
        if not g or not g.j.get("animations"): continue
        scene = Scene(512)
        try:
            place_model(scene, g, {"rotationX": 90, "keepAspectRatio": True, "originLocation": "BottomCenterZ",
                                   "width": 200, "height": 200, "depth": 200}, {"x": 0, "y": 0, "z": 0}, 24)
        except (KeyError, ValueError, OSError) as e:
            print("  animado ignorado", path.name, repr(e)); continue
        title = path.stem.split("_", 2)[-1] if path.stem.startswith("BB368_") else path.stem
        save("Modelo " + title[:36], scene)
    (out / "worlds.txt").write_text("".join(worlds))
    # Auditoria automatica: toda layout com objetos 3D deve ser contabilizada.
    exported = {line.split("|", 1)[0] for line in worlds}
    audit = []
    missing = []
    for layout in data["layouts"]:
        if ONLY and layout["name"] not in ONLY:
            continue
        objs = {**globs, **{o["name"]: o for o in layout["objects"]}}
        audited_instances = layout_instances(layout)
        audited_instances += dynamic_instances_by_layout.get(layout["name"], [])
        count = sum(1 for inst in audited_instances
                    if objs.get(inst["name"], {}).get("type") in
                    ("Scene3D::Model3DObject", "Scene3D::Cube3DObject"))
        if count:
            ok = layout["name"] in exported
            audit.append(f"{'OK' if ok else 'MISSING'}|{layout['name']}|{count} objetos 3D\\n")
            if not ok:
                missing.append(layout["name"])
    (out / "worlds_audit.txt").write_text("".join(audit))
    if missing:
        conversion_errors.extend(f"fase sem geometria exportada: {name}" for name in missing)
    if conversion_errors:
        raise RuntimeError("Conversao 3D incompleta; consulte worlds_audit.txt: " + " | ".join(conversion_errors[:20]))

main()
