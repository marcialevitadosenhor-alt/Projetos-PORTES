#!/usr/bin/env python3
"""Extrai contexto verificavel dos eventos QT do JavaScript original durante o build."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1])
output = pathlib.Path(sys.argv[2])
terms = (
    "DodgeUntil", "DodgeCooldownUntil", "DodgeDuration", "DodgeCooldown",
    "DodgeAnimActive", "qt_dodge01.ogg", "DodgeLeft", "DodgeRight",
    "ImpactCursor", "Pending", "songTime", "Space", '"hey"', "'hey'",
    "newDadDrainHealthValue", "HealthDrain", "newLossMultiplier",
    "newHealthGainMultiplier",
)
files = sorted(root.rglob("code12.js"))
if not files:
    files = sorted(p for p in root.rglob("code*.js") if p.is_file())
if not files:
    raise SystemExit(f"Nenhum code12.js/code*.js encontrado em {root}")

sections = [f"# Auditoria QT do codigo original\n\nFonte: {files[0]}\n"]
source = files[0].read_text(encoding="utf-8", errors="replace")
total = 0
for term in terms:
    positions = []
    start = 0
    while len(positions) < 8:
        pos = source.find(term, start)
        if pos < 0:
            break
        positions.append(pos)
        start = pos + len(term)
    if not positions:
        continue
    sections.append(f"## {term} ({source.count(term)} ocorrencias; exibindo {len(positions)})\n")
    windows = []
    for pos in positions:
        a, b = max(0, pos - 650), min(len(source), pos + len(term) + 900)
        if windows and a <= windows[-1][1]:
            windows[-1] = (windows[-1][0], max(windows[-1][1], b))
        else:
            windows.append((a, b))
    for a, b in windows:
        chunk = source[a:b].replace("\r", "")
        sections.append(f"\nOffset {a}-{b}:\n\n```javascript\n{chunk}\n```\n")
        total += len(chunk)
        if total > 65000:
            sections.append("\n[Limite de auditoria atingido.]\n")
            break
    if total > 65000:
        break

# Contexto integral dos eventos de esquiva: inclui as condicoes de entrada
# anteriores ao bloco de animacao/efeito, sem presumir o botao equivalente.
focus = []
for marker in ("DodgeAnimActive", "ImpactCursor", "newDadDrainHealthValue"):
    pos = 0
    found = 0
    while found < 12:
        pos = source.find(marker, pos)
        if pos < 0:
            break
        a, b = max(0, pos - 3200), min(len(source), pos + 1800)
        focus.append(f"\\n## CONTEXTO COMPLETO {marker} @ {pos}\\n\\n```javascript\\n{source[a:b]}\\n```\\n")
        pos += len(marker)
        found += 1
sections.extend(focus)
report = "\\n".join(sections)
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(report, encoding="utf-8")
print(report)
