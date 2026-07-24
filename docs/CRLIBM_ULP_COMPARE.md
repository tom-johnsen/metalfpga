# Binary64 ULP Validation

This document describes the validation pipeline for the GPGA software
binary64 implementation. It distinguishes the host C++ fallback from the
Metal 4 implementation. A successful host run is evidence for the shared
numeric algorithms, not evidence that the Metal kernel has executed
correctly.

## Status

### Host C++ fallback

The host comparator runs the functions in `include/gpga_real.h` against
CRLIBM. It covers the supported unary functions in RN, RD, RU, and RZ, plus
`pow` in RN.

The current host campaign established the following:

- 995 previously observed near-zero `sinpi` and `tanpi` disagreements are
  direct regression cases and pass after the SCS small-argument fix.
- A 100-seed random run at 100,000 vectors per function and rounding mode
  found no disagreements.
- A 1,000-seed random run at the same size performed 8.1 billion GPGA versus
  CRLIBM comparisons.
- That run produced six `tanpi` directed-rounding disagreements. MPFR at 256,
  512, 1024, and 2048 bits was stable for each and matched GPGA, not CRLIBM.

Therefore, within this host campaign, GPGA has no MPFR-confirmed nonzero ULP
errors. This is not an exhaustive proof over all binary64 inputs.

### Metal 4 GPU path

The Metal 4 implementation has not yet run this comparison campaign. GPU
validation remains required before making a GPU ULP0 claim.

## Oracle Policy

CRLIBM is a fast screening reference, not the final authority. Its six
observed `tanpi` errors demonstrate why a CRLIBM disagreement cannot by
itself be reported as a GPGA defect.

The policy is:

1. Compare GPGA with CRLIBM across a broad deterministic corpus.
2. Send every disagreement to MPFR.
3. Evaluate MPFR at 256, 512, 1024, and 2048 bits, then apply the requested
   binary64 rounding mode.
4. Classify a stable result as one of:
   - `mpfr=crlibm`: MPFR-confirmed GPGA error.
   - `mpfr=gpga`: CRLIBM exception.
   - `mpfr=neither`, `unstable`, or `unsupported`: unresolved and retained
     for investigation.

Regression fixtures use MPFR-derived expected bits. They do not use CRLIBM
as their source of truth.

## Inputs and Results

Each test vector stores raw IEEE-754 binary64 bits:

- `function`
- `mode`: `rn`, `rd`, `ru`, or `rz`
- `input0` and, for binary functions, `input1`

Comparisons also store raw CRLIBM and GPGA result bits. ULP distance is the
absolute distance after mapping IEEE binary64 encodings into monotonic integer
order. NaNs require NaN classification on both sides. Infinities require an
exact sign match. Signed zero behavior is tracked as a bit-level result.

The random batch artifacts are:

- `summary.json`: aggregate counts and worst observed CRLIBM disagreement per
  function and mode.
- `mismatches.tsv`: every CRLIBM disagreement, without a full per-vector CSV.
- `crlibm_disagreements.tsv`: batch-level aggregation of mismatch records.
- `mpfr_verification.tsv`: full MPFR adjudication results.
- `ulp_errors.txt`: MPFR-confirmed GPGA errors only.
- `crlibm_exceptions.tsv`: MPFR-confirmed CRLIBM errors.
- `mpfr_unresolved.tsv`: cases requiring further investigation.

Keeping CRLIBM exceptions is deliberate. They are evidence for the oracle
decision and must not be silently discarded.

## Vector Corpus

The baseline corpus mixes deterministic edge inputs and seeded random finite
binary64 values. Function domains are enforced before generating random
values.

- `log`, `log2`, and `log10`: positive inputs.
- `log1p`: inputs greater than -1.
- `asin` and `acos`: inputs in [-1, 1].
- Other unary functions: finite binary64 inputs.
- `pow`: pairs of raw binary64 inputs, with explicit special-value cases.

Future hard-case work must add targeted sweeps around range-reduction
boundaries, poles, subnormal transitions, powers of two, integers,
half-integers, and known hard-to-round cases from external libraries.

## Metal 4 Validation Design

The GPU comparison mode belongs in `metalfpga_cli` as a standalone command:

```text
metalfpga_cli --crlibm-compare all --mode all --seed 1 --count 100000 \
  --out-dir artifacts/real_ulp/metal-<timestamp>
```

It must not generate or simulate a Verilog testbench. Verilog system
functions expose only the normal language-level interface and do not provide
the RN, RD, RU, and RZ APIs required by this validation.

Instead, the command should:

1. Reuse the shared vector generator, operation registry, ULP comparison, and
   artifact writer used by the host comparator.
2. Create shared input and output `ulong` buffers through `MetalRuntime`.
3. Compile a small generated MSL test kernel with `MTL4Compiler`.
4. Link that kernel to the production `gpga_real` Metal dynamic library.
5. Dispatch one Metal thread per vector through `MTL4ComputeCommandEncoder`.
6. Read raw output bits after `MetalRuntime::Dispatch` completes.
7. Compare GPU bits to CRLIBM, then classify every disagreement with MPFR.

The runtime already uses `MTL4Compiler`, `MTL4CommandQueue`,
`MTL4CommandBuffer`, `MTL4ComputeCommandEncoder`, and `MTL4ComputePipeline`.
The GPU harness must use those existing Metal 4 paths. It must not add a
legacy Metal command path.

The real dynamic-library interface currently exposes normal Verilog-facing
operations but not all rounding-mode variants. Before the GPU command can be
implemented, `gpga_real_lib.metal` and `gpga_real_decl.h` need a narrow
test-facing dispatcher for the functions and modes covered by the comparator.
The dispatcher accepts raw input bits and returns raw output bits, ensuring
the harness performs no host or native floating-point conversion.

## Acceptance Language

Use these terms precisely:

- `ULP0 across campaign`: every disagreement in the stated corpus was either
  absent or MPFR-confirmed in GPGA's favor.
- `correctly rounded`: every tested result equals the correctly rounded
  binary64 result, which is ULP0, not merely within one ULP.
- `globally correctly rounded`: requires exhaustive verification or a proof;
  random campaigns do not establish this claim.
- `GPU ULP0`: requires a completed Metal 4 campaign. Host results alone do
  not establish it.
