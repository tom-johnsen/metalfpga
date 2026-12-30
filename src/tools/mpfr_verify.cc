#include <mpfr.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr std::array<mpfr_prec_t, 4> kPrecisions = {256, 512, 1024, 2048};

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

uint64_t ParseBits(const std::string& text) {
  return std::stoull(text, nullptr, 0);
}

mpfr_rnd_t ParseRoundingMode(const std::string& mode) {
  if (mode == "rn") return MPFR_RNDN;
  if (mode == "rd") return MPFR_RNDD;
  if (mode == "ru") return MPFR_RNDU;
  if (mode == "rz") return MPFR_RNDZ;
  throw std::runtime_error("unknown rounding mode: " + mode);
}

std::string Hex(uint64_t value) {
  std::ostringstream stream;
  stream << "0x" << std::hex << std::setfill('0') << std::setw(16) << value;
  return stream.str();
}

struct MpfrValue {
  explicit MpfrValue(mpfr_prec_t precision) { mpfr_init2(value, precision); }
  ~MpfrValue() { mpfr_clear(value); }
  MpfrValue(const MpfrValue&) = delete;
  MpfrValue& operator=(const MpfrValue&) = delete;
  mpfr_t value;
};

void DivideByPi(mpfr_ptr result, mpfr_srcptr input, mpfr_prec_t precision) {
  MpfrValue pi(precision);
  mpfr_const_pi(pi.value, MPFR_RNDN);
  mpfr_div(result, input, pi.value, MPFR_RNDN);
}

uint64_t Evaluate(const std::string& function, const std::string& mode,
                  uint64_t input0, uint64_t input1, mpfr_prec_t precision) {
  MpfrValue x(precision);
  MpfrValue y(precision);
  MpfrValue result(precision);
  mpfr_set_d(x.value, DoubleFromBits(input0), MPFR_RNDN);
  mpfr_set_d(y.value, DoubleFromBits(input1), MPFR_RNDN);

  if (function == "exp") mpfr_exp(result.value, x.value, MPFR_RNDN);
  else if (function == "log") mpfr_log(result.value, x.value, MPFR_RNDN);
  else if (function == "log2") mpfr_log2(result.value, x.value, MPFR_RNDN);
  else if (function == "log10") mpfr_log10(result.value, x.value, MPFR_RNDN);
  else if (function == "log1p") mpfr_log1p(result.value, x.value, MPFR_RNDN);
  else if (function == "expm1") mpfr_expm1(result.value, x.value, MPFR_RNDN);
  else if (function == "sin") mpfr_sin(result.value, x.value, MPFR_RNDN);
  else if (function == "cos") mpfr_cos(result.value, x.value, MPFR_RNDN);
  else if (function == "tan") mpfr_tan(result.value, x.value, MPFR_RNDN);
  else if (function == "asin") mpfr_asin(result.value, x.value, MPFR_RNDN);
  else if (function == "acos") mpfr_acos(result.value, x.value, MPFR_RNDN);
  else if (function == "atan") mpfr_atan(result.value, x.value, MPFR_RNDN);
  else if (function == "sinh") mpfr_sinh(result.value, x.value, MPFR_RNDN);
  else if (function == "cosh") mpfr_cosh(result.value, x.value, MPFR_RNDN);
  else if (function == "sinpi") mpfr_sinpi(result.value, x.value, MPFR_RNDN);
  else if (function == "cospi") mpfr_cospi(result.value, x.value, MPFR_RNDN);
  else if (function == "tanpi") mpfr_tanpi(result.value, x.value, MPFR_RNDN);
  else if (function == "asinpi") {
    mpfr_asin(result.value, x.value, MPFR_RNDN);
    DivideByPi(result.value, result.value, precision);
  } else if (function == "acospi") {
    mpfr_acos(result.value, x.value, MPFR_RNDN);
    DivideByPi(result.value, result.value, precision);
  } else if (function == "atanpi") {
    mpfr_atan(result.value, x.value, MPFR_RNDN);
    DivideByPi(result.value, result.value, precision);
  } else if (function == "pow") {
    mpfr_pow(result.value, x.value, y.value, MPFR_RNDN);
  } else {
    throw std::runtime_error("unsupported function: " + function);
  }

  return BitsOf(mpfr_get_d(result.value, ParseRoundingMode(mode)));
}

std::vector<std::string> SplitTabs(const std::string& line) {
  std::vector<std::string> fields;
  std::istringstream stream(line);
  std::string field;
  while (std::getline(stream, field, '\t')) fields.push_back(field);
  return fields;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " CRLIBM_DISAGREEMENTS.tsv\n";
    return 2;
  }

  std::ifstream input(argv[1]);
  if (!input) {
    std::cerr << "Cannot open " << argv[1] << "\n";
    return 2;
  }

  std::cout << "seed\tfunction:mode\tinput0\tinput1\tcrlibm\tgpga"
               "\tmpfr256\tmpfr512\tmpfr1024\tmpfr2048\tverdict\tsource\n";

  std::string line;
  std::getline(input, line);
  std::size_t total = 0;
  std::size_t malformed = 0;
  std::size_t unresolved = 0;
  while (std::getline(input, line)) {
    if (line.empty()) continue;
    const std::vector<std::string> fields = SplitTabs(line);
    if (fields.size() != 10) {
      ++malformed;
      continue;
    }

    const std::string& seed = fields[0];
    const std::string& function = fields[1];
    const std::string& mode = fields[2];
    const std::string& source = fields[9];
    const uint64_t input0 = ParseBits(fields[3]);
    const uint64_t input1 = ParseBits(fields[4]);
    const uint64_t crlibm = ParseBits(fields[5]);
    const uint64_t gpga = ParseBits(fields[6]);
    std::array<uint64_t, kPrecisions.size()> expected{};
    std::string verdict;

    try {
      for (std::size_t i = 0; i < kPrecisions.size(); ++i) {
        expected[i] = Evaluate(function, mode, input0, input1, kPrecisions[i]);
      }
      const bool stable =
          expected[0] == expected[1] && expected[0] == expected[2] &&
          expected[0] == expected[3];
      if (!stable) {
        verdict = "unstable";
      } else if (expected[0] == gpga && expected[0] != crlibm) {
        verdict = "mpfr=gpga";
      } else if (expected[0] == crlibm && expected[0] != gpga) {
        verdict = "mpfr=crlibm";
      } else {
        verdict = "mpfr=neither";
      }
    } catch (const std::exception&) {
      expected.fill(0);
      verdict = "unsupported";
    }

    if (verdict != "mpfr=gpga" && verdict != "mpfr=crlibm") ++unresolved;
    std::cout << seed << "\t" << function << ":" << mode << "\t"
              << Hex(input0) << "\t" << Hex(input1) << "\t" << Hex(crlibm)
              << "\t" << Hex(gpga);
    for (uint64_t value : expected) std::cout << "\t" << Hex(value);
    std::cout << "\t" << verdict << "\t" << source << "\n";
    ++total;
  }

  std::cerr << "MPFR verification: " << total << " disagreement(s), "
            << unresolved << " unresolved, " << malformed << " malformed\n";
  return malformed == 0 ? 0 : 1;
}
