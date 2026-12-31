#include "codegen/kernel_text.hh"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gpga {

namespace {

bool IsWordChar(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

/// "  device uint* a_val = (device uint*)(gpga_state + ...);": name and type.
struct Pointer {
  std::string_view name;
  std::string_view type;
};

bool ReadPointer(std::string_view line, Pointer* out) {
  constexpr std::string_view kStart = "  device ";
  if (line.substr(0, kStart.size()) != kStart) {
    return false;
  }
  const size_t star = line.find("* ", kStart.size());
  const size_t equals = line.find(" = (device ", kStart.size());
  if (star == std::string_view::npos || equals == std::string_view::npos ||
      star > equals ||
      line.find("_state + __gpga_", equals) == std::string_view::npos) {
    return false;
  }
  out->type = line.substr(kStart.size(), star - kStart.size());
  out->name = line.substr(star + 2, equals - star - 2);
  return true;
}

/// Pieces of the text: a function each, and what lies between them.
struct Piece {
  std::string text;
  std::string name;  ///< Of a function with a body; else empty.
  bool is_kernel = false;
};

std::vector<Piece> Split(const std::string& text) {
  std::vector<Piece> pieces;
  size_t from = 0;
  size_t line = 0;
  while (line < text.size()) {
    size_t end = text.find('\n', line);
    end = end == std::string::npos ? text.size() : end + 1;
    const std::string_view here(text.data() + line, end - line);
    const bool kernel = here.rfind("kernel void ", 0) == 0;
    if (kernel || here.rfind("static __attribute__((noinline)) void ", 0) == 0) {
      const size_t open = text.find('(', text.find(" void ", line));
      const size_t brace = text.find_first_of("{;", open);
      if (brace != std::string::npos && text[brace] == '{') {
        size_t close = text.find("\n}\n", brace);
        close = close == std::string::npos ? text.size() : close + 3;
        if (line > from) {
          pieces.push_back({text.substr(from, line - from), "", false});
        }
        Piece piece;
        piece.text = text.substr(line, close - line);
        const size_t name = text.find(" void ", line) + 6;
        piece.name = text.substr(name, open - name);
        piece.is_kernel = kernel;
        pieces.push_back(std::move(piece));
        from = line = close;
        continue;
      }
    }
    line = end;
  }
  if (from < text.size()) {
    pieces.push_back({text.substr(from), "", false});
  }
  return pieces;
}

template <typename Visit>
void ForEachLine(const std::string& text, const Visit& visit) {
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at);
    end = end == std::string::npos ? text.size() : end + 1;
    visit(std::string_view(text.data() + at, end - at));
    at = end;
  }
}

/// What the scheduler keeps for every process, every edge that somebody waits
/// for, or once for an instance. The first names the constant with its number.
struct Table {
  const char* name;
  const char* type;
  const char* count;  ///< Empty: one for an instance.
};
constexpr const char* kProcs = "GPGA_SCHED_PROC_COUNT";
constexpr const char* kEdges = "GPGA_SCHED_EDGE_COUNT";
constexpr Table kTables[] = {
    {"sched_pc", "uint", kProcs},
    {"sched_state", "uint", kProcs},
    {"sched_wait_kind", "uint", kProcs},
    {"sched_wait_edge_kind", "uint", kProcs},
    {"sched_wait_id", "uint", kProcs},
    {"sched_wait_event", "uint", kProcs},
    {"sched_wait_time", "ulong", kProcs},
    {"sched_join_count", "uint", kProcs},
    {"sched_join_tag", "uint", kProcs},
    {"sched_parent", "uint", kProcs},
    {"sched_edge_prev_val", "ulong", kEdges},
    {"sched_edge_prev_xz", "ulong", kEdges},
    {"sched_phase", "uint", ""},
    {"sched_flags", "uint", ""},
    {"sched_error", "uint", ""},
    {"sched_halt_mode", "uint", ""},
    {"sched_time", "ulong", ""},
    {"sched_service_count", "uint", ""},
};

/// Every word with what comes right after it.
template <typename Visit>
void ForEachWord(std::string_view text, const Visit& visit) {
  for (size_t at = 0; at < text.size();) {
    if (!IsWordChar(text[at])) {
      ++at;
      continue;
    }
    size_t end = at;
    while (end < text.size() && IsWordChar(text[end])) {
      ++end;
    }
    visit(at, text.substr(at, end - at));
    at = end;
  }
}

