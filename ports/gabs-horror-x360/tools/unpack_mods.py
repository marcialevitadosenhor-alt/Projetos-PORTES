#!/usr/bin/env python3
"""Junta as partes .7z de mods/_inbox e extrai cada mod. uso: unpack_mods.py <_inbox> <destino>
Arquivo danificado dentro do ZIP e pulado (com aviso), o resto entra."""
import pathlib, shutil, subprocess, sys, zipfile

inbox, dest = map(pathlib.Path, sys.argv[1:3])
for ident, folder in (("gar", "garcello"), ("sp", "spookymix"), ("eos", "fnf-but-eos")):
    work = dest / (ident + "-tmp")
    work.mkdir(parents=True, exist_ok=True)
    joined = work / "parts.7z"
    with open(joined, "wb") as out:
        for part in sorted((inbox / folder).glob("*.7z.*")):
            out.write(part.read_bytes())
    subprocess.run(["7z", "x", "-y", f"-o{work}", str(joined)], check=True, stdout=subprocess.DEVNULL)
    joined.unlink()
    with zipfile.ZipFile(next(work.glob("*.zip"))) as z:
        for item in z.infolist():
            try:
                z.extract(item, dest / ident)
            except Exception as e:
                (dest / ident / item.filename).unlink(missing_ok=True)
                print("AVISO arquivo danificado, pulado:", item.filename, e)
    shutil.rmtree(work)
