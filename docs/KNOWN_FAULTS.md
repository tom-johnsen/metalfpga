# Known faults

Found on 2026-12-30 by stressing every option, some 100 small designs in all four
modes, 600 damaged input files and the Icarus test suite, on commit 4f2dd14.
Every entry was reproduced; "all modes" means 2-state and 4-state, with and
without `--sched-vm`.

## Wrong results without a word

| No. | What is wrong | Where |
| --- | --- | --- |
| 1 | Ranges other than `[n:0]` pick the wrong bits: `reg [0:7] a`, `reg [7:4] c`, `reg [3:-4] b`, arrays such as `m [4:7]`, ports too | all modes |
| 2 | The variable of an unrolled `for` loop does not exist while the loop runs: other processes and the waveform file never see it change | all modes |
| 3 | In the loop it is a 32-bit number, whatever its declared width: `{i, j}` and `~i` are wrong | all modes |
| 4 | Sequential primitives (`table` with a state: flip-flops, latches) do not work; rows with `?` give x in 4-state | all modes |
| 5 | Bits of a wire that nobody drives are 0 instead of z when other bits are driven | all modes |
| 6 | `%s` with a variable prints nothing | all modes |
| 7 | `--count 100000` and `--service-capacity 100000000` print nothing and end with exit code 0 (70,000 and 8,000,000 still work) | all modes |
| 8 | `**` groups from the right (`2**3**2` is 512, not 64), `-i ** 2` is negative; `(-1) ** -1` and `1 ** -1` are 0 | all modes |
| 9 | Computed wires are one step late in the waveform file | `--sched-vm`, 2-state |
| 10 | `METALFPGA_RESIDENCY_SET=0` prints `<missing>` for every value | all modes |
| 11 | `assign q = s;` in a process takes the value once and does not follow `s` | all modes |
| 12 | `$fopen` with one argument gives 1 instead of a channel bit, and channel 1 (`$fdisplay(1, ...)`) does not reach the terminal | all modes |
| 13 | A shift by an amount of more than 64 bits looks at the low bits only: `1 >> {1'b1, 64'b0}` is 1 | all modes |
| 14 | Drive strengths, `$fscanf` with `%u` and `%z`, some `inout` and `wand`/`wor` nets differ from Icarus; causes not separated yet | 4-state VM |

## Hangs and breaks off

| No. | What is wrong | Where |
| --- | --- | --- |
| 20 | `while (i < 30) i = i + 1;` never ends: the condition is worked out once, before the loop | 4-state without the VM |
| 21 | A process that prints more than 1,024 lines (`--service-capacity`) without waiting breaks off; below that capacity whole runs do | without the VM |
| 22 | Ctrl-C and `kill` do nothing while the GPU is stuck; only `kill -9` helps | all modes |
| 23 | `--max-steps 0` hangs | all modes |
| 24 | Recursive tasks, tasks of another instance (`u.inc;`) and events in a list (`@(posedge c or e)`) stop the run | all modes |
| 25 | `disable` of a named block with a `forever` in it stops the run | without the VM |
| 26 | Numbers that are none (`--count abc`) end in an uncaught exception; `3x`, `1.5` and `4294967296` are taken as 3, 1 and 0 | |
| 27 | Very deep nesting (20,000 brackets) overflows the stack, 5,000 terms take minutes; `--auto` dies when any file in the folder does that | |

## Does not compile

| No. | What is missing |
| --- | --- |
| 40 | `for` loops whose bound is a variable, that take more than 100,000 rounds, or that end by wrapping round |
| 41 | Functions with a loop that depends on an argument or a `while`, and recursive functions |
| 42 | Parameters that are strings |
| 43 | Path delays in `specify` blocks (`(a => y) = 3;`) |
| 44 | A local variable in a task that is read before it is written, with an array |
| 45 | `$feof` and other file functions as an argument of `$display`; arrays of `pullup` and switches |
| 46 | Files that begin with a byte order mark; `--help` ends with exit code 2; running outside the repository |

## The Icarus test suite

Of the 1,395 normal tests of `goldentests/ivtest` that could be compared, 863 print
exactly what Icarus prints and 18 more pass with other spacing (4-state, VM). 256
give another result, 243 end with an error message, 15 take longer than 10 s.
