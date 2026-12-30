#!/usr/bin/env python3
"""Lists the plain words that the generator writes into its Metal text.

A signal of the design that has such a name gets another one there (see
MslMangleIdentifier). Run this after a change of src/codegen/msl_codegen.cc
that brings new names; tests/sched_semantics/t_names.v checks the common ones.
"""
import pathlib
import re

root = pathlib.Path(__file__).resolve().parent.parent
source = (root / "src/codegen/msl_codegen.cc").read_text()
words = set()
for literal in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', source):
    text = re.sub(r"\\.", " ", literal.group(1))
    words.update(re.findall(r"\b[A-Za-z][A-Za-z0-9_]*\b", text))
# These have a prefix or an ending of their own, which the mangler knows.
words = {w for w in words
         if not re.match(r"(gpga_|GPGA_|sched_|nb_|nbb_)", w)
         and not re.search(r"_(val|xz|next)$", w)}
for ending in ("_val", "_xz", "_next"):
    words.update(re.sub(ending + "$", "", w) for w in list(words))
lines = ["// Written by scripts/update_msl_words.py."]
line = ""
for word in sorted(words):
    piece = f'"{word}", '
    if len(line) + len(piece) > 80:
        lines.append(line.rstrip())
        line = ""
    line += piece
lines.append(line.rstrip())
(root / "src/utils/msl_words.inc").write_text("\n".join(lines) + "\n")
print(len(words), "words")
