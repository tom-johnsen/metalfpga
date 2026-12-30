#!/usr/bin/env bash
# Run Metal 4 GPGA versus CRLIBM batches with independent random seeds.
# Usage: ./run_metal_crlibm_random_seeds.sh ROUNDS [OUTPUT_DIRECTORY] [--count COUNT] [--dispatch-chunk COUNT]
# The GPU is intentionally driven by one worker at a time.

set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
project_root=$(cd -- "$script_dir/.." && pwd)
cli=${METALFPGA_CLI:-"$project_root/build/metalfpga_cli"}
mpfr_verifier=${METALFPGA_MPFR_VERIFIER:-"$project_root/build/metalfpga_mpfr_verify"}

if [[ ! -x $cli ]]; then
  echo "MetalFPGA CLI is not executable: $cli" >&2
  exit 1
fi

if [[ ! -x $mpfr_verifier ]]; then
  echo "MPFR verifier is not executable: $mpfr_verifier" >&2
  exit 1
fi

rounds=
count=100000
dispatch_chunk=1000000
output_dir=

usage() {
  echo "Usage: $0 ROUNDS [OUTPUT_DIRECTORY] [--count COUNT] [--dispatch-chunk COUNT]" >&2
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
    --dispatch-chunk)
      if [[ $# -lt 2 || ! $2 =~ ^[1-9][0-9]*$ ]]; then
        usage
        exit 2
      fi
      dispatch_chunk=$2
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

output_dir=${output_dir:-"$project_root/artifacts/real_ulp/metal-random-$(date +%Y%m%d-%H%M%S)"}
seed_file="$output_dir/seeds.txt"
candidates_file="$output_dir/crlibm_disagreements.tsv"
verification_file="$output_dir/mpfr_verification.tsv"
report_file="$output_dir/ulp_errors.txt"
exceptions_file="$output_dir/crlibm_exceptions.tsv"
unresolved_file="$output_dir/mpfr_unresolved.tsv"

if [[ -e $output_dir ]]; then
  echo "Output directory already exists: $output_dir" >&2
  exit 1
fi

mkdir -p -- "$output_dir"
touch -- "$seed_file"

random_seed() {
  od -An -N4 -tu4 /dev/urandom | tr -d '[:space:]'
}

for ((round = 1; round <= rounds; ++round)); do
  while :; do
    seed=$(random_seed)
    if ! grep -Fqx -- "$seed" "$seed_file"; then
      break
    fi
  done
  printf '%s\n' "$seed" >> "$seed_file"
  round_dir=$(printf '%s/round-%03d-seed-%s' "$output_dir" "$round" "$seed")
  printf '[%s/%s] seed=%s count=%s dispatch_chunk=%s\n' \
    "$round" "$rounds" "$seed" "$count" "$dispatch_chunk"
  "$cli" --crlibm-compare all --mode all --seed "$seed" --count "$count" \
    --dispatch-chunk "$dispatch_chunk" \
    --out-dir "$round_dir"
done

{
  printf 'seed\tfunction\tmode\tinput0\tinput1\tcrlibm\tgpga\tulp\tstatus\tsource\n'
  while IFS= read -r mismatch_file; do
    awk -F '\t' -v source="$mismatch_file" 'NR > 1 { print $0 "\t" source }' "$mismatch_file"
  done < <(find "$output_dir" -type f -name mismatches.tsv -print | sort)
} > "$candidates_file"

"$mpfr_verifier" "$candidates_file" > "$verification_file"

{
  echo "MPFR-confirmed GPU GPGA errors from Metal 4 CRLIBM comparison batch"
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
  echo "No MPFR-confirmed GPU GPGA errors found." >> "$report_file"
fi

echo "MPFR-confirmed GPU ULP report: $report_file"
echo "CRLIBM exceptions: $exceptions_file"
echo "Unresolved MPFR cases: $unresolved_file"
echo "Completed $rounds Metal 4 round(s) at $count vector(s) each with $dispatch_chunk-vector dispatches. Summaries: $output_dir"
