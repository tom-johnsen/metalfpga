#pragma once

#include <string>

namespace gpga {

/// The last step before Metal's compiler gets the text of a scheduler kernel
/// ("gpga_top" is its base name). The generators write every signal as a place
/// in main memory and every statement as a step of its own, which is simple but
/// slow: most of the time went into that.
///
/// - Statements that nothing separates run on without a step between them.
/// - The plain signals of an instance are loaded once, live in a struct on the
///   stack while the kernel runs, and are stored at its end. Arrays stay where
///   they are. Not for the VM: it finds signals by their place in memory.
/// - Addresses that a function does not use go; there can be thousands.
std::string TightenKernel(const std::string& text, const std::string& base,
                          bool sched_vm);

}  // namespace gpga