void DropUnusedPointers(std::string* text) {
  std::unordered_set<std::string_view> used;
  size_t pointers = 0;
  ForEachLine(*text, [&](std::string_view line) {
    Pointer pointer;
    if (ReadPointer(line, &pointer)) {
      ++pointers;
      return;
    }
    ForEachWord(line, [&](size_t, std::string_view word) { used.insert(word); });
  });
  if (pointers == 0) {
    return;
  }
  std::string out;
  out.reserve(text->size());
  ForEachLine(*text, [&](std::string_view line) {
    Pointer pointer;
    if (!ReadPointer(line, &pointer) || used.count(pointer.name) > 0) {
      out += line;
    }
  });
  *text = std::move(out);
}

/// "next step: 7; break; } case 7: {": the code runs on instead.
void RunOn(std::string* text) {
  static const std::string kGuard =
      "                  if (sched_state[idx] == GPGA_SCHED_PROC_READY) {\n"
      "                    sched_pc[idx] = ";
  static const std::string kGuardEnd =
      "u;\n"
      "                    sched_state[idx] = GPGA_SCHED_PROC_READY;\n"
      "                  }\n"
      "                  break;\n"
      "                }\n"
      "                case ";
  static const std::string kPlain = "                  sched_pc[idx] = ";
  static const std::string kPlainEnd =
      "u;\n"
      "                  sched_state[idx] = GPGA_SCHED_PROC_READY;\n"
      "                  break;\n"
      "                }\n"
      "                case ";
  std::string out;
  out.reserve(text->size());
  size_t from = 0;
  for (size_t at = 0; at < text->size();) {
    size_t end = text->find('\n', at);
    end = end == std::string::npos ? text->size() : end + 1;
    for (const bool guarded : {true, false}) {
      const std::string& start = guarded ? kGuard : kPlain;
      const std::string& stop = guarded ? kGuardEnd : kPlainEnd;
      if (text->compare(at, start.size(), start) != 0) {
        continue;
      }
      size_t digits = at + start.size();
      while (digits < text->size() &&
             std::isdigit(static_cast<unsigned char>((*text)[digits])) != 0) {
        ++digits;
      }
      const std::string number =
          text->substr(at + start.size(), digits - at - start.size());
      if (number.empty() || text->compare(digits, stop.size(), stop) != 0 ||
          text->compare(digits + stop.size(), number.size() + 1,
                        number + ":") != 0) {
        continue;
      }
      out.append(*text, from, at - from);
      if (guarded) {
        out += "                  if (sched_state[idx] != "
               "GPGA_SCHED_PROC_READY) {\n"
               "                    break;\n"
               "                  }\n";
      }
      out += "                }\n                case ";
      from = digits + stop.size();
      end = from;
      break;
    }
    at = end;
  }
  out.append(*text, from, std::string::npos);
  *text = std::move(out);
}

/// A process that is not at the end of its road goes on without a new call.
void StayInside(std::string* text) {
  static const std::string kStart = "\n              uint pc = sched_pc[idx];\n";
  const size_t start = text->find(kStart);
  const size_t end = text->rfind("\n}\n");
  if (start == std::string::npos || end == std::string::npos ||
      text->find("return;", start) != std::string::npos) {
    return;
  }
  text->insert(end,
               "\n              if (steps == 0u ||\n"
               "                  sched_state[idx] != GPGA_SCHED_PROC_READY) {\n"
               "                break;\n"
               "              }\n"
               "              --steps;\n"
               "              }");
  text->insert(start, "\n              while (true) {");
}

/// The signals that the step kernel and its functions only use as "a[gid]".
class Locals {
 public:
  Locals(std::vector<Piece>* pieces, const std::string& base)
      : pieces_(pieces), base_(base + "_sched_") {}

  void Run() {
    for (size_t i = 0; i < pieces_->size(); ++i) {
      const Piece& piece = (*pieces_)[i];
      if (piece.name.rfind(base_, 0) != 0) {
        continue;
      }
      if (piece.is_kernel) {
        if (piece.name != base_ + "step") {
          return;  // others share the functions and look into main memory
        }
        kernel_ = static_cast<int>(i);
      }
      members_.push_back(i);
    }
    if (kernel_ < 0) {
      return;
    }
    DropUnreadMasks();
    Find();
    if (order_.empty() || !Kernel()) {
      return;
    }
    for (const size_t i : members_) {
      if (static_cast<int>(i) != kernel_) {
        Piece& piece = (*pieces_)[i];
        const size_t open = piece.text.find(piece.name + "(") + piece.name.size();
        piece.text = piece.text.substr(0, open + 1) +
                     "thread GpgaLocals& gpga_l, " +
                     Body(piece.text.substr(open + 1));
      }
    }
    Declare();
  }

