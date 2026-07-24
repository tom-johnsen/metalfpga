#!/usr/bin/env bash
# Export useful XML tables from .trace bundles using xctrace.

set -euo pipefail

ROOT="goldentests/results"
OUT_ROOT=""
declare -a TRACE_PATHS=()
declare -a SCHEMAS=()

usage() {
  cat <<EOF
Usage: $0 [OPTIONS]

Export xctrace .trace bundles into XML so they can be inspected in text.

OPTIONS:
  --root DIR         Root directory to scan for *.trace bundles
  --out DIR          Output directory for exports (default: <root>/trace_exports)
  --trace PATH       Export a specific .trace bundle (can be repeated)
  --schema NAME      Export a specific schema table (can be repeated)
  -h, --help         Show this help message

Examples:
  $0 --root goldentests/results
  $0 --trace goldentests/results/trace_20260115_012123/test_03_05_01_1_1.trace
  $0 --schema metal-application-command-buffer-submissions --schema metal-command-buffer-completed
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --root)
      ROOT="$2"
      shift 2
      ;;
    --out)
      OUT_ROOT="$2"
      shift 2
      ;;
    --trace)
      TRACE_PATHS+=("$2")
      shift 2
      ;;
    --schema)
      SCHEMAS+=("$2")
      shift 2
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if ! command -v xcrun >/dev/null 2>&1; then
  echo "ERROR: xcrun not found; install Xcode command line tools." >&2
  exit 1
fi

if [[ ${#TRACE_PATHS[@]} -eq 0 ]]; then
  mapfile -d '' TRACE_PATHS < <(find "$ROOT" -type d -name '*.trace' -print0)
fi

if [[ ${#TRACE_PATHS[@]} -eq 0 ]]; then
  echo "No .trace bundles found under: $ROOT" >&2
  exit 1
fi

if [[ -z "$OUT_ROOT" ]]; then
  OUT_ROOT="${ROOT%/}/trace_exports"
fi

if [[ ${#SCHEMAS[@]} -eq 0 ]]; then
  SCHEMAS=(
    metal-application-command-buffer-submissions
    metal-command-buffer-completed
    metal-gpu-intervals
    metal-driver-intervals
    metal-application-intervals
    metal-application-event-interval
    metal-gpu-execution-points
    metal-resource-allocations
    metal-kernel-resource-allocations
    time-profile
    time-sample
    potential-hangs
    hang-risks
  )
fi

mkdir -p "$OUT_ROOT"

for trace in "${TRACE_PATHS[@]}"; do
  if [[ ! -d "$trace" ]]; then
    echo "Skipping non-directory trace: $trace" >&2
    continue
  fi
  base="$(basename "$trace")"
  base="${base%.trace}"
  out_dir="${OUT_ROOT}/${base}"
  mkdir -p "$out_dir"

  xcrun xctrace export --input "$trace" --toc --output "$out_dir/toc.xml"

  for schema in "${SCHEMAS[@]}"; do
    if ! grep -q "schema=\"${schema}\"" "$out_dir/toc.xml"; then
      continue
    fi
    xcrun xctrace export \
      --input "$trace" \
      --xpath "/trace-toc/run/data/table[@schema='${schema}']" \
      --output "$out_dir/${schema}.xml"
  done

  echo "Exported: $trace -> $out_dir"
done
