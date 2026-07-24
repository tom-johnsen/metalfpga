#!/usr/bin/env bash
# Run metalfpga_cli under xctrace, export XML tables, summarize, and delete the trace bundle.
# Usage: ./trace_metalfpga.sh [metalfpga_cli args...]
# Env:
#   METALFPGA_CLI           Path to metalfpga_cli (default: ./build/metalfpga_cli)
#   METALFPGA_TRACE         Enable signposts/labels (default: 1)
#   TRACE_OUT_ROOT          Output directory (default: ./goldentests/results/trace_run_YYYYmmdd_HHMMSS)
#   TRACE_TEMPLATE          Preferred template name (default: MetalFPGA System Trace)
#   TRACE_TEMPLATE_FALLBACK Fallback template (default: Metal System Trace)
#   TRACE_KEEP              Set to 1 to keep the .trace bundle (default: 0)
#   TRACE_XML_FILTER        Set to 0 to keep full XML (default: 1)
#   TRACE_PROCESS_FILTER    Process name substring to keep (default: metalfpga_cli)
#   TRACE_LABEL_FILTER      Label substring to keep (default: metalfpga)
#   TRACE_MD                Set to 0 to skip Markdown export (default: 1)
#   TRACE_MD_MAX_ROWS       Limit rows per Markdown file (default: 2000; 0 = all)
#   TRACE_MD_FILES          Space-separated schema names to convert (default: os-signpost metal-command-buffer-completed metal-gpu-intervals metal-driver-intervals metal-application-intervals)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CLI="${METALFPGA_CLI:-"$ROOT/build/metalfpga_cli"}"
TRACE_TEMPLATE="${TRACE_TEMPLATE:-MetalFPGA System Trace}"
TRACE_TEMPLATE_FALLBACK="${TRACE_TEMPLATE_FALLBACK:-Metal System Trace}"
TRACE_KEEP="${TRACE_KEEP:-0}"
TRACE_ENV_VALUE="${METALFPGA_TRACE:-1}"
TRACE_XML_FILTER="${TRACE_XML_FILTER:-1}"
TRACE_PROCESS_FILTER="${TRACE_PROCESS_FILTER:-metalfpga_cli}"
TRACE_LABEL_FILTER="${TRACE_LABEL_FILTER:-metalfpga}"
TRACE_MD="${TRACE_MD:-1}"
TRACE_MD_MAX_ROWS="${TRACE_MD_MAX_ROWS:-2000}"
TRACE_MD_FILES="${TRACE_MD_FILES:-os-signpost metal-command-buffer-completed metal-gpu-intervals metal-driver-intervals metal-application-intervals}"

if [[ ! -x "$CLI" ]]; then
  echo "metalfpga_cli not found/executable: $CLI" >&2
  exit 1
fi

if ! command -v xcrun >/dev/null 2>&1; then
  echo "xcrun not found; install Xcode command line tools." >&2
  exit 1
fi

TIMESTAMP="$(date +"%Y%m%d_%H%M%S")"
OUT_ROOT="${TRACE_OUT_ROOT:-"$ROOT/goldentests/results/trace_run_${TIMESTAMP}"}"
TRACE_PATH="${OUT_ROOT}/trace_${TIMESTAMP}.trace"
XML_DIR="${OUT_ROOT}/xml"
SUMMARY_PATH="${OUT_ROOT}/summary.txt"
LOG_PATH="${OUT_ROOT}/trace.log"
MD_DIR="${OUT_ROOT}/md"

mkdir -p "$OUT_ROOT" "$XML_DIR"

HAS_RG=0
if command -v rg >/dev/null 2>&1; then
  HAS_RG=1
fi

template_exists() {
  local name="$1"
  local list="$2"
  if [[ -z "$list" ]]; then
    return 1
  fi
  if [[ "$HAS_RG" -eq 1 ]]; then
    echo "$list" | rg -F -x -q "$name"
  else
    echo "$list" | grep -F -x -q "$name"
  fi
}

