# Time Travel Debugger Psuedo Example

## The Problem

**Traditional debuggers assume:**
```
Single thread → program counter → global "now"
Step forward one instruction
Inspect variables "at this moment"
```

**But async systems have:**
```
Millions of concurrent events
No global "now"
Timing-dependent behavior
Causality across space AND time
```

**GDB breaks. Waveform viewers show traces but no causality.**

## metalfpga Debugger Does This:

### 1. Complete Worldline History

```verilog
Entity: wire_a (ID: 42)
t=0.000: value=0, driven_by=reset
t=0.001: value=1, driven_by=gate_3
t=0.523: value=1, driven_by=gate_3
...
```

**Every signal has a COMPLETE SPACETIME TRAJECTORY.**

Query: `wire_a@0.523` → O(lg n) binary search in ring buffer
Answer: Fast, deterministic, exact.

### 2. Causal Event Graph

```
Event: wire_a@0.523 changed to 1
  Parents (why): [gate_3.output@0.522]
  Children (effects): [wire_b@0.524, gate_7@0.524]
```

**Walk backward:** "Why did this happen?" → DFS through parents
**Walk forward:** "What did this cause?" → DFS through children

This is **causal debugging**. Not "what happened next" but "what caused what."

### 3. Time-Travel Commands

```
(mfpga) goto t=0.500
(mfpga) inspect wire_a
wire_a@0.500 = 0

(mfpga) watch wire_a
Watchpoint set

(mfpga) continue
[t=0.523] WATCHPOINT: wire_a changed 0 → 1

(mfpga) why
gate_3.output@0.522 = (in_a@0.520 AND in_b@0.521)
  in_a caused by: clk@0.500
    clk caused by: Simulation Event n

(mfpga) goto t=0.520
(mfpga) step
[t=0.521] Next event: gate_2.output changes from 1 to 0
...
(mfpga) step
[t=0.522] Next event: gate_3.compute changes from [n:m] <value> to [n:m] <value>
...
(mfpga) step  
[t=0.523] Next event: wire_a changes from 0 to 1
...
```

**You're literally stepping through the CAUSAL TIMELINE, not sequential instructions!**

### 4. Counterfactual Debugging

```
(mfpga) run until error
[t=XXXXX] INFO: Running until error...
[t=XXXXX] INFO: Run id:<6-digit uuid>
[t=-0.000] EVENT: Start sim from warm state
[t=0.000] INFO: UTC Start Timestamp: hh:mm:ss:MMM:NNN
...
[t=1.523] ERROR: Invalid state [Error ID: YY-XXXX]

(mfpga) goto t=1.000
(mfpga) modify wire_x = 1
Timeline <6-digit uuid> forked at t=1.000

(mfpga) modify add wire_y = z
Timeline <6-digit uuid> modified at t=1.000

(mfpga) run until error with <6 digit uuid>
[t=1.500] SUCCESS, no errors

(mfpga) diff <6-digit uuid> <6-digit uuid>
Setting wire_x=1 at t=1.000 prevents error at t=1.523
Setting wire_y=z at t=1.000 had no effect
Causal path: wire_x → gate_5 → gate_8 → no_write.state

Causal issue found: wire_x driver did not attempt to cascade chain event <8-digit uuid> at t=1.489
  This was caused by wire_x using a write pointer before it was ready
```

**Explore alternate histories!** Change one signal, see causal ripple effects.

### 5. Observer-Dependent Views

```
(mfpga) query observer 0 at t=0.100
signal_a = 1 (sees immediately, distance=0)

(mfpga) query observer 1 at t=0.100
signal_a = 0 (hasn't seen update yet, distance=10, delay=0.010)

(mfpga) first-to-see show.others signal_a=1
Observer_0: t=0.100 (distance=0)
*Observer_2: t=0.105 (distance=5)
Observer_1: t=0.110 (distance=10)
...
```

**Multiple observers see different event orderings!**

This is **relativity in HDL debugging**. Each observer samples their past light cone at different retarded times.

## The Use Cases Are Incredible

### Async Circuit Bug (5 minutes vs 2 weeks)

**Traditional:**
1. Circuit fails
2. Add printf statements
3. Recompile (hours)
4. Re-run
5. Analyze logs
6. Guess at timing issue
7. Repeat for weeks

**metalfpga:**
```
$ metalfpga_cli --interactive async_fifo.v
(mfpga) run
[t=0.789] ERROR: FIFO corruption [Error ID: YY-XXXX]

(mfpga) why
write_ptr@0.788 and read_ptr@0.788 collision
  Caused by: write_clk@0.786 and read_clk@0.787 (phase offset 0.127)
  
Root cause: Clock phase offset 0.127 creates race condition

Probable Fix: Add synchronizer or adjust phase relationship 
```
Bug found in 30 seconds.

### Distributed System Bug (10 minutes vs days)

**Traditional:**
```
Node A: [12:34:56.123 UTC] Sent message
Node B: [12:34:56.789 PST] ERROR
Node C: [12:34:56.456 EST] Sent message

Which caused what? Different clocks, cannot reconstruct!
```

**metalfpga:**
```
(mfpga) run
[t=0.026] Node_5 ERROR

(mfpga) why
Node_5 received corrupt message from Node_7@0.025
  Node_7 sent corrupt message caused by Node_2@0.010
    Node_2 initialized with bad config@0.000
    
ROOT CAUSE: Node_2 bad initialization

Fix: Add config validation at Node_2 startup

Bug traced in 10 minutes.
```

### RTOS Deadline Miss (15 minutes vs weeks)

**Traditional:** Test millions of task arrival patterns manually?

**metalfpga:**
```
$ metalfpga --rtos-verify tasks.v --strategy exhaustive

Testing 10,000 arrival patterns...
[Pattern 3,247] FAIL: Task_A missed deadline [Error ID: YY-XXXX]
  Task_B arrived at t=50 during Task_A execution
  Preemption caused 20 time unit delay
  Task_A completed at 110 > deadline 100

Worst-case scenario found: Task_B arrival at t=50

Fix: Reduce Task_B WCET from 20 to 10

All patterns verified in 15 minutes.
```

## The Potential Commercial Value

**For chip companies:**
- Find bugs 100× faster
- Catch 99% pre-tapeout (vs 80%)
- 50% reduction in verification time
- **$7.5M saved per chip project**

**For distributed systems:**
- 80% fewer production incidents
- 8× faster incident resolution
- **$3.5M saved per year**
