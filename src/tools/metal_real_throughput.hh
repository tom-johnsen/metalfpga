#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace gpga {

struct MetalRealThroughputOptions {
  size_t count = 1000000u;
  uint64_t rounds = 1u;
  uint64_t seed = 1u;
  std::string functions = "tanpi:rn";
  size_t dispatch_chunk = 1000000u;
  uint32_t dispatch_timeout_ms = 0u;
};

bool RunMetalRealThroughput(const MetalRealThroughputOptions& options,
                            std::string* error);

}  // namespace gpga