TEMPLATE_LIST="$(xcrun xctrace list templates 2>/dev/null || true)"
if ! template_exists "$TRACE_TEMPLATE" "$TEMPLATE_LIST"; then
  TRACE_TEMPLATE="$TRACE_TEMPLATE_FALLBACK"
fi

{
  echo "Trace template: ${TRACE_TEMPLATE}"
  echo "Trace output:   ${TRACE_PATH}"
  echo "CLI:            ${CLI}"
  echo "CLI args:       $*"
  echo "METALFPGA_TRACE=${TRACE_ENV_VALUE}"
  echo "XML filter:     ${TRACE_XML_FILTER} (process=${TRACE_PROCESS_FILTER} label=${TRACE_LABEL_FILTER})"
  echo "Started:        $(date -Iseconds)"
} | tee "$LOG_PATH"

TRACE_ARGS=(
  xcrun xctrace record
  --template "$TRACE_TEMPLATE"
  --output "$TRACE_PATH"
  --env "METALFPGA_TRACE=${TRACE_ENV_VALUE}"
  --launch --
  "$CLI"
)

if [[ "$#" -gt 0 ]]; then
  TRACE_ARGS+=("$@")
fi

"${TRACE_ARGS[@]}" 2>&1 | tee -a "$LOG_PATH"

xcrun xctrace export --input "$TRACE_PATH" --toc --output "$XML_DIR/toc.xml" 2>&1 | tee -a "$LOG_PATH"

SCHEMAS=(
  os-signpost
  os-signpost-arg
  metal-command-buffer-completed
  metal-application-command-buffer-submissions
  metal-gpu-intervals
  metal-driver-intervals
  metal-application-intervals
)

has_schema() {
  local name="$1"
  if [[ "$HAS_RG" -eq 1 ]]; then
    rg -q "schema=\"${name}\"" "$XML_DIR/toc.xml"
  else
    grep -q "schema=\"${name}\"" "$XML_DIR/toc.xml"
  fi
}

for schema in "${SCHEMAS[@]}"; do
  if ! has_schema "$schema"; then
    continue
  fi
  xcrun xctrace export \
    --input "$TRACE_PATH" \
    --xpath "/trace-toc/run/data/table[@schema='${schema}']" \
    --output "$XML_DIR/${schema}.xml" 2>&1 | tee -a "$LOG_PATH"
  if [[ "$TRACE_XML_FILTER" == "1" ]]; then
    if [[ -x "$ROOT/scripts/filter_xctrace_xml.py" ]]; then
      tmp_path="${XML_DIR}/${schema}.filtered.xml"
      "$ROOT/scripts/filter_xctrace_xml.py" \
        --process "$TRACE_PROCESS_FILTER" \
        --label "$TRACE_LABEL_FILTER" \
        --input "$XML_DIR/${schema}.xml" \
        --output "$tmp_path" 2>&1 | tee -a "$LOG_PATH"
      mv "$tmp_path" "$XML_DIR/${schema}.xml"
    else
      echo "XML filter skipped: scripts/filter_xctrace_xml.py not found" | tee -a "$LOG_PATH"
    fi
  fi
done

if [[ "$TRACE_MD" == "1" ]]; then
  if [[ -x "$ROOT/scripts/xctrace_xml_to_md.py" ]]; then
    mkdir -p "$MD_DIR"
    for schema in $TRACE_MD_FILES; do
      xml_path="$XML_DIR/${schema}.xml"
      if [[ ! -f "$xml_path" ]]; then
        continue
      fi
      "$ROOT/scripts/xctrace_xml_to_md.py" \
        --out-dir "$MD_DIR" \
        --max-rows "$TRACE_MD_MAX_ROWS" \
        "$xml_path" 2>&1 | tee -a "$LOG_PATH"
    done
  else
    echo "Markdown export skipped: scripts/xctrace_xml_to_md.py not found" | tee -a "$LOG_PATH"
  fi
fi

if [[ "$TRACE_KEEP" != "1" ]]; then
  rm -rf "$TRACE_PATH"
  echo "Removed trace bundle: $TRACE_PATH" | tee -a "$LOG_PATH"
