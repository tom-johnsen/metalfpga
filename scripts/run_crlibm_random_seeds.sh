#!/usr/bin/env bash
# Run CRLIBM comparison batches with independent random seeds.
# Usage: ./run_crlibm_random_seeds.sh ROUNDS [OUTPUT_DIRECTORY] [--count COUNT]
# Set JOBS=N to use fewer than all logical CPU cores.

set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
project_root=$(cd -- "$script_dir/.." && pwd)
comparator=${METALFPGA_COMPARATOR:-"$project_root/build/metalfpga_crlibm_compare"}
mpfr_verifier=${METALFPGA_MPFR_VERIFIER:-"$project_root/build/metalfpga_mpfr_verify"}

if [[ ! -x $comparator ]]; then
  echo "Comparator is not executable: $comparator" >&2
  exit 1
fi

if [[ ! -x $mpfr_verifier ]]; then
  echo "MPFR verifier is not executable: $mpfr_verifier" >&2
  exit 1
fi

run_worker() {
  local output_dir=$1
  local count=$2
  local round=$3
  local seed=$4
  local run_dir
  run_dir=$(printf '%s/round-%03d-seed-%s' "$output_dir" "$round" "$seed")

  printf '[%s] seed=%s count=%s\n' "$round" "$seed" "$count"
  if ! "$comparator" --func all --mode all --count "$count" --seed "$seed" --out-dir "$run_dir"; then
    echo "  Comparator returned nonzero; retained output for inspection." >&2
  fi

  if [[ ! -f $run_dir/summary.json ]]; then
    echo "  Missing summary.json for seed $seed" >&2
    return 1
  fi

  # --trace is deliberately omitted. The comparator always records only
  # disagreements in mismatches.tsv, so no large CSV is needed.
  if compgen -G "$run_dir/*.csv" > /dev/null; then
    echo "  Unexpected CSV created in $run_dir" >&2
  fi

  return 0
}

if [[ ${1:-} == --worker ]]; then
  if [[ $# -ne 5 ]]; then
    echo "Internal worker invocation failed." >&2
    exit 2
  fi
  run_worker "$2" "$3" "$4" "$5"
  exit $?
fi

rounds=
count=100000
output_dir=

usage() {
  echo "Usage: $0 ROUNDS [OUTPUT_DIRECTORY] [--count COUNT]" >&2
}

while (( $# > 0 )); do
  case $1 in
    --count)
      if [[ $# -lt 2 || ! $2 =~ ^[1-9][0-9]*$ ]]; then
        usage
        exit 2
      fi
      count=$2
      shift 2
      ;;
    --*)
      usage
      exit 2
      ;;
    *)
      if [[ -z $rounds && $1 =~ ^[1-9][0-9]*$ ]]; then
        rounds=$1
      elif [[ -z $output_dir ]]; then
        output_dir=$1
      else
        usage
        exit 2
      fi
      shift
      ;;
  esac
done

if [[ -z $rounds ]]; then
  usage
  exit 2
fi

output_dir=${output_dir:-"$project_root/artifacts/real_ulp/random-$(date +%Y%m%d-%H%M%S)"}
seed_file="$output_dir/seeds.txt"
jobs_file="$output_dir/jobs.tsv"
logical_cores=$(sysctl -n hw.ncpu 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || printf '1')
jobs=${JOBS:-$logical_cores}

if [[ ! $jobs =~ ^[1-9][0-9]*$ ]]; then
  echo "JOBS must be a positive integer." >&2
  exit 2
fi
if (( jobs > rounds )); then
  jobs=$rounds
fi

if [[ -e $output_dir ]]; then
  echo "Output directory already exists: $output_dir" >&2
  exit 1
fi

mkdir -p -- "$output_dir"
touch -- "$seed_file"

random_seed() {
  od -An -N4 -tu4 /dev/urandom | tr -d '[:space:]'
}

write_ulp_report() {
  local output_dir=$1
  local candidates_file="$output_dir/crlibm_disagreements.tsv"
  local verification_file="$output_dir/mpfr_verification.tsv"
  local exceptions_file="$output_dir/crlibm_exceptions.tsv"
  local unresolved_file="$output_dir/mpfr_unresolved.tsv"
  local report_file="$output_dir/ulp_errors.txt"
  local mismatch_file

  {
    printf 'seed\tfunction\tmode\tinput0\tinput1\tcrlibm\tgpga\tulp\tstatus\tsource\n'
    while IFS= read -r mismatch_file; do
      awk -F '\t' -v source="$mismatch_file" 'NR > 1 { print $0 "\t" source }' "$mismatch_file"
    done < <(find "$output_dir" -type f -name mismatches.tsv -print | sort)
  } > "$candidates_file"

  "$mpfr_verifier" "$candidates_file" > "$verification_file"

  {
    echo "MPFR-confirmed GPGA errors from CRLIBM comparison batch"
    sed -n '1p' "$verification_file"
    awk -F '\t' 'NR > 1 && $11 == "mpfr=crlibm"' "$verification_file"
  } > "$report_file"

  {
    sed -n '1p' "$verification_file"
    awk -F '\t' 'NR > 1 && $11 == "mpfr=gpga"' "$verification_file"
  } > "$exceptions_file"

  {
    sed -n '1p' "$verification_file"
    awk -F '\t' 'NR > 1 && $11 != "mpfr=crlibm" && $11 != "mpfr=gpga"' "$verification_file"
  } > "$unresolved_file"

  if (( $(wc -l < "$report_file") == 2 )); then
    echo "No MPFR-confirmed GPGA errors found." >> "$report_file"
  fi

  echo "MPFR-confirmed ULP report: $report_file"
  echo "CRLIBM exceptions: $exceptions_file"
  echo "Unresolved MPFR cases: $unresolved_file"
}

for ((round = 1; round <= rounds; ++round)); do
  while :; do
    seed=$(random_seed)
    if ! grep -Fqx -- "$seed" "$seed_file"; then
      break
    fi
  done
  printf '%s\n' "$seed" >> "$seed_file"
  printf '%s\t%s\n' "$round" "$seed" >> "$jobs_file"
done

echo "Starting $rounds round(s) at $count vector(s) each with $jobs parallel worker(s)."
if ! xargs -P "$jobs" -n 2 "$script_dir/$(basename -- "${BASH_SOURCE[0]}")" \
    --worker "$output_dir" "$count" < "$jobs_file"; then
  echo "One or more workers did not finish cleanly. Inspect their run directories." >&2
fi

write_ulp_report "$output_dir"
echo "Completed $rounds round(s) at $count vector(s) each. Summaries: $output_dir"