 private:
  /// "nbb_a_xz[gid] = 3u;" in many places, and nobody asks for it.
  void DropUnreadMasks() {
    const auto target = [](std::string_view line) -> std::string_view {
      const size_t start = line.find_first_not_of(' ');
      if (start == std::string_view::npos ||
          line.substr(start, 4) != "nbb_") {
        return {};
      }
      const size_t end = line.find("[gid] = ", start);
      return end == std::string_view::npos ||
                     line.find(';') != line.size() - 2
                 ? std::string_view()
                 : line.substr(start, end - start);
    };
    std::unordered_set<std::string> read;
    for (const size_t i : members_) {
      ForEachLine((*pieces_)[i].text, [&](std::string_view line) {
        Pointer pointer;
        if (ReadPointer(line, &pointer)) {
          return;
        }
        const std::string_view name = target(line);
        bool first = !name.empty();
        ForEachWord(line, [&](size_t, std::string_view word) {
          if (first && word == name) {
            first = false;
          } else if (word.rfind("nbb_", 0) == 0) {
            read.emplace(word);
          }
        });
      });
    }
    for (const size_t i : members_) {
      std::string& text = (*pieces_)[i].text;
      std::string out;
      out.reserve(text.size());
      ForEachLine(text, [&](std::string_view line) {
        const std::string_view name = target(line);
        if (name.empty() || read.count(std::string(name)) > 0) {
          out += line;
        }
      });
      text = std::move(out);
    }
  }

  void Find() {
    std::unordered_map<std::string, std::string> types;
    std::unordered_set<std::string> elsewhere;
    std::unordered_set<std::string> used;
    std::vector<std::string> names;
    for (const size_t i : members_) {
      ForEachLine((*pieces_)[i].text, [&](std::string_view line) {
        Pointer pointer;
        if (ReadPointer(line, &pointer)) {
          if (types.emplace(pointer.name, pointer.type).second) {
            names.emplace_back(pointer.name);
          }
          return;
        }
        ForEachWord(line, [&](size_t at, std::string_view word) {
          if (line.substr(at + word.size(), 5) != "[gid]") {
            elsewhere.emplace(word);
          } else {
            used.emplace(word);
          }
        });
      });
    }
    for (const Table& table : kTables) {
      bool present = false;
      bool plain = true;  // always with an index, and [gid] if there is one
      for (const size_t i : members_) {
        ForEachLine((*pieces_)[i].text, [&](std::string_view line) {
          ForEachWord(line, [&](size_t at, std::string_view word) {
            if (word != table.name) {
              return;
            }
            present = true;
            const std::string_view after = line.substr(at + word.size());
            plain = plain && (*table.count == '\0' ? after.rfind("[gid]", 0) == 0
                                                   : after.rfind("[", 0) == 0);
          });
        });
      }
      if (present && plain) {
        tables_.emplace(table.name, &table);
      }
    }
    for (const auto& name : names) {
      if (elsewhere.count(name) == 0 && used.count(name) > 0) {
        order_.push_back(name);
        types_.emplace(name, types[name]);
      }
    }
  }

  /// "a[gid]" as "gpga_l.a", calls with the struct, no pointers for them.
  std::string Body(const std::string& text) const {
    std::string out;
    out.reserve(text.size());
    ForEachLine(text, [&](std::string_view line) {
      Pointer pointer;
      if (ReadPointer(line, &pointer) &&
          types_.count(std::string(pointer.name)) > 0) {
        return;
      }
      size_t from = 0;
      ForEachWord(line, [&](size_t at, std::string_view word) {
        if (at < from) {
          return;  // inside of an index that has been written already
        }
        const auto table = tables_.find(std::string(word));
        if (table != tables_.end()) {
          const size_t open = at + word.size();
          size_t close = open + 1;
          for (int depth = 1; depth > 0 && close < line.size(); ++close) {
            depth += line[close] == '[' ? 1 : line[close] == ']' ? -1 : 0;
          }
          out += line.substr(from, at - from);
          out += "gpga_l.my_";  // the plain names are macros
          out += word;
          if (*table->second->count != '\0') {
            out += "[(";
            out += line.substr(open + 1, close - open - 2);
            out += ") - gid * ";
            out += table->second->count;
            out += "]";
          }
          from = close;
        } else if (line.substr(at + word.size(), 5) == "[gid]" &&
            types_.count(std::string(word)) > 0) {
          out += line.substr(from, at - from);
          out += "gpga_l.";
          out += word;
          from = at + word.size() + 5;
        } else if (word.rfind(base_, 0) == 0 &&
                   line.substr(at + word.size(), 1) == "(") {
          out += line.substr(from, at + word.size() + 1 - from);
          out += "gpga_l, ";
          from = at + word.size() + 1;
        }
      });
      out += line.substr(from);
    });
    return out;
  }

