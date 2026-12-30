#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace gpga {

struct MetalCrlibmCompareOptions {
  size_t count = 10000u;
  uint64_t seed = 1u;
  std::string functions = "all";
  std::string modes = "rn";
  std::string out_dir;
  size_t dispatch_chunk = 1000000u;
  uint32_t dispatch_timeout_ms = 0u;
};

bool RunMetalCrlibmCompare(const MetalCrlibmCompareOptions& options,
                           std::string* error);

}  // namespace gpga