else
  echo "Keeping trace bundle: $TRACE_PATH" | tee -a "$LOG_PATH"
fi

python - "$XML_DIR" "$SUMMARY_PATH" "$LOG_PATH" "$TRACE_TEMPLATE" "$CLI" "$TRACE_ENV_VALUE" "$@" <<'PY'
import re
import shlex
import statistics
import sys
import xml.etree.ElementTree as ET
from collections import Counter, defaultdict
from pathlib import Path

xml_dir = Path(sys.argv[1])
summary_path = Path(sys.argv[2])
log_path = Path(sys.argv[3])
template_name = sys.argv[4]
cli_path = sys.argv[5]
trace_env = sys.argv[6]
cli_args = sys.argv[7:]

toc_path = xml_dir / "toc.xml"
signpost_path = xml_dir / "os-signpost.xml"

summary_lines = []
summary_lines.append("Trace Summary")

def safe_text(elem, name):
  child = elem.find(name)
  return child.text.strip() if child is not None and child.text else ""

if toc_path.exists():
  toc_root = ET.parse(toc_path).getroot()
  run = toc_root.find("run")
  summary = toc_root.find(".//run/info/summary")
  process = toc_root.find(".//run/info/target/process")
  summary_lines.append(f"Template: {safe_text(summary, 'template-name') or template_name}")
  summary_lines.append(f"Start: {safe_text(summary, 'start-date')}")
  summary_lines.append(f"End: {safe_text(summary, 'end-date')}")
  summary_lines.append(f"Duration_s: {safe_text(summary, 'duration')}")
  if process is not None:
    summary_lines.append(f"Process: {process.get('name','')}")
    summary_lines.append(f"Exit: {process.get('return-exit-status','')}")
    summary_lines.append(f"Args: {process.get('arguments','')}")
else:
  summary_lines.append("Template: (toc.xml missing)")

summary_lines.append(f"CLI: {cli_path}")
summary_lines.append(f"CLI_args: {shlex.join(cli_args)}")
summary_lines.append(f"METALFPGA_TRACE: {trace_env}")
summary_lines.append("")

def build_id_maps(root):
  id_fmt = {}
  id_text = {}
  for elem in root.iter():
    eid = elem.attrib.get("id")
    if not eid:
      continue
    fmt = elem.attrib.get("fmt")
    if fmt:
      id_fmt.setdefault(eid, fmt)
    if elem.text and elem.text.strip():
      id_text.setdefault(eid, elem.text.strip())
  return id_fmt, id_text

def resolve_value(elem, id_fmt, id_text, prefer_text=False):
  if prefer_text:
    if elem.text and elem.text.strip():
      return elem.text.strip()
    ref = elem.attrib.get("ref")
    if ref and ref in id_text:
      return id_text[ref]
    if elem.attrib.get("fmt"):
      return elem.attrib.get("fmt")
    if ref and ref in id_fmt:
      return id_fmt[ref]
    return ""
  if elem.attrib.get("fmt"):
    return elem.attrib.get("fmt")
  if elem.text and elem.text.strip():
    return elem.text.strip()
  ref = elem.attrib.get("ref")
  if ref and ref in id_fmt:
    return id_fmt[ref]
  if ref and ref in id_text:
    return id_text[ref]
  return ""

