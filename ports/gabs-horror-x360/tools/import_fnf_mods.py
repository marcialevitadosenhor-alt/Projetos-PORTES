#!/usr/bin/env python3
"""Import standard FNF charts from Sonic.EXE / Fanon Chara ZIPs to CHR1.
Chart-only: Lua/HScript, custom events, shaders, stages and cutscenes are not executed.
"""
import argparse, json, pathlib, re, struct, zipfile

MAX_NOTES = 20000
REC = struct.Struct(">IHBBB3x")

def read_json(z, name):
    return json.loads(z.read(name).decode("utf-8-sig"))

def payload(data):
    if not isinstance(data, dict):
        return {}
    nested = data.get("song")
    # Kade stores song as a title string; Psych may wrap chart data in an object.
    return nested if isinstance(nested, dict) else data

def extract_chart(z, name):
    song = payload(read_json(z, name))
    out = []
    for sec in song.get("notes", []):
        if not isinstance(sec, dict):
            continue
        must_hit = bool(sec.get("mustHitSection", False))
        for note in sec.get("sectionNotes", []):
            if not isinstance(note, list) or len(note) < 2:
                continue
            try:
                ms = int(round(float(note[0])))
                raw_lane = int(note[1])
                hold = int(round(float(note[2] or 0))) if len(note) > 2 else 0
            except (TypeError, ValueError, OverflowError):
                continue
            if ms < 0 or raw_lane < 0:
                continue
            lane = raw_lane % 4
            player = int(must_hit != (raw_lane >= 4))
            out.append((ms, max(0, min(65535, hold)), lane, 0, player))
    out.sort(key=lambda n: n[0])
    if not out:
        return None, "chart sem notas padrao"
    if len(out) > MAX_NOTES:
        return None, f"{len(out)} notas excedem limite CHR1 ({MAX_NOTES})"
    blob = bytearray(b"CHR1" + struct.pack(">I", len(out)))
    for row in out:
        blob += REC.pack(*row)
    return bytes(blob), None

def chart_paths(z, game):
    paths = []
    for name in z.namelist():
        low = name.lower()
        if not low.endswith(".json"):
            continue
        if game == "sonic-exe":
            match = re.search(r"/assets/data/[^/]+/[^/]+\.json$", low)
        else:
            match = re.search(r"/mods/vs fanoncharav3/data/[^/]+/[^/]+\.json$", low)
        if not match or low.endswith(("/meta.json", "/events.json", "/dialogue.json")):
            continue
        paths.append(name)
    return sorted(paths)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sonic")
    ap.add_argument("--chara")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    if not args.sonic and not args.chara:
        ap.error("informe --sonic e/ou --chara")
    out = pathlib.Path(args.out)
    dest = out / "mods"
    dest.mkdir(parents=True, exist_ok=True)
    manifest = {"format":"GABS_MODS_V1","note_format":"CHR1","record_bytes":REC.size,"mods":[],
      "limitations":["Apenas charts FNF padrao sao convertidos.",
      "Scripts Lua/HScript, eventos customizados, shaders, stages e cutscenes nao sao executados.",
      "Audio e sprites precisam de conversao propria antes de serem usados no Xbox 360."]}
    total = 0
    archives = [(game, archive) for game, archive in (("sonic-exe", args.sonic), ("fanon-chara", args.chara)) if archive]
    for game, archive in archives:
        entries = []
        with zipfile.ZipFile(archive) as z:
            for source in chart_paths(z, game):
                blob, error = extract_chart(z, source)
                slug = re.sub(r"[^a-z0-9_-]+", "-", game + "-" + pathlib.PurePosixPath(source).parent.name + "-" + pathlib.PurePosixPath(source).stem).strip("-").lower()[:80]
                item = {"id":slug,"source_chart":source}
                if error:
                    item.update(status="manual",reason=error)
                else:
                    target = dest / (slug + ".chr")
                    target.write_bytes(blob)
                    item.update(status="chart-converted",chart="mods/"+target.name,note_count=struct.unpack(">I",blob[4:8])[0])
                    total += 1
                entries.append(item)
        manifest["mods"].append({"id":game,"source_archive":pathlib.Path(archive).name,"charts":entries})
    manifest["converted_chart_count"] = total
    (out/"mods_manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    print("Charts convertidos:", total)
    for mod in manifest["mods"]:
        ok = sum(x["status"]=="chart-converted" for x in mod["charts"])
        print(f'{mod["id"]}: {ok}/{len(mod["charts"])}')

if __name__ == "__main__":
    main()
