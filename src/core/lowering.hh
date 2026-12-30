#pragma once

#include "frontend/ast.hh"
#include "utils/diagnostics.hh"

namespace gpga {

struct LowerOptions {
  /// Calls that a recursive task or function may be inside itself.
  int recursion_depth = 1024;
};

/// Rewrites a parsed program into the simpler Verilog that elaboration and the
/// generators know: every range is [n:0], tasks are part of the process that
/// calls them, functions that need to run (loops, recursion) as well, and a for
/// loop in a process is a loop.
bool LowerProgram(Program* program, const LowerOptions& options,
                  Diagnostics* diagnostics);

}  // namespace gpga
