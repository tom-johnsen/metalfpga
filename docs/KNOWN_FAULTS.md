# Known faults

On 2026-12-30 every option was stressed, with small designs in all four modes,
random programs, 600 damaged input files and the Icarus test suite. That gave a
list of 29 faults; all of them are fixed, and so are some 60 that turned up on the
way. This page says what is left.

## Different on purpose

- Without `--4state` there is no x and no z: what they would be is 0, and a change
  from x to 0 at the start wakes nobody.
- Processes that wake at the same time run in the order of the source,
  combinational ones first at the start; Icarus takes the one that has waited
  longest. A testbench that depends on this order has a race.
- `assign` and `force` in a process follow their right side, as the standard has
  it; Icarus takes the value once.
- `'h0 + 'sh80000000` is unsigned, as the standard has it.

## Wrong results

| What | Where |
| --- | --- |
| With several top modules only one runs (a warning says which; `--top` picks another) | all modes |
| A non-blocking write to a part of an array element, followed by a blocking write to the same element in the same time step, overwrites the whole element | all modes |
| `%v` knows St, Pu and HiZ only as far as the value shows them; the strength of a net is not kept, so two switches in a row can give x instead of the stronger value | 4-state |
| `x[i +: 4]` with a variable `i` that reaches over the edge can be x altogether, also the bits inside | 4-state |
| `0 ** -1` is 0 instead of x; infinity and NaN become the integer 0 instead of x | 4-state |
| `%m` and VCD files name a generate block `row__0` instead of `row[0]`, and `%m` leaves out named blocks | all modes |
| Functions in a concatenation (`{$fgetc(f), $fgetc(f)}`) are called from the right to the left | all modes |
| `\a.b ` (an escaped name with a point) and `a.b` (b of the instance a) are the same signal | all modes |
| The charge of a `trireg` behind a switch does not reach the other side | 4-state |
| `localparam [7:0] P = -1.0` keeps the real number instead of 255 | all modes |
| A text that goes on after a `\` at the end of the line keeps the line break; `%d` without an argument prints `<missing>` | all modes |
| `` $printtimescale `` prints other words than Icarus, and `%x` or `%b` of a real number its bits | all modes |

## Not supported

| What | What it says |
| --- | --- |
| **A memory of another instance** (`u.mem[0] = 3`, `$readmemh(..., u.mem)`, reading `u.mem[i]`); its registers and wires work | invalid operands to binary expression, from Metal; `u.mem[1][3:0]`: part select requires identifier |
| A parameter of another instance (`u.P`) | use of undeclared identifier, from Metal |
| `force`, `assign`, `release` and `deassign` in a process for a part of a variable or a concatenation | expected '=' in force statement |
| Switches (`tran`, `cmos`) inside generate blocks | not supported in generate blocks |
| Tasks of a module above, called by its name (`top.task`) | unknown task |
| `defparam` through generate blocks with an index in the middle | unknown instance |
| Arrays, `disable` and `$sqrt` in functions that parameters are worked out with | not supported in constant function |
| An array inside a recursive task or function, or a fork that it calls itself in | an inside ... / calls itself inside of a fork |
| `$readmemh` and `$writememh` with a file that cannot be opened: the run ends instead of going on | failed to open readmem file |
| `$q_initialize` and its kin, `$countdrivers`, `$dist_*` | unsupported system function |

## Speed

A single design is slow on a GPU: the strength of this program is many of them at
once (`--count`). PicoRV32 runs at 2,900 clock cycles a second alone and at 2.9
million with 4,096 copies together (M1, `--4state`); Icarus does 36,600 on one core.
The same CPU as one function per clock edge, written by Verilator, reached 28,000
alone and 52 million together, so there is more to gain. Designs with feedback,
switches, `force` or timing checks still work out all combinational logic at every
step. The VM (`--sched-vm`) keeps its signals in main memory and is slower.
Apple's compiler needs half a minute for a thousand registers. Values of thousands of bits take
Apple's compiler minutes, or make it give up.

## The Icarus test suite

1,171 of the 1,395 tests that Icarus itself runs give the same output line by line
(`--4state --sched-vm`); 863 did before. Of the others, 122 print something else
(mostly strengths, races, names of generate blocks and time formats), 88 are
refused, and 14 do not finish in 10 seconds, most of them for their very wide
numbers. Three differ because Icarus does not follow the
right side of an `assign` in a process.
