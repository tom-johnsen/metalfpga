#!/usr/bin/env python3
"""
Filter xctrace XML exports to keep rows matching a process or label substring.

Usage:
  scripts/filter_xctrace_xml.py --input file.xml --output filtered.xml
    [--process metalfpga_cli] [--label metalfpga]
"""

from __future__ import annotations

import argparse
from pathlib import Path
import xml.etree.ElementTree as ET


def row_matches(row: ET.Element, process_filter: str, label_filter: str) -> bool:
    if not process_filter and not label_filter:
        return True
    for elem in row.iter():
        fmt = elem.attrib.get("fmt", "")
        text = (elem.text or "").strip()
        if process_filter and (process_filter in fmt or process_filter in text):
            return True
        if label_filter and (label_filter in fmt or label_filter in text):
            return True
    return False


def filter_xml(input_path: Path, output_path: Path, process_filter: str, label_filter: str) -> None:
    tree = ET.parse(input_path)
    root = tree.getroot()

    for parent in root.iter():
        # Remove rows that do not match. Use a copy since we mutate children.
        for child in list(parent):
            if child.tag != "row":
                continue
            if not row_matches(child, process_filter, label_filter):
                parent.remove(child)

    tree.write(output_path, encoding="utf-8", xml_declaration=True)


def main() -> int:
    parser = argparse.ArgumentParser(description="Filter xctrace XML rows by process/label.")
    parser.add_argument("--input", required=True, help="Input XML file")
    parser.add_argument("--output", required=True, help="Output XML file")
    parser.add_argument("--process", default="", help="Process name substring to keep")
    parser.add_argument("--label", default="", help="Label substring to keep")
    args = parser.parse_args()

    input_path = Path(args.input)
    output_path = Path(args.output)
    if not input_path.exists():
        raise SystemExit(f"Missing input: {input_path}")

    filter_xml(input_path, output_path, args.process, args.label)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