if signpost_path.exists():
  root = ET.parse(signpost_path).getroot()
  id_fmt, id_text = build_id_maps(root)
  rows = root.findall(".//row")
  poi_rows = []
  for row in rows:
    d = {}
    for child in row:
      if child.tag == "event-time":
        d[child.tag] = resolve_value(child, id_fmt, id_text, prefer_text=True)
      else:
        d[child.tag] = resolve_value(child, id_fmt, id_text)
    if d.get("subsystem") != "com.metalfpga":
      continue
    if d.get("category") != "PointsOfInterest":
      continue
    poi_rows.append(d)

  summary_lines.append("Points of Interest (com.metalfpga)")
  summary_lines.append(f"Rows: {len(poi_rows)}")
  if poi_rows:
    name_counts = Counter(d.get("signpost-name","") for d in poi_rows)
    event_type_counts = Counter(d.get("event-type","") for d in poi_rows)
    summary_lines.append(f"Event_types: {dict(event_type_counts)}")
    summary_lines.append(f"Top_names: {name_counts.most_common(6)}")

    begins = {}
    intervals = defaultdict(list)
    for d in poi_rows:
      evt = d.get("event-type","")
      name = d.get("signpost-name","")
      ident = d.get("os-signpost-identifier","")
      time = d.get("event-time","")
      if not time or not ident:
        continue
      try:
        t = int(time)
      except ValueError:
        continue
      key = (ident, name)
      if evt == "Begin":
        begins[key] = t
      elif evt == "End":
        start = begins.pop(key, None)
        if start is not None:
          intervals[name].append(t - start)

    batch_durations = intervals.get("metalfpga.dispatch_batch", [])
    if batch_durations:
      ms = [d / 1e6 for d in batch_durations]
      ms.sort()
      avg = statistics.mean(ms)
      median = statistics.median(ms)
      p95 = statistics.quantiles(ms, n=20)[-1] if len(ms) >= 20 else ms[-1]
      summary_lines.append(
        "Batch_ms: count=%d avg=%.3f median=%.3f p95=%.3f max=%.3f"
        % (len(ms), avg, median, p95, ms[-1])
      )
      summary_lines.append("Batch_ms_over_10: %d" % sum(1 for v in ms if v > 10.0))
      summary_lines.append("Batch_ms_over_20: %d" % sum(1 for v in ms if v > 20.0))

    dispatch_counts = Counter()
    grid_counts = Counter()
    result_counts = Counter()
    kernel_counts = Counter()
    for d in poi_rows:
      name = d.get("signpost-name","")
      meta = d.get("os-log-metadata","")
      if name == "metalfpga.dispatch_batch":
        m = re.search(r"dispatches=\\s*(\\d+)", meta)
        if m:
          dispatch_counts[int(m.group(1))] += 1
        m = re.search(r"\\bgrid=\\s*(\\d+)", meta)
        if m:
          grid_counts[int(m.group(1))] += 1
        if d.get("event-type","") == "End":
          m = re.search(r"result=\\s*(\\S+)", meta)
          if m:
            result_counts[m.group(1)] += 1
      if name == "dispatch":
        m = re.search(r"kernel=\\s*([^\\s]+)", meta)
        if m:
          kernel_counts[m.group(1)] += 1

    if dispatch_counts:
      summary_lines.append(f"Batch_dispatches: {dispatch_counts.most_common(3)}")
    if grid_counts:
      summary_lines.append(f"Batch_grid: {grid_counts.most_common(3)}")
    if result_counts:
      summary_lines.append(f"Batch_results: {result_counts.most_common(3)}")
    if kernel_counts:
      summary_lines.append(f"Top_kernels: {kernel_counts.most_common(10)}")
  else:
    summary_lines.append("No com.metalfpga PointsOfInterest rows found.")
else:
  summary_lines.append("Points of Interest: os-signpost.xml missing.")

summary_lines.append("")
summary_lines.append("Exported XML row counts")
for path in sorted(xml_dir.glob("*.xml")):
  try:
    root = ET.parse(path).getroot()
  except ET.ParseError:
    summary_lines.append(f"{path.name}: parse_error")
    continue
  rows = root.findall(".//row")
  summary_lines.append(f"{path.name}: {len(rows)}")

summary_lines.append("")
summary_lines.append(f"Log: {log_path}")
summary_lines.append(f"XML: {xml_dir}")

summary_path.write_text("\n".join(summary_lines) + "\n")
PY

echo "Summary written to: $SUMMARY_PATH" | tee -a "$LOG_PATH"
echo "XML exports at:     $XML_DIR" | tee -a "$LOG_PATH"
if [[ "$TRACE_MD" == "1" ]]; then
  echo "Markdown exports:   $MD_DIR" | tee -a "$LOG_PATH"
fi
echo "Log at:             $LOG_PATH" | tee -a "$LOG_PATH"