  bool Kernel() {
    std::string& text = (*pieces_)[static_cast<size_t>(kernel_)].text;
    const size_t loop = text.find("\n  while (steps > 0u) {\n");
    const size_t end = text.rfind("\n  if (sched_error[gid] != 0u) {\n");
    if (loop == std::string::npos || end == std::string::npos || end < loop) {
      return false;
    }
    std::string load = "\n  GpgaLocals gpga_l;\n";
    std::string store = "\n";
    for (const auto& name : order_) {
      load += "  gpga_l." + name + " = " + name + "[gid];\n";
      store += "  " + name + "[gid] = gpga_l." + name + ";\n";
    }
    for (const Table& table : kTables) {
      const std::string name = table.name;
      if (tables_.count(name) == 0) {
        continue;
      }
      const std::string count = table.count;
      if (count.empty()) {
        load += "  gpga_l.my_" + name + " = " + name + "[gid];\n";
        store += "  " + name + "[gid] = gpga_l.my_" + name + ";\n";
        continue;
      }
      const std::string each = "  for (uint i = 0u; i < " + count +
                               "; ++i) {\n    ";
      const std::string here = "gpga_l.my_" + name + "[i]";
      const std::string there = name + "[gid * " + count + " + i]";
      load += each + here + " = " + there + ";\n  }\n";
      store += each + there + " = " + here + ";\n  }\n";
    }
    load.pop_back();
    store.pop_back();
    text = text.substr(0, loop) + load +
           Body(text.substr(loop, end - loop)) + store + text.substr(end);
    return true;
  }

  /// The struct, and the declarations before the first function.
  void Declare() {
    std::string structure = "struct GpgaLocals {\n";
    for (const auto& name : order_) {
      structure += "  " + types_.at(name) + " " + name + ";\n";
    }
    for (const Table& table : kTables) {
      if (tables_.count(table.name) > 0) {
        structure += std::string("  ") + table.type + " my_" + table.name;
        if (*table.count != '\0') {
          structure += std::string("[") + table.count + "]";
        }
        structure += ";\n";
      }
    }
    structure += "};\n";
    bool first = true;
    for (auto& piece : *pieces_) {
      if (!piece.name.empty()) {
        continue;
      }
      std::string out;
      ForEachLine(piece.text, [&](std::string_view line) {
        const std::string start =
            "static __attribute__((noinline)) void " + base_;
        if (line.rfind(start, 0) == 0) {
          if (first) {
            out += structure;
            first = false;
          }
          const size_t open = line.find('(', start.size());
          out += line.substr(0, open + 1);
          out += "thread GpgaLocals& gpga_l, ";
          out += line.substr(open + 1);
          return;
        }
        out += line;
      });
      piece.text = std::move(out);
    }
  }

  std::vector<Piece>* pieces_;
  std::string base_;
  int kernel_ = -1;
  std::vector<size_t> members_;
  std::vector<std::string> order_;
  std::unordered_map<std::string, std::string> types_;
  std::unordered_map<std::string, const Table*> tables_;
};

}  // namespace

std::string TightenKernel(const std::string& text, const std::string& base,
                          bool sched_vm) {
  std::vector<Piece> pieces = Split(text);
  for (auto& piece : pieces) {
    if (!piece.is_kernel && !piece.name.empty()) {
      RunOn(&piece.text);
      StayInside(&piece.text);
    }
  }
  if (!sched_vm) {
    Locals(&pieces, base).Run();
  }
  std::string out;
  out.reserve(text.size());
  for (auto& piece : pieces) {
    if (!piece.name.empty()) {
      DropUnusedPointers(&piece.text);
    }
    out += piece.text;
  }
  return out;
}

}  // namespace gpga
