#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "gpga_real.h"

namespace {

uint64_t ParseBits(const std::string& text) {
  return std::stoull(text, nullptr, 0);
}

gpga_double Evaluate(const std::string& function_mode, uint64_t input) {
  const gpga_double x = static_cast<gpga_double>(input);
  if (function_mode == "sinpi:rn") return gpga_sinpi_rn(x);
  if (function_mode == "sinpi:rd") return gpga_sinpi_rd(x);
  if (function_mode == "sinpi:ru") return gpga_sinpi_ru(x);
  if (function_mode == "sinpi:rz") return gpga_sinpi_rz(x);
  if (function_mode == "tanpi:rn") return gpga_tanpi_rn(x);
  if (function_mode == "tanpi:rd") return gpga_tanpi_rd(x);
  if (function_mode == "tanpi:ru") return gpga_tanpi_ru(x);
  if (function_mode == "tanpi:rz") return gpga_tanpi_rz(x);
  throw std::runtime_error("Unknown function/mode: " + function_mode);
}

void PrintBits(std::ostream& stream, uint64_t bits) {
  stream << "0x" << std::hex << bits << std::dec;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " CASES.tsv\n";
    return 2;
  }

  std::ifstream cases(argv[1]);
  if (!cases) {
    std::cerr << "Cannot open case file: " << argv[1] << "\n";
    return 2;
  }

  std::string line;
  std::size_t total = 0;
  std::size_t failed = 0;
  constexpr std::size_t kFailurePrintLimit = 20;

  while (std::getline(cases, line)) {
    if (line.empty() || line[0] == '#') continue;

    std::istringstream fields(line);
    std::string function_mode;
    std::string input_text;
    std::string expected_text;
    if (!std::getline(fields, function_mode, '\t') ||
        !std::getline(fields, input_text, '\t') ||
        !std::getline(fields, expected_text, '\t')) {
      std::cerr << "Malformed case " << (total + 1) << ": " << line << "\n";
      return 2;
    }

    const uint64_t input = ParseBits(input_text);
    const uint64_t expected = ParseBits(expected_text);
    const uint64_t got = static_cast<uint64_t>(Evaluate(function_mode, input));
    ++total;

    if (got != expected) {
      ++failed;
      if (failed <= kFailurePrintLimit) {
        std::cerr << function_mode << " input=";
        PrintBits(std::cerr, input);
        std::cerr << " expected=";
        PrintBits(std::cerr, expected);
        std::cerr << " got=";
        PrintBits(std::cerr, got);
        std::cerr << "\n";
      }
    }
  }

  std::cout << "trigpi regression: " << total << " cases, " << failed
            << " failures\n";
  if (failed > kFailurePrintLimit) {
    std::cerr << "Only the first " << kFailurePrintLimit
              << " failures were printed.\n";
  }
  return failed == 0 ? 0 : 1;
}
