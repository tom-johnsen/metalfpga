# metalfpga

metalfpga is a Verilog-2005 frontend and Metal (MSL) backend for GPU-based
hardware simulation on Apple GPUs. It parses and elaborates Verilog designs and
can emit Metal kernels and host-side scaffolding for execution.

## Status

- Frontend: Verilog-2005 parsing and elaboration complete; golden tests pass.
- Testbenches run on the GPU: processes, events, delays, forks, tasks, arrays,
  files and VCD output, in 2-state or 4-state (`--4state`).
- Gate level: delays of gates, nets and assigns (rise, fall and turn-off, with
  pulses shorter than the delay vanishing), and loops of gates that hold their
  state, such as latches and Muller C-elements. So clockless designs run too.
- Expression widths and signs follow IEEE 1364-2005; values may be wider than
  64 bits.
- `` `timescale `` with fractional delays, `real` numbers and all real functions,
  and x and z kept apart from literal to VCD file.
- Every instance has its own parameters down to generate blocks, widths and
  ranges; modules may instantiate themselves, tasks and functions call themselves.
- Switches, strengths, `inout` ports, primitives with tables, path delays.
- 212 regression tests are compared line by line with Icarus Verilog, in up to
  four modes each: `scripts/run_sched_semantics_tests.sh`.

Known gaps:

- A single design is slow on a GPU: PicoRV32 runs at 2,900 clock cycles a second
  alone, but at 2.9 million with 4,096 copies together, and over 5 million in
  2-state mode (M1, December 2026). Icarus does 36,600 on one core.
- The first design with `real` numbers compiles the real library, which takes
  about two minutes; after that it comes from `~/Library/Caches/metalfpga`.
- A non-blocking write to a part of an array element, followed by a blocking
  write to the same element in the same time step, overwrites the whole element.
- What else is known to be wrong or missing: `docs/KNOWN_FAULTS.md`.

## Components

- Verilog-2005 frontend: parser, elaborator, and netlist flattener.
- Metal backend/runtime: MSL codegen, host scaffolding, and GPU scheduler.
- 4-state logic library: X/Z support when `--4state` is enabled.
- Real math library: high-accuracy real functions used by system tasks
  (see `docs/GPGA_REAL_API.md`).
- VCD writer with real signal support.

## Requirements

- macOS with Apple GPU and Metal support
- CMake + C++17 toolchain
- `git submodule update --init` (or clone with `--recursive`)
- Optional: Icarus Verilog for the regression tests, MPFR and pkg-config for
  `metalfpga_mpfr_verify` (`brew install icarus-verilog mpfr pkg-config`)

## Build

```sh
cmake -S . -B build
cmake --build build
```

Optional sanity check:

```sh
./build/metalfpga_smoke
```

Binaries:

- `./build/metalfpga_cli` - main CLI
- `./build/metalfpga_smoke` - quick sanity test
- `./build/metalfpga_crlibm_compare` - real math accuracy tester
- `./build/metalfpga_mpfr_verify` - referee for its disagreements (needs MPFR)

## Run

The program carries the Metal headers with it and runs from any folder. To try
changed headers without building it anew, name their folder in
`METALFPGA_INCLUDE`.

```sh
# Check syntax and elaborate design
./build/metalfpga_cli path/to/design.v

# Dump flattened netlist
./build/metalfpga_cli path/to/design.v --dump-flat

# Emit flattened netlist to a file
./build/metalfpga_cli path/to/design.v --emit-flat flat.txt

# Emit Metal shader code
./build/metalfpga_cli path/to/design.v --emit-msl output.metal

# Emit host runtime stub
./build/metalfpga_cli path/to/design.v --emit-host output.mm

# Run on GPU
./build/metalfpga_cli path/to/design.v --run

# Enable 4-state logic (X/Z support)
./build/metalfpga_cli path/to/design.v --4state

# VCD waveform output (requires --run)
./build/metalfpga_cli path/to/design.v --run --vcd-dir ./waves/
```

## CLI options

- `--emit-msl PATH` - write Metal shader source.
- `--emit-host PATH` - write host-side runtime stub.
- `--emit-flat PATH` - write flattened design.
- `--dump-flat` - print flattened design.
- `--top MODULE` - select top-level module.
- `--4state` - enable 4-state logic (X/Z).
- `--auto` - auto-discover `.v` files under the input directory.
- `--strict-1364` - stricter IEEE-1364 parsing and semantics checks.
- `--sdf PATH` - load SDF and match timing checks.
- `--version` - print version and exit.
- `--run` - execute on GPU.
- `--sched-vm` - run processes in the scheduler VM instead of generated code.
- `--fallback-diag` - tell which processes the VM leaves to generated code.
- `--count N` - number of kernel instances.
- `--service-capacity N` - how many lines of output fit into the buffer of an
  instance before the host empties it (default: 1024, less for many instances).
- `--recursion-depth N` - how deep a task or function may call itself (default
  1024).
- `--max-steps N` - max scheduler steps per dispatch.
- `--max-proc-steps N` - max scheduler steps per process.
- `--dispatch-timeout-ms N` - GPU dispatch timeout.
- `--run-verbose` - verbose runtime logging.
- `--source-bindings` - use source-level shader bindings.
- `--vcd-dir PATH` - directory for VCD output.
- `--vcd-steps N` - look for changes every N scheduler steps as well, not only
  at the end of every time step.
- `+ARG[=VALUE]` - plusargs for `$test$plusargs` and `$value$plusargs`.

## CRLIBM options

The `metalfpga_crlibm_compare` tool compares the real math library against
CRlibm on the CPU. Results are written to `artifacts/real_ulp/<tag>` by default.

- `--func list|all` - function list (comma-separated) or `all`.
- `--mode rn|rd|ru|rz|all` - rounding mode selection.
- `--count N` - number of random vectors per function/mode.
- `--seed N` - RNG seed.
- `--out-dir PATH` - output directory for summary and artifacts.
- `--trace` - emit per-vector `results.csv`.

The GPU itself is compared with `metalfpga_cli --crlibm-compare FUNCS --mode
MODE`, and timed with `--metal-throughput FUNCS`.

See `docs/CRLIBM_ULP_COMPARE.md` for methodology and artifact layout.

## Environment variables

- `METALFPGA_STRING_PAD=zero|space` - string literal padding (default `zero`).
- `METALFPGA_SPECIFY_DELAY_SELECT=fast|slow` - path delays from `min:typ:max` (default: `typ`).
- `METALFPGA_NEGATIVE_SETUP_MODE=allow|clamp|error` - negative setup handling (default `allow`).
- `METALFPGA_SDF_VERBOSE=1` - log SDF match/mismatch details.

## Documentation

- Implementation-defined behavior decisions: `docs/IEEE_1364_2005_IMPLEMENTATION_DEFINED_BEHAVIORS.md`
- VARY decisions: `docs/IEEE_1364_2005_VARY_DECISIONS.md`
- Real math API: `docs/GPGA_REAL_API.md`
- 4-state API: `docs/GPGA_4STATE_API.md`

## License

See `LICENSE` and `LICENSE.COMMERCIAL`.
