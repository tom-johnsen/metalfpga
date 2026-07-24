#!/usr/bin/env python3
"""
Convert xctrace XML exports to Markdown tables.

Usage:
  scripts/xctrace_xml_to_md.py [--out-dir DIR] [--max-rows N] [--columns a,b,c] file1.xml [file2.xml ...]
"""

from __future__ import annotations

import argparse
import re
import unicodedata
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def build_id_maps(root: ET.Element) -> tuple[dict[str, str], dict[str, str]]:
    id_fmt: dict[str, str] = {}
    id_text: dict[str, str] = {}
    for elem in root.iter():
        elem_id = elem.attrib.get("id")
        if not elem_id:
            continue
        fmt = elem.attrib.get("fmt")
        if fmt:
            id_fmt.setdefault(elem_id, fmt)
        if elem.text and elem.text.strip():
            id_text.setdefault(elem_id, elem.text.strip())
    return id_fmt, id_text


def resolve_value(elem: ET.Element, id_fmt: dict[str, str], id_text: dict[str, str]) -> str:
    if elem.attrib.get("fmt"):
        return elem.attrib["fmt"]
    if elem.text and elem.text.strip():
        return elem.text.strip()
    ref = elem.attrib.get("ref")
    if ref and ref in id_fmt:
        return id_fmt[ref]
    if ref and ref in id_text:
        return id_text[ref]
    return ""


def join_descendant_text(elem: ET.Element) -> str:
    parts = []
    for child in elem.iter():
        if child is elem:
            continue
        if child.attrib.get("fmt"):
            parts.append(child.attrib["fmt"])
        elif child.text and child.text.strip():
            parts.append(child.text.strip())
    return " ".join(parts)


def sanitize_cell(value: str) -> str:
    value = value.replace("\r", " ").replace("\n", "\\n")
    value = re.sub(r"\s+", " ", value).strip()
    value = "".join(ch for ch in value if unicodedata.category(ch)[0] != "C")
    value = value.replace("|", "\\|")
    return value


def extract_rows(root: ET.Element) -> list[dict[str, str]]:
    id_fmt, id_text = build_id_maps(root)
    rows = []
    for row in root.findall(".//row"):
        values: dict[str, list[str]] = {}
        for child in row:
            tag = child.tag
            value = resolve_value(child, id_fmt, id_text)
            if not value and list(child):
                value = join_descendant_text(child)
            if not value:
                continue
            values.setdefault(tag, []).append(value)
        rows.append({k: "; ".join(v) for k, v in values.items()})
    return rows


def derive_columns(rows: list[dict[str, str]], preferred: list[str] | None) -> list[str]:
    if preferred:
        return preferred
    columns: list[str] = []
    seen = set()
    for row in rows:
        for key in row.keys():
            if key in seen:
                continue
            seen.add(key)
            columns.append(key)
    return columns


def write_markdown(
    src: Path,
    out_path: Path,
    rows: list[dict[str, str]],
    columns: list[str],
    max_rows: int,
) -> None:
    total_rows = len(rows)
    if max_rows and total_rows > max_rows:
        rows = rows[:max_rows]

    lines = []
    lines.append(f"# {src.name}")
    lines.append("")
    lines.append(f"Rows: {total_rows}")
    if max_rows and total_rows > max_rows:
        lines.append(f"Showing: {len(rows)} (use --max-rows to adjust)")
    lines.append(f"Columns: {', '.join(columns)}")
    lines.append("")

    if not rows or not columns:
        lines.append("_No rows to display._")
        out_path.write_text("\n".join(lines) + "\n")
        return

    lines.append("| " + " | ".join(columns) + " |")
    lines.append("| " + " | ".join("---" for _ in columns) + " |")
    for row in rows:
        cells = [sanitize_cell(row.get(col, "")) for col in columns]
        lines.append("| " + " | ".join(cells) + " |")

    out_path.write_text("\n".join(lines) + "\n")


def main() -> int:
    parser = argparse.ArgumentParser(description="Convert xctrace XML to Markdown.")
    parser.add_argument("inputs", nargs="+", help="XML files to convert")
    parser.add_argument("--out-dir", default="", help="Output directory (default: alongside input)")
    parser.add_argument("--max-rows", type=int, default=0, help="Limit rows (0 = all)")
    parser.add_argument(
        "--columns",
        default="",
        help="Comma-separated column tag names to include (default: all)",
    )
    args = parser.parse_args()

    out_dir = Path(args.out_dir).expanduser().resolve() if args.out_dir else None
    preferred_cols = [c.strip() for c in args.columns.split(",") if c.strip()] if args.columns else None

    for input_path in args.inputs:
        src = Path(input_path)
        if not src.exists():
            print(f"Missing input: {src}", file=sys.stderr)
            return 1
        root = ET.parse(src).getroot()
        rows = extract_rows(root)
        columns = derive_columns(rows, preferred_cols)

        if out_dir:
            out_dir.mkdir(parents=True, exist_ok=True)
            out_path = out_dir / (src.stem + ".md")
        else:
            out_path = src.with_suffix(".md")

        write_markdown(src, out_path, rows, columns, args.max_rows)
        print(f"Wrote {out_path}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
