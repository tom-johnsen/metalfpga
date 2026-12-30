#include "tools/metal_crlibm_compare.hh"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include "thirdparty/crlibm/crlibm.h"
}

#include "gpga_real_test_ops.h"
#include "runtime/metal_runtime.hh"

namespace gpga {
namespace {

namespace fs = std::filesystem;

enum class Domain { kAny, kPositive, kMinusOneToOne, kGreaterMinusOne };
enum class Mode { kRn, kRd, kRu, kRz };

struct UnarySpec {
  const char* name;
  Domain domain;
  uint32_t operation[4];
  double (*reference[4])(double);
};

struct Stats {
  uint64_t total = 0;
  uint64_t pass = 0;
  uint64_t fail = 0;
  uint64_t max_ulp = 0;
  long double sum_ulp = 0;
  uint64_t worst_input0 = 0;
  uint64_t worst_input1 = 0;
  uint64_t worst_ref = 0;
  uint64_t worst_got = 0;
};

uint64_t BitsOf(double value) {
  uint64_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

double DoubleFromBits(uint64_t bits) {
  double value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

std::string Hex(uint64_t value) {
  std::ostringstream out;
  out << "0x" << std::hex << std::setfill('0') << std::setw(16) << value;
  return out.str();
}

const char* ModeName(Mode mode) {
  switch (mode) {
    case Mode::kRn: return "rn";
    case Mode::kRd: return "rd";
    case Mode::kRu: return "ru";
    case Mode::kRz: return "rz";
  }
  return "rn";
}

bool ParseMode(const std::string& value, Mode* out) {
  if (value == "rn") *out = Mode::kRn;
  else if (value == "rd") *out = Mode::kRd;
  else if (value == "ru") *out = Mode::kRu;
  else if (value == "rz") *out = Mode::kRz;
  else return false;
  return true;
}

bool IsNaN(uint64_t bits) {
  return ((bits >> 52) & 0x7ffu) == 0x7ffu &&
         (bits & 0x000fffffffffffffull) != 0;
}

bool IsInf(uint64_t bits) {
  return ((bits >> 52) & 0x7ffu) == 0x7ffu &&
         (bits & 0x000fffffffffffffull) == 0;
}

uint64_t OrderedBits(uint64_t bits) {
  return bits ^ ((bits >> 63) ? 0xffffffffffffffffull : 0x8000000000000000ull);
}

uint64_t ULPDiff(uint64_t a, uint64_t b) {
  const uint64_t oa = OrderedBits(a);
  const uint64_t ob = OrderedBits(b);
  return oa > ob ? oa - ob : ob - oa;
}

bool Accept(Domain domain, uint64_t bits) {
  if (IsNaN(bits) || IsInf(bits)) return false;
  const double value = DoubleFromBits(bits);
  switch (domain) {
    case Domain::kAny: return std::isfinite(value);
    case Domain::kPositive: return value > 0.0;
    case Domain::kMinusOneToOne: return value >= -1.0 && value <= 1.0;
    case Domain::kGreaterMinusOne: return value > -1.0;
  }
  return false;
}

std::vector<uint64_t> EdgeInputs() {
  return {0x0000000000000000ull, 0x8000000000000000ull,
          0x0000000000000001ull, 0x000fffffffffffffull,
          0x0010000000000000ull, 0x7fefffffffffffffull,
          BitsOf(1.0), BitsOf(-1.0), BitsOf(0.5), BitsOf(-0.5),
          BitsOf(2.0), BitsOf(-2.0), BitsOf(10.0), BitsOf(-10.0)};
}

uint64_t RandomFinite(std::mt19937_64* rng) {
  const uint64_t sign = ((*rng)() & 1ull) << 63;
  const uint64_t exponent = (*rng)() % 2047ull;
  return sign | (exponent << 52) | ((*rng)() & 0x000fffffffffffffull);
}

std::vector<uint64_t> MakeUnaryInputs(Domain domain, size_t count,
                                      std::mt19937_64* rng) {
  std::vector<uint64_t> result;
  for (uint64_t bits : EdgeInputs()) {
    if (Accept(domain, bits)) result.push_back(bits);
  }
  while (result.size() < count) {
    const uint64_t bits = RandomFinite(rng);
    if (Accept(domain, bits)) result.push_back(bits);
  }
  return result;
}

std::vector<std::pair<uint64_t, uint64_t>> MakePowInputs(
    size_t count, std::mt19937_64* rng) {
  std::vector<std::pair<uint64_t, uint64_t>> result;
  for (uint64_t base : EdgeInputs()) {
    result.emplace_back(base, BitsOf(-2.0));
    result.emplace_back(base, BitsOf(-0.5));
    result.emplace_back(base, BitsOf(0.0));
    result.emplace_back(base, BitsOf(0.5));
    result.emplace_back(base, BitsOf(1.0));
    result.emplace_back(base, BitsOf(2.0));
  }
  while (result.size() < count) {
    result.emplace_back(RandomFinite(rng), RandomFinite(rng));
  }
  return result;
}

bool WantFunction(const std::string& requested, const char* name) {
  if (requested == "all") return true;
  std::istringstream in(requested);
  std::string item;
  while (std::getline(in, item, ',')) {
    if (item == name) return true;
  }
  return false;
}

std::vector<UnarySpec> UnarySpecs() {
  return {
      {"exp", Domain::kAny, {GPGA_REAL_TEST_EXP_RN, GPGA_REAL_TEST_EXP_RD, GPGA_REAL_TEST_EXP_RU, GPGA_REAL_TEST_EXP_RZ}, {exp_rn, exp_rd, exp_ru, exp_rz}},
      {"log", Domain::kPositive, {GPGA_REAL_TEST_LOG_RN, GPGA_REAL_TEST_LOG_RD, GPGA_REAL_TEST_LOG_RU, GPGA_REAL_TEST_LOG_RZ}, {log_rn, log_rd, log_ru, log_rz}},
      {"log2", Domain::kPositive, {GPGA_REAL_TEST_LOG2_RN, GPGA_REAL_TEST_LOG2_RD, GPGA_REAL_TEST_LOG2_RU, GPGA_REAL_TEST_LOG2_RZ}, {log2_rn, log2_rd, log2_ru, log2_rz}},
      {"log10", Domain::kPositive, {GPGA_REAL_TEST_LOG10_RN, GPGA_REAL_TEST_LOG10_RD, GPGA_REAL_TEST_LOG10_RU, GPGA_REAL_TEST_LOG10_RZ}, {log10_rn, log10_rd, log10_ru, log10_rz}},
      {"log1p", Domain::kGreaterMinusOne, {GPGA_REAL_TEST_LOG1P_RN, GPGA_REAL_TEST_LOG1P_RD, GPGA_REAL_TEST_LOG1P_RU, GPGA_REAL_TEST_LOG1P_RZ}, {log1p_rn, log1p_rd, log1p_ru, log1p_rz}},
      {"expm1", Domain::kAny, {GPGA_REAL_TEST_EXPM1_RN, GPGA_REAL_TEST_EXPM1_RD, GPGA_REAL_TEST_EXPM1_RU, GPGA_REAL_TEST_EXPM1_RZ}, {expm1_rn, expm1_rd, expm1_ru, expm1_rz}},
      {"sin", Domain::kAny, {GPGA_REAL_TEST_SIN_RN, GPGA_REAL_TEST_SIN_RD, GPGA_REAL_TEST_SIN_RU, GPGA_REAL_TEST_SIN_RZ}, {sin_rn, sin_rd, sin_ru, sin_rz}},
      {"cos", Domain::kAny, {GPGA_REAL_TEST_COS_RN, GPGA_REAL_TEST_COS_RD, GPGA_REAL_TEST_COS_RU, GPGA_REAL_TEST_COS_RZ}, {cos_rn, cos_rd, cos_ru, cos_rz}},
      {"tan", Domain::kAny, {GPGA_REAL_TEST_TAN_RN, GPGA_REAL_TEST_TAN_RD, GPGA_REAL_TEST_TAN_RU, GPGA_REAL_TEST_TAN_RZ}, {tan_rn, tan_rd, tan_ru, tan_rz}},
      {"asin", Domain::kMinusOneToOne, {GPGA_REAL_TEST_ASIN_RN, GPGA_REAL_TEST_ASIN_RD, GPGA_REAL_TEST_ASIN_RU, GPGA_REAL_TEST_ASIN_RZ}, {asin_rn, asin_rd, asin_ru, asin_rz}},
      {"acos", Domain::kMinusOneToOne, {GPGA_REAL_TEST_ACOS_RN, GPGA_REAL_TEST_ACOS_RD, GPGA_REAL_TEST_ACOS_RU, GPGA_REAL_TEST_ACOS_RZ}, {acos_rn, acos_rd, acos_ru, acos_rz}},
      {"atan", Domain::kAny, {GPGA_REAL_TEST_ATAN_RN, GPGA_REAL_TEST_ATAN_RD, GPGA_REAL_TEST_ATAN_RU, GPGA_REAL_TEST_ATAN_RZ}, {atan_rn, atan_rd, atan_ru, atan_rz}},
      {"sinh", Domain::kAny, {GPGA_REAL_TEST_SINH_RN, GPGA_REAL_TEST_SINH_RD, GPGA_REAL_TEST_SINH_RU, GPGA_REAL_TEST_SINH_RZ}, {sinh_rn, sinh_rd, sinh_ru, sinh_rz}},
      {"cosh", Domain::kAny, {GPGA_REAL_TEST_COSH_RN, GPGA_REAL_TEST_COSH_RD, GPGA_REAL_TEST_COSH_RU, GPGA_REAL_TEST_COSH_RZ}, {cosh_rn, cosh_rd, cosh_ru, cosh_rz}},
      {"sinpi", Domain::kAny, {GPGA_REAL_TEST_SINPI_RN, GPGA_REAL_TEST_SINPI_RD, GPGA_REAL_TEST_SINPI_RU, GPGA_REAL_TEST_SINPI_RZ}, {sinpi_rn, sinpi_rd, sinpi_ru, sinpi_rz}},
      {"cospi", Domain::kAny, {GPGA_REAL_TEST_COSPI_RN, GPGA_REAL_TEST_COSPI_RD, GPGA_REAL_TEST_COSPI_RU, GPGA_REAL_TEST_COSPI_RZ}, {cospi_rn, cospi_rd, cospi_ru, cospi_rz}},
      {"tanpi", Domain::kAny, {GPGA_REAL_TEST_TANPI_RN, GPGA_REAL_TEST_TANPI_RD, GPGA_REAL_TEST_TANPI_RU, GPGA_REAL_TEST_TANPI_RZ}, {tanpi_rn, tanpi_rd, tanpi_ru, tanpi_rz}},
      {"asinpi", Domain::kMinusOneToOne, {GPGA_REAL_TEST_ASINPI_RN, GPGA_REAL_TEST_ASINPI_RD, GPGA_REAL_TEST_ASINPI_RU, GPGA_REAL_TEST_ASINPI_RZ}, {asinpi_rn, asinpi_rd, asinpi_ru, asinpi_rz}},
      {"acospi", Domain::kMinusOneToOne, {GPGA_REAL_TEST_ACOSPI_RN, GPGA_REAL_TEST_ACOSPI_RD, GPGA_REAL_TEST_ACOSPI_RU, GPGA_REAL_TEST_ACOSPI_RZ}, {acospi_rn, acospi_rd, acospi_ru, acospi_rz}},
      {"atanpi", Domain::kAny, {GPGA_REAL_TEST_ATANPI_RN, GPGA_REAL_TEST_ATANPI_RD, GPGA_REAL_TEST_ATANPI_RU, GPGA_REAL_TEST_ATANPI_RZ}, {atanpi_rn, atanpi_rd, atanpi_ru, atanpi_rz}},
  };
}

std::string KernelSource(const char* function, Mode mode) {
  if (std::string(function) == "pow") {
    return "#include \"gpga_real.h\"\n"
           "kernel void gpga_real_compare(\n"
           "    const device ulong* input0 [[buffer(0)]],\n"
           "    const device ulong* input1 [[buffer(1)]],\n"
           "    device ulong* output [[buffer(2)]],\n"
           "    uint gid [[thread_position_in_grid]]) {\n"
           "  output[gid] = gpga_pow_rn(input0[gid], input1[gid]);\n}\n";
  }
  return "#include \"gpga_real.h\"\n"
         "kernel void gpga_real_compare(\n"
         "    const device ulong* input0 [[buffer(0)]],\n"
         "    device ulong* output [[buffer(1)]],\n"
         "    uint gid [[thread_position_in_grid]]) {\n"
         "  output[gid] = gpga_" + std::string(function) + "_" +
         ModeName(mode) + "(input0[gid]);\n}\n";
}

bool RecordResult(Stats* stats, uint64_t input0, uint64_t input1,
                  uint64_t reference, uint64_t got, std::ofstream* mismatches,
                  uint64_t seed, const char* function, Mode mode) {
  uint64_t ulp = 0;
  bool ok = false;
  const char* status = "ok";
  if (IsNaN(reference) && IsNaN(got)) {
    ok = true;
  } else if (IsInf(reference) || IsInf(got)) {
    ok = reference == got;
    if (!ok) {
      status = "inf_mismatch";
      ulp = std::numeric_limits<uint64_t>::max();
    }
  } else {
    ulp = ULPDiff(reference, got);
    ok = ulp == 0;
    if (!ok) status = "ulp_mismatch";
  }
  ++stats->total;
  stats->sum_ulp += static_cast<long double>(ulp);
  if (ok) {
    ++stats->pass;
    return true;
  }
  ++stats->fail;
  *mismatches << seed << "\t" << function << "\t" << ModeName(mode)
              << "\t" << Hex(input0) << "\t" << Hex(input1)
              << "\t" << Hex(reference) << "\t" << Hex(got)
              << "\t" << ulp << "\t" << status << "\n";
  if (ulp > stats->max_ulp) {
    stats->max_ulp = ulp;
    stats->worst_input0 = input0;
    stats->worst_input1 = input1;
    stats->worst_ref = reference;
    stats->worst_got = got;
  }
  return false;
}

void WriteStats(std::ofstream* summary, const std::string& id, const Stats& stats,
                bool* first) {
  if (!*first) *summary << ",\n";
  *first = false;
  const long double average = stats.total ? stats.sum_ulp / stats.total : 0;
  *summary << "    {\n"
           << "      \"id\": \"" << id << "\",\n"
           << "      \"total\": " << stats.total << ",\n"
           << "      \"pass\": " << stats.pass << ",\n"
           << "      \"fail\": " << stats.fail << ",\n"
           << "      \"max_ulp\": " << stats.max_ulp << ",\n"
           << "      \"avg_ulp\": " << std::fixed << std::setprecision(6)
           << static_cast<double>(average) << ",\n"
           << "      \"worst_input0\": \"" << Hex(stats.worst_input0) << "\",\n"
           << "      \"worst_input1\": \"" << Hex(stats.worst_input1) << "\",\n"
           << "      \"worst_ref\": \"" << Hex(stats.worst_ref) << "\",\n"
           << "      \"worst_got\": \"" << Hex(stats.worst_got) << "\"\n"
           << "    }";
}

}  // namespace

bool RunMetalCrlibmCompare(const MetalCrlibmCompareOptions& options,
                           std::string* error) {
  if (options.count == 0u) {
    if (error) *error = "count must be positive";
    return false;
  }
  if (options.dispatch_chunk == 0u ||
      options.dispatch_chunk > std::numeric_limits<uint32_t>::max()) {
    if (error) *error = "dispatch chunk must be between 1 and UINT32_MAX";
    return false;
  }
  std::vector<Mode> modes;
  if (options.modes == "all") {
    modes = {Mode::kRn, Mode::kRd, Mode::kRu, Mode::kRz};
  } else {
    Mode mode;
    if (!ParseMode(options.modes, &mode)) {
      if (error) *error = "unknown mode: " + options.modes;
      return false;
    }
    modes.push_back(mode);
  }
  const fs::path out_dir = options.out_dir.empty()
      ? fs::path("artifacts/real_ulp/metal") : fs::path(options.out_dir);
  std::error_code ec;
  if (fs::exists(out_dir, ec) || !fs::create_directories(out_dir, ec)) {
    if (error) *error = "output directory exists or cannot be created: " + out_dir.string();
    return false;
  }

  MetalRuntime runtime;

  std::ofstream mismatches(out_dir / "mismatches.tsv");
  if (!mismatches) {
    if (error) *error = "cannot write mismatches.tsv";
    return false;
  }
  mismatches << "seed\tfunction\tmode\tinput0\tinput1\tcrlibm\tgpga\tulp\tstatus\n";

  std::mt19937_64 rng(options.seed);
  const unsigned long long fpu_token = crlibm_init();
  std::ofstream summary(out_dir / "summary.json");
  summary << "{\n  \"backend\": \"metal4\",\n  \"seed\": " << options.seed
          << ",\n  \"count\": " << options.count
          << ",\n  \"dispatch_chunk\": " << options.dispatch_chunk
          << ",\n  \"results\": [\n";
  bool first = true;
  for (const UnarySpec& spec : UnarySpecs()) {
    if (!WantFunction(options.functions, spec.name)) continue;
    for (Mode mode : modes) {
      const size_t mode_index = static_cast<size_t>(mode);
      const std::vector<uint64_t> inputs = MakeUnaryInputs(spec.domain, options.count, &rng);
      std::vector<uint64_t> references(inputs.size());
      for (size_t i = 0; i < inputs.size(); ++i) {
        references[i] = BitsOf(spec.reference[mode_index](DoubleFromBits(inputs[i])));
      }
      if (!runtime.CompileSource(KernelSource(spec.name, mode), {"include"}, error)) {
        crlibm_exit(fpu_token);
        return false;
      }
      MetalKernel kernel;
      if (!runtime.CreateKernel("gpga_real_compare", &kernel, error)) {
        crlibm_exit(fpu_token);
        return false;
      }
      Stats stats;
      for (size_t offset = 0; offset < inputs.size();) {
        const size_t chunk =
            std::min(options.dispatch_chunk, inputs.size() - offset);
        MetalBuffer input0 = runtime.CreateBuffer(
            chunk * sizeof(uint64_t), inputs.data() + offset);
        MetalBuffer output = runtime.CreateBuffer(chunk * sizeof(uint64_t), nullptr);
        if (!input0.contents() || !output.contents()) {
          if (error) *error = "Metal buffer allocation failed";
          crlibm_exit(fpu_token);
          return false;
        }
        const std::vector<MetalBufferBinding> bindings = {
            {0u, &input0}, {1u, &output}};
        if (!runtime.Dispatch(kernel, bindings, static_cast<uint32_t>(chunk), error,
                              options.dispatch_timeout_ms)) {
          crlibm_exit(fpu_token);
          return false;
        }
        const auto* got = static_cast<const uint64_t*>(output.contents());
        for (size_t i = 0; i < chunk; ++i) {
          RecordResult(&stats, inputs[offset + i], 0u, references[offset + i],
                       got[i], &mismatches, options.seed, spec.name, mode);
        }
        offset += chunk;
      }
      WriteStats(&summary, std::string(spec.name) + ":" + ModeName(mode), stats, &first);
    }
  }
  if (WantFunction(options.functions, "pow") &&
      (options.modes == "all" || options.modes == "rn")) {
    const std::vector<std::pair<uint64_t, uint64_t>> pairs =
        MakePowInputs(options.count, &rng);
    std::vector<uint64_t> input0(pairs.size());
    std::vector<uint64_t> input1(pairs.size());
    std::vector<uint64_t> references(pairs.size());
    for (size_t i = 0; i < pairs.size(); ++i) {
      input0[i] = pairs[i].first;
      input1[i] = pairs[i].second;
      references[i] = BitsOf(pow_rn(DoubleFromBits(input0[i]), DoubleFromBits(input1[i])));
    }
    if (!runtime.CompileSource(KernelSource("pow", Mode::kRn), {"include"}, error)) {
      crlibm_exit(fpu_token);
      return false;
    }
    MetalKernel kernel;
    if (!runtime.CreateKernel("gpga_real_compare", &kernel, error)) {
      crlibm_exit(fpu_token);
      return false;
    }
    Stats stats;
    for (size_t offset = 0; offset < input0.size();) {
      const size_t chunk =
          std::min(options.dispatch_chunk, input0.size() - offset);
      MetalBuffer a = runtime.CreateBuffer(
          chunk * sizeof(uint64_t), input0.data() + offset);
      MetalBuffer b = runtime.CreateBuffer(
          chunk * sizeof(uint64_t), input1.data() + offset);
      MetalBuffer output = runtime.CreateBuffer(chunk * sizeof(uint64_t), nullptr);
      if (!a.contents() || !b.contents() || !output.contents()) {
        if (error) *error = "Metal buffer allocation failed";
        crlibm_exit(fpu_token);
        return false;
      }
      const std::vector<MetalBufferBinding> bindings = {
          {0u, &a}, {1u, &b}, {2u, &output}};
      if (!runtime.Dispatch(kernel, bindings, static_cast<uint32_t>(chunk), error,
                            options.dispatch_timeout_ms)) {
        crlibm_exit(fpu_token);
        return false;
      }
      const auto* got = static_cast<const uint64_t*>(output.contents());
      for (size_t i = 0; i < chunk; ++i) {
        RecordResult(&stats, input0[offset + i], input1[offset + i],
                     references[offset + i], got[i], &mismatches,
                     options.seed, "pow", Mode::kRn);
      }
      offset += chunk;
    }
    WriteStats(&summary, "pow:rn", stats, &first);
  }
  crlibm_exit(fpu_token);
  summary << "\n  ]\n}\n";
  std::cout << "Metal 4 ULP comparison complete. Results in " << out_dir << "\n";
  return true;
}

}  // namespace gpga
