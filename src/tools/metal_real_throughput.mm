#include "tools/metal_real_throughput.hh"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "runtime/metal_runtime.hh"

namespace gpga {
namespace {

struct OperationSpec {
  std::string id;
  std::string call;
};

const std::vector<std::string>& UnaryFunctions() {
  static const std::vector<std::string> functions = {
      "exp", "log", "log2", "log10", "log1p", "expm1", "sin",
      "cos", "tan", "asin", "acos", "atan", "sinh", "cosh",
      "sinpi", "cospi", "tanpi", "asinpi", "acospi", "atanpi"};
  return functions;
}

bool IsUnaryFunction(const std::string& name) {
  return std::find(UnaryFunctions().begin(), UnaryFunctions().end(), name) !=
         UnaryFunctions().end();
}

bool IsMode(const std::string& mode) {
  return mode == "rn" || mode == "rd" || mode == "ru" || mode == "rz";
}

bool ParseOperation(const std::string& value, OperationSpec* out,
                    std::string* error) {
  const size_t colon = value.find(':');
  if (colon == std::string::npos || value.find(':', colon + 1) != std::string::npos) {
    if (error) *error = "operation must use function:mode syntax: " + value;
    return false;
  }
  const std::string function = value.substr(0, colon);
  const std::string mode = value.substr(colon + 1);
  if (function == "pow") {
    if (mode != "rn") {
      if (error) *error = "throughput mode supports pow:rn only";
      return false;
    }
    out->id = value;
    out->call = "gpga_pow_rn(x, gpga_bits_to_real(0x3fe8000000000000ul))";
    return true;
  }
  if (!IsUnaryFunction(function) || !IsMode(mode)) {
    if (error) *error = "unknown throughput operation: " + value;
    return false;
  }
  out->id = value;
  out->call = "gpga_" + function + "_" + mode + "(x)";
  return true;
}

bool ParseOperations(const std::string& requested, std::vector<OperationSpec>* out,
                     std::string* error) {
  if (requested == "all") {
    for (const std::string& function : UnaryFunctions()) {
      for (const char* mode : {"rn", "rd", "ru", "rz"}) {
        OperationSpec operation;
        if (!ParseOperation(function + ":" + mode, &operation, error)) return false;
        out->push_back(std::move(operation));
      }
    }
    OperationSpec pow;
    if (!ParseOperation("pow:rn", &pow, error)) return false;
    out->push_back(std::move(pow));
    return true;
  }
  std::istringstream input(requested);
  std::string value;
  while (std::getline(input, value, ',')) {
    OperationSpec operation;
    if (value.empty() || !ParseOperation(value, &operation, error)) return false;
    out->push_back(std::move(operation));
  }
  if (out->empty()) {
    if (error) *error = "at least one throughput operation is required";
    return false;
  }
  return true;
}

std::string KernelSource(const OperationSpec& operation) {
  return "#include \"gpga_real.h\"\n"
         "kernel void gpga_real_throughput(\n"
         "    device ulong* output [[buffer(0)]],\n"
         "    constant ulong& stream_offset [[buffer(1)]],\n"
         "    uint gid [[thread_position_in_grid]]) {\n"
         "  ulong state = ((ulong)gid + stream_offset + 1ul) * "
         "0x9e3779b97f4a7c15ul;\n"
         "  state ^= state >> 30;\n"
         "  state *= 0xbf58476d1ce4e5b9ul;\n"
         "  state ^= state >> 27;\n"
         "  ulong bits = 0x3fe0000000000000ul | "
         "(state & 0x000ffffffffffffful);\n"
         "  gpga_double x = gpga_bits_to_real(bits);\n"
         "  gpga_double result = " + operation.call + ";\n"
         "  output[gid] = gpga_real_to_bits(result);\n"
         "}\n";
}

bool MultiplyOverflows(uint64_t a, uint64_t b) {
  return a != 0u && b > std::numeric_limits<uint64_t>::max() / a;
}

}  // namespace

bool RunMetalRealThroughput(const MetalRealThroughputOptions& options,
                            std::string* error) {
  if (options.count == 0u || options.rounds == 0u) {
    if (error) *error = "count and throughput rounds must be positive";
    return false;
  }
  if (options.dispatch_chunk == 0u ||
      options.dispatch_chunk > std::numeric_limits<uint32_t>::max()) {
    if (error) *error = "dispatch chunk must be between 1 and UINT32_MAX";
    return false;
  }
  if (MultiplyOverflows(options.count, options.rounds)) {
    if (error) *error = "count times throughput rounds overflows uint64_t";
    return false;
  }

  std::vector<OperationSpec> operations;
  if (!ParseOperations(options.functions, &operations, error)) return false;

  MetalRuntime runtime;
  const size_t max_chunk = std::min(options.count, options.dispatch_chunk);
  MetalBuffer output;
  uint64_t stream_offset = options.seed;
  MetalBuffer state;
  const std::vector<MetalBufferBinding> bindings = {
      {0u, &output}, {1u, &state}};

  const uint64_t calls_per_operation =
      static_cast<uint64_t>(options.count) * options.rounds;
  uint64_t total_dispatches = 0u;
  for (const OperationSpec& operation : operations) {
    if (!runtime.CompileSource(KernelSource(operation), {"include"}, error)) {
      return false;
    }
    MetalKernel kernel;
    if (!runtime.CreateKernel("gpga_real_throughput", &kernel, error)) {
      return false;
    }
    if (!output.contents()) {
      output = runtime.CreateBuffer(max_chunk * sizeof(uint64_t), nullptr);
      state = runtime.CreateBuffer(sizeof(stream_offset), &stream_offset);
      if (!output.contents() || !state.contents()) {
        if (error) *error = "Metal buffer allocation failed";
        return false;
      }
    }

    const auto start = std::chrono::steady_clock::now();
    uint64_t dispatches = 0u;
    for (uint64_t round = 0u; round < options.rounds; ++round) {
      const uint64_t round_offset = options.seed + round * options.count;
      for (size_t offset = 0u; offset < options.count;) {
        const size_t chunk = std::min(options.dispatch_chunk, options.count - offset);
        *static_cast<uint64_t*>(state.contents()) = round_offset + offset;
        if (!runtime.Dispatch(kernel, bindings, static_cast<uint32_t>(chunk), error,
                              options.dispatch_timeout_ms)) {
          return false;
        }
        ++dispatches;
        offset += chunk;
      }
    }
    const auto end = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration_cast<
        std::chrono::duration<double>>(end - start).count();
    const uint64_t checksum = *static_cast<const uint64_t*>(output.contents());
    const double giga_calls_per_second =
        seconds > 0.0 ? static_cast<double>(calls_per_operation) / seconds / 1.0e9
                      : 0.0;
    total_dispatches += dispatches;
    std::cout << "Metal real throughput operation=" << operation.id
              << " function_calls=" << calls_per_operation
              << " dispatches=" << dispatches
              << " chunk=" << options.dispatch_chunk
              << " wall_seconds=" << std::fixed << std::setprecision(6) << seconds
              << " giga_calls_per_second=" << std::setprecision(6)
              << giga_calls_per_second
              << " checksum=0x" << std::hex << checksum << std::dec << "\n";
  }
  std::cout << "Metal real throughput complete: operations=" << operations.size()
            << " total_function_calls="
            << calls_per_operation * operations.size()
            << " total_dispatches=" << total_dispatches << "\n";
  return true;
}

}  // namespace gpga
