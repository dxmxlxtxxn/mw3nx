"""Adds Bot Warfare's start to a decompiled MW3 gametype script: `level thread scripts\\mp\\bots_mw3nx::init();` as
the last statement of main(). The script is the user's own game data (decompiled from their disc): it is patched on
their machine and never shipped.

usage: python -I patch_gametype.py <script.gsc>
"""
import re
import sys

path = sys.argv[1]
text = open(path, encoding="utf-8").read()
# gsc-tool's decompiler joins an empty array assignment with the call after it (dd.gsc: "level.ddbombmodel = []
# setbombtimerdvar();"): split them again.
text = re.sub(r"^(\s*)([\w.\[\]\"]+ = \[\]) (\w[\w\\]*\()", r"\1\2;\n\1\3", text, flags=re.M)
m = re.search(r"^main\(\)\s*\n\{\n", text, re.M)
if not m:
    sys.exit(f"{path}: no main()")
end = text.index("\n}\n", m.end())
line = "\n    level thread scripts\\mp\\bots_mw3nx::init();"
if line.strip() not in text:
    text = text[:end] + line + text[end:]
open(path, "w", encoding="utf-8", newline="\n").write(text)
