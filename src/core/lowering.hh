#pragma once

#include "frontend/ast.hh"

namespace gpga {

/// The seeds that $random and $urandom share across the whole design.
inline constexpr char kRandomSeed[] = "__gpga_held_random_seed";
inline constexpr char kUrandomSeed[] = "__gpga_held_urandom_seed";

struct LowerOptions {
  /// Calls that a recursive task or function may be inside itself.
  int recursion_depth = 1024;
};

/// Rewrites a parsed program into the simpler Verilog that elaboration and the
/// generators know: every range is [n:0], tasks are part of the process that
/// calls them, functions that need to run (loops, recursion) as well, and a for
/// loop in a process is a loop.
/// What it cannot do goes to the module's `faults`: a module that nobody uses
/// may hold anything.
void LowerProgram(Program* program, const LowerOptions& options);

}  // namespace gpga
