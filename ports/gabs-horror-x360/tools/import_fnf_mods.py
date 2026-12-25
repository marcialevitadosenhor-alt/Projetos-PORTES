#!/usr/bin/env python3
"""Convert standard FNF charts and OGG audio into Gabs CHR1 + IMA ADPCM WAV."""
import argparse, hashlib, json, pathlib, re, struct, subprocess, tempfile, zipfile

MAX_NOTES = 20000
REC = struct.Struct(">IHBBB3x")

def read_json(z, name):
    return json.loads(z.read(name).decode("utf-8-sig"))

def payload(data):
    if not isinstance(data, dict):
        return {}
    nested = data.get("song")
    return nested if isinstance(nested, dict) else data

def extract_chart(z, name):
    song = payload(read_json(z, name))
    out = []
    custom_types = {}
    kind_map = {"hurt note":1, "suicide":2, "muddle":3, "majin":4}
    unsupported_types = set()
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
            note_type = str(note[3]).strip() if len(note) > 3 and note[3] else ""
            kind = kind_map.get(note_type.lower(), 0)
            if note_type:
                custom_types[note_type] = custom_types.get(note_type, 0) + 1
                if note_type.lower() not in kind_map:
                    unsupported_types.add(note_type)
            out.append((ms, max(0, min(65535, hold)), lane, kind, player))
    out.sort(key=lambda n: n[0])
    if not out:
        return None, "chart sem notas padrao", {}
    if len(out) > MAX_NOTES:
        return None, f"{len(out)} notas excedem limite CHR1 ({MAX_NOTES})", {}
    blob = bytearray(b"CHR1" + struct.pack(">I", len(out)))
    for row in out:
        blob += REC.pack(*row)
    return bytes(blob), None, {"custom_note_types":custom_types,"unsupported_note_types":sorted(unsupported_types)}

def chart_paths(z):
    prefix = "/mods/vs fanoncharav3/data/"
    return sorted(n for n in z.namelist()
        if n.lower().endswith(".json") and prefix in ("/" + n.lower().lstrip("/"))
        and re.search(r"/[^/]+/[^/]+\.json$", "/" + n.lower().lstrip("/"))
        and not n.lower().endswith(("/meta.json", "/events.json", "/dialogue.json")))

def audio_members(z, folder, stem=None):
    prefix = "/mods/vs fanoncharav3/songs/"
    # Alguns charts alternativos ficam em data/<song>/, mas o audio usa
    # uma pasta propria com o nome do chart (ex.: best-friends-old).
    candidates = [folder]
    if stem and stem.lower() != folder.lower():
        candidates.append(stem)
    names = z.namelist()
    for candidate in candidates:
        base = prefix + candidate.lower() + "/"
        found = {}
        for n in names:
            low = "/" + n.lower().lstrip("/")
            if base in low:
                leaf = low.rsplit("/", 1)[-1]
                if leaf in ("inst.ogg", "voices.ogg"):
                    found[leaf] = n
        if found.get("inst.ogg"):
            return found
    return {}

def convert_audio(z, members, output):
    inst = members.get("inst.ogg")
    if not inst:
        return False, "Inst.ogg ausente"
    with tempfile.TemporaryDirectory(prefix="gabs-fnf-") as td:
        inst_path = pathlib.Path(td) / "Inst.ogg"
        inst_path.write_bytes(z.read(inst))
        voice = members.get("voices.ogg")
        cmd = ["ffmpeg", "-y", "-v", "error", "-i", str(inst_path)]
        if voice:
            voice_path = pathlib.Path(td) / "Voices.ogg"
            voice_path.write_bytes(z.read(voice))
            cmd += ["-i", str(voice_path), "-filter_complex",
                    "[0:a][1:a]amix=inputs=2:duration=longest:normalize=1[a]", "-map", "[a]"]
        cmd += ["-ac", "2", "-ar", "48000", "-c:a", "adpcm_ima_wav",
                "-block_size", "256", str(output)]
        run = subprocess.run(cmd, capture_output=True, text=True)
        if run.returncode:
            return False, (run.stderr or "ffmpeg falhou")[-500:]
    return True, None

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--chara", required=True, help="ZIP do mod Vs Fanon Chara V3")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    out = pathlib.Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"format":"GABS_MODS_V1","note_format":"CHR1","record_bytes":REC.size,
        "mods":[],"limitations":["Scripts Lua/HScript, eventos customizados, shaders, stages e cutscenes nao sao executados.",
        "Personagens, sprites e cenarios ainda nao foram integrados."]}
    songs_lines = []
    total = 0
    archive = args.chara
    game = "fanon-chara"
    for archive in [archive]:
        entries = []
        with zipfile.ZipFile(archive) as z:
            for source in chart_paths(z):
                blob, error, note_meta = extract_chart(z, source)
                folder = pathlib.PurePosixPath(source).parent.name
                stem = pathlib.PurePosixPath(source).stem
                modtag = "fc"
                folder_tag = re.sub(r"[^a-z0-9]+", "-", folder.lower()).strip("-")[:8]
                unique = hashlib.sha1(source.encode("utf-8")).hexdigest()[:8]
                slug = f"fnf-{modtag}-{folder_tag}-{unique}"[:30]
                item = {"id":slug,"source_chart":source}
                if error:
                    item.update(status="manual",reason=error)
                    entries.append(item)
                    continue
                chart_path = out / (slug + ".chr")
                chart_path.write_bytes(blob)
                item["note_count"] = struct.unpack(">I", blob[4:8])[0]
                item.update(note_meta)
                members = audio_members(z, folder, stem)
                audio_path = out / (slug + ".wav")
                ok, audio_error = convert_audio(z, members, audio_path)
                if ok:
                    try:
                        data = read_json(z, source)
                        raw = payload(data)
                        title = raw.get("song", stem) if isinstance(raw, dict) else stem
                    except Exception:
                        title = stem
                    prefix = "Fanon Chara"
                    display = (prefix + " - " + str(title))[:47]
                    songs_lines.append(f"{display}|{slug}|-1|{slug}\n")
                    item.update(status="ready-for-catalog",chart=chart_path.name,audio=audio_path.name,
                                voices_mixed=bool(members.get("voices.ogg")))
                else:
                    item.update(status="chart-only-audio-failed",chart=chart_path.name,audio_error=audio_error)
                total += 1
                entries.append(item)
        manifest["mods"].append({"id":game,"source_archive":pathlib.Path(archive).name,"charts":entries})
    manifest["converted_chart_count"] = total
    (out/"mods_manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    (out/"songs.txt").write_text("".join(songs_lines),encoding="utf-8")
    print("Charts convertidos:",total,"; faixas com audio:",len(songs_lines))
    for mod in manifest["mods"]:
        ready=sum(x.get("status")=="ready-for-catalog" for x in mod["charts"])
        print(f'{mod["id"]}: {ready}/{len(mod["charts"])} prontas para catalogo')

if __name__ == "__main__":
    main()
