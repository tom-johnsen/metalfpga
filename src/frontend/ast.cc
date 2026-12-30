#include "frontend/ast.hh"

#include <algorithm>
#include <limits>
#include <utility>

namespace gpga {

bool g_expressions_are_sized = false;

namespace {

uint64_t MaskForWidth(int width) {
  if (width <= 0) {
    return 0ull;
  }
  if (width >= 64) {
    return 0xFFFFFFFFFFFFFFFFull;
  }
  return (1ull << width) - 1ull;
}

int MinimalWidth(uint64_t value) {
  if (value == 0) {
    return 1;
  }
  int width = 0;
  while (value > 0) {
    value >>= 1;
    ++width;
  }
  return width;
}

int ValueWidth(const FourStateValue& value) {
  return value.width > 0 ? value.width : 64;
}

bool ExprIsSigned(const Expr& expr) {
  switch (expr.kind) {
    case ExprKind::kIdentifier:
      return false;
    case ExprKind::kNumber:
      return expr.is_signed;
    case ExprKind::kString:
      return false;
    case ExprKind::kUnary:
      if (expr.unary_op == 'S') {
        return true;
      }
      if (expr.unary_op == 'U') {
        return false;
      }
      if (expr.unary_op == 'C') {
        return false;
      }
      if (expr.unary_op == 'K') {
        return expr.is_signed;
      }
      return expr.operand ? ExprIsSigned(*expr.operand) : false;
    case ExprKind::kBinary: {
      bool lhs = expr.lhs ? ExprIsSigned(*expr.lhs) : false;
      bool rhs = expr.rhs ? ExprIsSigned(*expr.rhs) : false;
      return lhs && rhs;
    }
    case ExprKind::kTernary: {
      bool then_signed =
          expr.then_expr ? ExprIsSigned(*expr.then_expr) : false;
      bool else_signed =
          expr.else_expr ? ExprIsSigned(*expr.else_expr) : false;
      return then_signed && else_signed;
    }
    case ExprKind::kSelect:
    case ExprKind::kIndex:
      return expr.base ? ExprIsSigned(*expr.base) : false;
    case ExprKind::kCall:
      return false;
    case ExprKind::kConcat:
      return false;
  }
  return false;
}

int64_t SignedValue(uint64_t bits, int width) {
  if (width <= 0) {
    return 0;
  }
  if (width >= 64) {
    return static_cast<int64_t>(bits);
  }
  uint64_t mask = (1ull << width) - 1ull;
  bits &= mask;
  uint64_t sign = 1ull << (width - 1);
  if ((bits & sign) != 0) {
    uint64_t extended = bits | (~mask);
    return static_cast<int64_t>(extended);
  }
  return static_cast<int64_t>(bits);
}

FourStateValue ResizeValue(const FourStateValue& value, int width) {
  FourStateValue out = value;
  out.width = width;
  uint64_t mask = MaskForWidth(width);
  out.value_bits &= mask;
  out.x_bits &= mask;
  out.z_bits &= mask;
  return out;
}

FourStateValue NormalizeUnknown(const FourStateValue& value, int width) {
  FourStateValue out = ResizeValue(value, width);
  out.x_bits = (out.x_bits | out.z_bits) & MaskForWidth(width);
  out.z_bits = 0;
  return out;
}

FourStateValue MakeKnown(uint64_t value, int width) {
  FourStateValue out;
  out.width = width;
  out.value_bits = value & MaskForWidth(width);
  return out;
}

FourStateValue AllX(int width) {
  FourStateValue out;
  out.width = width;
  out.value_bits = 0;
  out.x_bits = MaskForWidth(width);
  out.z_bits = 0;
  return out;
}

/// 1 as soon as one bit is a known 1, 0 when all are known 0, else x.
FourStateValue Truth(const FourStateValue& value) {
  const uint64_t unknown = value.x_bits | value.z_bits;
  if ((value.value_bits & ~unknown) != 0u) {
    return MakeKnown(1, 1);
  }
  return unknown != 0u ? AllX(1) : MakeKnown(0, 1);
}

/// Two known bits that differ settle a comparison.
bool KnownToDiffer(const FourStateValue& a, const FourStateValue& b) {
  return ((a.value_bits ^ b.value_bits) &
          ~(a.x_bits | a.z_bits | b.x_bits | b.z_bits)) != 0u;
}

FourStateValue MergeUnknown(const FourStateValue& a, const FourStateValue& b) {
  int width = std::max(ValueWidth(a), ValueWidth(b));
  FourStateValue left = NormalizeUnknown(a, width);
  FourStateValue right = NormalizeUnknown(b, width);
  uint64_t mask = MaskForWidth(width);
  const uint64_t both_z = a.z_bits & b.z_bits & mask;
  uint64_t left_known = (~left.x_bits) & mask;
  uint64_t right_known = (~right.x_bits) & mask;
  uint64_t same = ~(left.value_bits ^ right.value_bits) & left_known &
                  right_known & mask;
  FourStateValue out;
  out.width = width;
  out.value_bits = left.value_bits & same;
  out.x_bits = mask & ~same & ~both_z;
  out.z_bits = both_z;
  return out;
}

}  // namespace

std::unique_ptr<Expr> CloneExpr(const Expr& expr) {
  auto out = std::make_unique<Expr>();
  out->kind = expr.kind;
  out->ident = expr.ident;
  out->string_value = expr.string_value;
  out->number = expr.number;
  out->value_bits = expr.value_bits;
  out->x_bits = expr.x_bits;
  out->z_bits = expr.z_bits;
  out->number_width = expr.number_width;
  out->has_width = expr.has_width;
  out->has_base = expr.has_base;
  out->base_char = expr.base_char;
  out->is_signed = expr.is_signed;
  out->is_real_literal = expr.is_real_literal;
  out->is_unsized = expr.is_unsized;
  out->op = expr.op;
  out->unary_op = expr.unary_op;
  out->msb = expr.msb;
  out->lsb = expr.lsb;
  out->has_range = expr.has_range;
  out->indexed_range = expr.indexed_range;
  out->indexed_desc = expr.indexed_desc;
  out->indexed_width = expr.indexed_width;
  out->repeat = expr.repeat;
  if (expr.operand) {
    out->operand = CloneExpr(*expr.operand);
  }
  if (expr.lhs) {
    out->lhs = CloneExpr(*expr.lhs);
  }
  if (expr.rhs) {
    out->rhs = CloneExpr(*expr.rhs);
  }
  if (expr.condition) {
    out->condition = CloneExpr(*expr.condition);
  }
  if (expr.then_expr) {
    out->then_expr = CloneExpr(*expr.then_expr);
  }
  if (expr.else_expr) {
    out->else_expr = CloneExpr(*expr.else_expr);
  }
  if (expr.base) {
    out->base = CloneExpr(*expr.base);
  }
  if (expr.index) {
    out->index = CloneExpr(*expr.index);
  }
  if (expr.msb_expr) {
    out->msb_expr = CloneExpr(*expr.msb_expr);
  }
  if (expr.lsb_expr) {
    out->lsb_expr = CloneExpr(*expr.lsb_expr);
  }
  if (expr.repeat_expr) {
    out->repeat_expr = CloneExpr(*expr.repeat_expr);
  }
  for (const auto& element : expr.elements) {
    out->elements.push_back(CloneExpr(*element));
  }
  for (const auto& arg : expr.call_args) {
    out->call_args.push_back(CloneExpr(*arg));
  }
  return out;
}

bool EvalConstExpr4State(const Expr& expr,
                         const std::unordered_map<std::string, int64_t>& params,
                         FourStateValue* out_value, std::string* error) {
  if (!out_value) {
    return false;
  }
  switch (expr.kind) {
    case ExprKind::kNumber: {
      int width = expr.has_width && expr.number_width > 0
                      ? expr.number_width
                      : std::max(32, std::max({MinimalWidth(expr.value_bits),
                                               MinimalWidth(expr.x_bits),
                                               MinimalWidth(expr.z_bits)}));
      FourStateValue out;
      out.width = width;
      out.value_bits = expr.value_bits;
      out.x_bits = expr.x_bits;
      out.z_bits = expr.z_bits;
      *out_value = ResizeValue(out, width);
      return true;
    }
    case ExprKind::kString: {
      if (expr.string_value.size() > 8u) {
        if (error) {
          *error = "text of more than 8 characters in a constant expression";
        }
        return false;
      }
      uint64_t bits = 0;
      for (const char c : expr.string_value) {
        bits = (bits << 8u) | static_cast<unsigned char>(c);
      }
      *out_value = MakeKnown(
          bits, std::max(8, static_cast<int>(expr.string_value.size() * 8u)));
      return true;
    }
    case ExprKind::kIdentifier: {
      auto it = params.find(expr.ident);
      if (it == params.end()) {
        if (error) {
          *error = "unknown parameter '" + expr.ident + "'";
        }
        return false;
      }
      int width = std::max(32, MinimalWidth(static_cast<uint64_t>(it->second)));
      *out_value = MakeKnown(static_cast<uint64_t>(it->second), width);
      return true;
    }
    case ExprKind::kUnary: {
      FourStateValue value;
      if (!EvalConstExpr4State(*expr.operand, params, &value, error)) {
        return false;
      }
      int width = ValueWidth(value);
      bool signed_operand = expr.operand ? ExprIsSigned(*expr.operand) : false;
      if (!g_expressions_are_sized &&
          (expr.unary_op == '+' || expr.unary_op == '-')) {
        width = std::max(width, 32);
      }
      if (expr.unary_op == 'K') {
        width = expr.number_width;
      }
      auto extend_value = [&](const FourStateValue& in_value, int src_width,
                              int dst_width, bool signed_op) -> FourStateValue {
        FourStateValue out = in_value;
        out.width = dst_width;
        if (dst_width <= src_width || src_width <= 0) {
          uint64_t mask = MaskForWidth(dst_width);
          out.value_bits &= mask;
          out.x_bits &= mask;
          out.z_bits &= mask;
          return out;
        }
        uint64_t src_mask = MaskForWidth(src_width);
        uint64_t dst_mask = MaskForWidth(dst_width);
        uint64_t val = in_value.value_bits & src_mask;
        uint64_t x_bits = in_value.x_bits & src_mask;
        uint64_t z_bits = in_value.z_bits & src_mask;
        if (signed_op && src_width > 0) {
          uint64_t sign_bit = 1ull << (src_width - 1);
          uint64_t ext_mask = dst_mask & ~src_mask;
          bool sign_unknown = ((x_bits | z_bits) & sign_bit) != 0;
          if (sign_unknown) {
            x_bits |= ext_mask;
          } else if ((val & sign_bit) != 0) {
            val |= ext_mask;
          }
        }
        out.value_bits = val & dst_mask;
        out.x_bits = x_bits & dst_mask;
        out.z_bits = z_bits & dst_mask;
        return out;
      };
      FourStateValue extended =
          extend_value(value, ValueWidth(value), width, signed_operand);
      FourStateValue normalized = NormalizeUnknown(extended, width);
      switch (expr.unary_op) {
        case '+':
          if (normalized.HasXorZ()) {
            *out_value = AllX(width);
          } else {
            *out_value = NormalizeUnknown(value, width);
          }
          return true;
        case '-':
          if (normalized.HasXorZ()) {
            *out_value = AllX(width);
          } else {
            *out_value = MakeKnown(~normalized.value_bits + 1ull, width);
          }
          return true;
        case '~':
          {
            FourStateValue out;
            out.width = width;
            out.value_bits = ~normalized.value_bits;
            out.x_bits = normalized.x_bits;
            out.z_bits = 0;
            *out_value = ResizeValue(out, width);
          }
          return true;
        case '!': {
          const FourStateValue truth = Truth(normalized);
          *out_value = truth.HasXorZ() ? truth : MakeKnown(truth.value_bits ^ 1u, 1);
          return true;
        }
        case 'S':
          *out_value = ResizeValue(value, width);
          return true;
        case 'U':
        case 'K':
          *out_value = expr.unary_op == 'K' ? normalized
                                            : NormalizeUnknown(value, width);
          return true;
        case 'C': {
          if (normalized.HasXorZ()) {
            *out_value = AllX(32);
            return true;
          }
          uint64_t input = normalized.value_bits;
          uint64_t power = 1ull;
          uint64_t result = 0;
          while (power < input) {
            power <<= 1;
            ++result;
          }
          *out_value = MakeKnown(result, 32);
          return true;
        }
        case 'B': {
          if (normalized.HasXorZ()) {
            *out_value = MakeKnown(0, 1);
            return true;
          }
          *out_value = MakeKnown(normalized.value_bits != 0 ? 1u : 0u, 1);
          return true;
        }
        case '&':
          {
            uint64_t mask = MaskForWidth(width);
            uint64_t unknown = normalized.x_bits & mask;
            uint64_t known0 = (~normalized.value_bits) & ~unknown & mask;
            uint64_t known1 = normalized.value_bits & ~unknown & mask;
            if (known0 != 0) {
              *out_value = MakeKnown(0, 1);
              return true;
            }
            if (known1 == mask) {
              *out_value = MakeKnown(1, 1);
              return true;
            }
            *out_value = AllX(1);
          }
          return true;
        case '|':
          {
            uint64_t mask = MaskForWidth(width);
            uint64_t unknown = normalized.x_bits & mask;
            uint64_t known0 = (~normalized.value_bits) & ~unknown & mask;
            uint64_t known1 = normalized.value_bits & ~unknown & mask;
            if (known1 != 0) {
              *out_value = MakeKnown(1, 1);
              return true;
            }
            if (known0 == mask) {
              *out_value = MakeKnown(0, 1);
              return true;
            }
            *out_value = AllX(1);
          }
          return true;
        case '^':
          {
            uint64_t mask = MaskForWidth(width);
            if ((normalized.x_bits & mask) != 0) {
              *out_value = AllX(1);
              return true;
            }
            uint64_t bits = normalized.value_bits & mask;
            int parity = 0;
            while (bits != 0) {
              parity ^= static_cast<int>(bits & 1ull);
              bits >>= 1;
            }
            *out_value = MakeKnown(static_cast<uint64_t>(parity), 1);
          }
          return true;
        default:
          if (error) {
            *error = "unsupported unary operator in constant expression";
          }
          return false;
      }
    }
    case ExprKind::kBinary: {
      if (expr.lhs->kind == ExprKind::kString &&
          expr.rhs->kind == ExprKind::kString &&
          (expr.op == 'E' || expr.op == 'N' || expr.op == 'C' ||
           expr.op == 'W')) {
        const bool same = expr.lhs->string_value == expr.rhs->string_value;
        *out_value =
            MakeKnown(same == (expr.op == 'E' || expr.op == 'C') ? 1 : 0, 1);
        return true;
      }
      FourStateValue lhs;
      FourStateValue rhs;
      if (!EvalConstExpr4State(*expr.lhs, params, &lhs, error) ||
          !EvalConstExpr4State(*expr.rhs, params, &rhs, error)) {
        return false;
      }
      int lhs_width = ValueWidth(lhs);
      int rhs_width = ValueWidth(rhs);
      int width = std::max(lhs_width, rhs_width);
      auto clamp_width = [](int value) { return std::min(value, 64); };
      switch (expr.op) {
        case '+':
        case '-':
          width = clamp_width(std::max(lhs_width, rhs_width));
          break;
        case '*':
          width = clamp_width(g_expressions_are_sized
                                  ? std::max(lhs_width, rhs_width)
                                  : lhs_width + rhs_width);
          break;
        case 'p':
          width = clamp_width(lhs_width);
          break;
        case '/':
        case '%':
          width = clamp_width(std::max(lhs_width, rhs_width));
          break;
        case 'l':
        case 'r':
        case 'R':
          width = clamp_width(lhs_width);
          break;
        default:
          width = clamp_width(width);
          break;
      }
      bool signed_cmp = ExprIsSigned(*expr.lhs) && ExprIsSigned(*expr.rhs);
      auto extend_value = [&](const FourStateValue& in_value, int src_width,
                              int dst_width, bool signed_op) -> FourStateValue {
        FourStateValue out = in_value;
        out.width = dst_width;
        if (dst_width <= src_width || src_width <= 0) {
          uint64_t mask = MaskForWidth(dst_width);
          out.value_bits &= mask;
          out.x_bits &= mask;
          out.z_bits &= mask;
          return out;
        }
        uint64_t src_mask = MaskForWidth(src_width);
        uint64_t dst_mask = MaskForWidth(dst_width);
        uint64_t val = in_value.value_bits & src_mask;
        uint64_t x_bits = in_value.x_bits & src_mask;
        uint64_t z_bits = in_value.z_bits & src_mask;
        if (signed_op && src_width > 0) {
          uint64_t sign_bit = 1ull << (src_width - 1);
          uint64_t ext_mask = dst_mask & ~src_mask;
          bool sign_unknown = ((x_bits | z_bits) & sign_bit) != 0;
          if (sign_unknown) {
            x_bits |= ext_mask;
          } else if ((val & sign_bit) != 0) {
            val |= ext_mask;
          }
        }
        out.value_bits = val & dst_mask;
        out.x_bits = x_bits & dst_mask;
        out.z_bits = z_bits & dst_mask;
        return out;
      };
      FourStateValue left =
          NormalizeUnknown(extend_value(lhs, lhs_width, width, signed_cmp),
                           width);
      // The amount of a shift keeps its own width.
      const bool is_shift = expr.op == 'l' || expr.op == 'r' || expr.op == 'R';
      FourStateValue right =
          is_shift ? NormalizeUnknown(rhs, rhs_width)
                   : NormalizeUnknown(
                         extend_value(rhs, rhs_width, width, signed_cmp), width);
      uint64_t mask = MaskForWidth(width);
      switch (expr.op) {
        case '+':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(width);
          } else {
            if (signed_cmp) {
              int64_t lv = SignedValue(left.value_bits, width);
              int64_t rv = SignedValue(right.value_bits, width);
              *out_value = MakeKnown(static_cast<uint64_t>(lv + rv), width);
            } else {
              *out_value = MakeKnown(left.value_bits + right.value_bits, width);
            }
          }
          return true;
        case '-':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(width);
          } else {
            if (signed_cmp) {
              int64_t lv = SignedValue(left.value_bits, width);
              int64_t rv = SignedValue(right.value_bits, width);
              *out_value = MakeKnown(static_cast<uint64_t>(lv - rv), width);
            } else {
              *out_value = MakeKnown(left.value_bits - right.value_bits, width);
            }
          }
          return true;
        case '*':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(width);
          } else {
            if (signed_cmp) {
              int64_t lv = SignedValue(left.value_bits, width);
              int64_t rv = SignedValue(right.value_bits, width);
              *out_value = MakeKnown(static_cast<uint64_t>(lv * rv), width);
            } else {
              *out_value = MakeKnown(left.value_bits * right.value_bits, width);
            }
          }
          return true;
        case 'p':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(width);
          } else {
            uint64_t base = left.value_bits & mask;
            uint64_t exp = right.value_bits & mask;
            if (signed_cmp) {
              int64_t signed_exp = SignedValue(exp, width);
              if (signed_exp < 0) {
                const int64_t signed_base = SignedValue(base, width);
                if (signed_base == 0) {
                  *out_value = AllX(width);
                } else if (signed_base == 1 ||
                           (signed_base == -1 && (signed_exp & 1) == 0)) {
                  *out_value = MakeKnown(1, width);
                } else {
                  *out_value = MakeKnown(signed_base == -1 ? mask : 0, width);
                }
                return true;
              }
              exp = static_cast<uint64_t>(signed_exp);
            }
            uint64_t result = 1ull;
            while (exp != 0) {
              if (exp & 1ull) {
                result = (result * base) & mask;
              }
              base = (base * base) & mask;
              exp >>= 1ull;
            }
            *out_value = MakeKnown(result, width);
          }
          return true;
        case '/':
          if (left.HasXorZ() || right.HasXorZ() ||
              right.value_bits == 0) {
            *out_value = AllX(width);
          } else {
            if (signed_cmp) {
              int64_t lv = SignedValue(left.value_bits, width);
              int64_t rv = SignedValue(right.value_bits, width);
              if (rv == 0) {
                *out_value = AllX(width);
              } else {
                *out_value = MakeKnown(static_cast<uint64_t>(lv / rv), width);
              }
            } else {
              *out_value = MakeKnown(left.value_bits / right.value_bits, width);
            }
          }
          return true;
        case '%':
          if (left.HasXorZ() || right.HasXorZ() ||
              right.value_bits == 0) {
            *out_value = AllX(width);
          } else {
            if (signed_cmp) {
              int64_t lv = SignedValue(left.value_bits, width);
              int64_t rv = SignedValue(right.value_bits, width);
              if (rv == 0) {
                *out_value = AllX(width);
              } else {
                *out_value = MakeKnown(static_cast<uint64_t>(lv % rv), width);
              }
            } else {
              *out_value = MakeKnown(left.value_bits % right.value_bits, width);
            }
          }
          return true;
        case '&':
          {
            uint64_t a_unknown = left.x_bits;
            uint64_t b_unknown = right.x_bits;
            uint64_t a0 = (~left.value_bits) & ~a_unknown & mask;
            uint64_t b0 = (~right.value_bits) & ~b_unknown & mask;
            uint64_t a1 = left.value_bits & ~a_unknown & mask;
            uint64_t b1 = right.value_bits & ~b_unknown & mask;
            uint64_t known0 = a0 | b0;
            uint64_t known1 = a1 & b1;
            uint64_t unknown = mask & ~(known0 | known1);
            FourStateValue out;
            out.width = width;
            out.value_bits = known1;
            out.x_bits = unknown;
            out.z_bits = 0;
            *out_value = out;
          }
          return true;
        case '|':
          {
            uint64_t a_unknown = left.x_bits;
            uint64_t b_unknown = right.x_bits;
            uint64_t a0 = (~left.value_bits) & ~a_unknown & mask;
            uint64_t b0 = (~right.value_bits) & ~b_unknown & mask;
            uint64_t a1 = left.value_bits & ~a_unknown & mask;
            uint64_t b1 = right.value_bits & ~b_unknown & mask;
            uint64_t known1 = a1 | b1;
            uint64_t known0 = a0 & b0;
            uint64_t unknown = mask & ~(known0 | known1);
            FourStateValue out;
            out.width = width;
            out.value_bits = known1;
            out.x_bits = unknown;
            out.z_bits = 0;
            *out_value = out;
          }
          return true;
        case '^':
          {
            uint64_t unknown = (left.x_bits | right.x_bits) & mask;
            FourStateValue out;
            out.width = width;
            out.value_bits = (left.value_bits ^ right.value_bits) & ~unknown &
                             mask;
            out.x_bits = unknown;
            out.z_bits = 0;
            *out_value = out;
          }
          return true;
        case 'A': {
          const FourStateValue one = Truth(left);
          const FourStateValue two = Truth(right);
          auto settles = [](const FourStateValue& value) {
            return !value.HasXorZ() && value.value_bits == 0u;
          };
          if (settles(one) || settles(two)) {
            *out_value = MakeKnown(0, 1);
          } else {
            *out_value = one.HasXorZ() || two.HasXorZ() ? AllX(1)
                                                        : MakeKnown(1, 1);
          }
          return true;
        }
        case 'O': {
          const FourStateValue one = Truth(left);
          const FourStateValue two = Truth(right);
          auto settles = [](const FourStateValue& value) {
            return !value.HasXorZ() && value.value_bits == 1u;
          };
          if (settles(one) || settles(two)) {
            *out_value = MakeKnown(1, 1);
          } else {
            *out_value = one.HasXorZ() || two.HasXorZ() ? AllX(1)
                                                        : MakeKnown(0, 1);
          }
          return true;
        }
        case 'E':
          if (KnownToDiffer(left, right)) {
            *out_value = MakeKnown(0, 1);
          } else if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(1);
          } else {
            *out_value =
                MakeKnown(left.value_bits == right.value_bits ? 1 : 0, 1);
          }
          return true;
        case 'N':
          if (KnownToDiffer(left, right)) {
            *out_value = MakeKnown(1, 1);
          } else if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(1);
          } else {
            *out_value =
                MakeKnown(left.value_bits != right.value_bits ? 1 : 0, 1);
          }
          return true;
        case 'C':
        case 'c': {
          FourStateValue left_raw = ResizeValue(lhs, width);
          FourStateValue right_raw = ResizeValue(rhs, width);
          uint64_t val_diff =
              (left_raw.value_bits ^ right_raw.value_bits) & mask &
              ~(left_raw.x_bits | left_raw.z_bits);
          uint64_t x_diff = (left_raw.x_bits ^ right_raw.x_bits) & mask;
          uint64_t z_diff = (left_raw.z_bits ^ right_raw.z_bits) & mask;
          bool equal = (val_diff | x_diff | z_diff) == 0;
          *out_value = MakeKnown((expr.op == 'c') ? !equal : equal, 1);
          return true;
        }
        case 'W':
        case 'w': {
          FourStateValue left_raw = ResizeValue(lhs, width);
          FourStateValue right_raw = ResizeValue(rhs, width);
          uint64_t ignore = (right_raw.x_bits | right_raw.z_bits) & mask;
          uint64_t cared = (~ignore) & mask;
          if ((left_raw.x_bits | left_raw.z_bits) & cared) {
            *out_value = MakeKnown(expr.op == 'w' ? 1 : 0, 1);
            return true;
          }
          bool equal =
              (((left_raw.value_bits ^ right_raw.value_bits) & cared) == 0);
          *out_value = MakeKnown((expr.op == 'w') ? !equal : equal, 1);
          return true;
        }
        case '<':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(1);
          } else {
            bool result = signed_cmp
                              ? (SignedValue(left.value_bits, width) <
                                 SignedValue(right.value_bits, width))
                              : (left.value_bits < right.value_bits);
            *out_value = MakeKnown(result ? 1 : 0, 1);
          }
          return true;
        case '>':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(1);
          } else {
            bool result = signed_cmp
                              ? (SignedValue(left.value_bits, width) >
                                 SignedValue(right.value_bits, width))
                              : (left.value_bits > right.value_bits);
            *out_value = MakeKnown(result ? 1 : 0, 1);
          }
          return true;
        case 'L':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(1);
          } else {
            bool result = signed_cmp
                              ? (SignedValue(left.value_bits, width) <=
                                 SignedValue(right.value_bits, width))
                              : (left.value_bits <= right.value_bits);
            *out_value = MakeKnown(result ? 1 : 0, 1);
          }
          return true;
        case 'G':
          if (left.HasXorZ() || right.HasXorZ()) {
            *out_value = AllX(1);
          } else {
            bool result = signed_cmp
                              ? (SignedValue(left.value_bits, width) >=
                                 SignedValue(right.value_bits, width))
                              : (left.value_bits >= right.value_bits);
            *out_value = MakeKnown(result ? 1 : 0, 1);
          }
          return true;
        case 'l':
          if (right.HasXorZ()) {
            *out_value = AllX(width);
            return true;
          }
          {
            uint64_t shift = right.value_bits;
            if (shift >= static_cast<uint64_t>(width)) {
              *out_value = MakeKnown(0, width);
              return true;
            }
            FourStateValue out;
            out.width = width;
            out.value_bits = (left.value_bits << shift) & mask;
            out.z_bits = ((lhs.z_bits & mask) << shift) & mask;
            out.x_bits = (left.x_bits << shift) & mask & ~out.z_bits;
            *out_value = out;
          }
          return true;
        case 'r':
          if (right.HasXorZ()) {
            *out_value = AllX(width);
            return true;
          }
          {
            uint64_t shift = right.value_bits;
            if (shift >= static_cast<uint64_t>(width)) {
              *out_value = MakeKnown(0, width);
              return true;
            }
            FourStateValue out;
            out.width = width;
            out.value_bits = (left.value_bits >> shift) & mask;
            out.z_bits = ((lhs.z_bits & mask) >> shift) & mask;
            out.x_bits = (left.x_bits >> shift) & mask & ~out.z_bits;
            *out_value = out;
          }
          return true;
        case 'R':
          if (right.HasXorZ()) {
            *out_value = AllX(width);
            return true;
          }
          {
            uint64_t shift = right.value_bits;
            if (shift >= static_cast<uint64_t>(width)) {
              if (!ExprIsSigned(*expr.lhs)) {
                *out_value = MakeKnown(0, width);
                return true;
              }
              shift = static_cast<uint64_t>(width) - 1u;  // the sign is left
            }
            FourStateValue out;
            out.width = width;
            if (ExprIsSigned(*expr.lhs)) {
              int64_t lv = SignedValue(left.value_bits, width);
              out.value_bits =
                  static_cast<uint64_t>(lv >> static_cast<int64_t>(shift)) &
                  mask;
            } else {
              out.value_bits = (left.value_bits >> shift) & mask;
            }
            out.x_bits = (left.x_bits >> shift) & mask & ~out.z_bits;
            out.z_bits = 0;
            *out_value = out;
          }
          return true;
        default:
          if (error) {
            *error = "unsupported operator in constant expression";
          }
          return false;
      }
    }
    case ExprKind::kTernary: {
      FourStateValue cond;
      if (!EvalConstExpr4State(*expr.condition, params, &cond, error)) {
        return false;
      }
      cond = Truth(cond);
      if (cond.HasXorZ()) {
        FourStateValue then_value;
        FourStateValue else_value;
        if (!EvalConstExpr4State(*expr.then_expr, params, &then_value,
                                 error) ||
            !EvalConstExpr4State(*expr.else_expr, params, &else_value,
                                 error)) {
          return false;
        }
        *out_value = MergeUnknown(then_value, else_value);
        return true;
      }
      if (cond.value_bits != 0) {
        return EvalConstExpr4State(*expr.then_expr, params, out_value, error);
      }
      return EvalConstExpr4State(*expr.else_expr, params, out_value, error);
    }
    case ExprKind::kSelect: {
      if (!expr.base) {
        if (error) {
          *error = "missing base expression in select";
        }
        return false;
      }
      FourStateValue base;
      if (!EvalConstExpr4State(*expr.base, params, &base, error)) {
        return false;
      }
      int base_width = ValueWidth(base);
      if (base_width <= 0) {
        if (error) {
          *error = "invalid base width in constant select";
        }
        return false;
      }
      if (expr.indexed_range && expr.indexed_width > 0 && expr.lsb_expr) {
        FourStateValue index_value;
        if (!EvalConstExpr4State(*expr.lsb_expr, params, &index_value, error)) {
          return false;
        }
        if (index_value.HasXorZ()) {
          if (error) {
            *error = "indexed part select requires a known index";
          }
          return false;
        }
        int index_width = ValueWidth(index_value);
        int64_t shift = ExprIsSigned(*expr.lsb_expr)
                            ? SignedValue(index_value.value_bits, index_width)
                            : static_cast<int64_t>(index_value.value_bits);
        if (shift < 0) {
          if (error) {
            *error = "indexed part select index must be >= 0";
          }
          return false;
        }
        int width = expr.indexed_width;
        if (width <= 0) {
          if (error) {
            *error = "indexed part select width must be > 0";
          }
          return false;
        }
        if (width > 64) {
          if (error) {
            *error = "indexed part select width exceeds 64 bits";
          }
          return false;
        }
        if (shift >= base_width || shift >= 64) {
          *out_value = MakeKnown(0, width);
          return true;
        }
        uint64_t mask = MaskForWidth(width);
        FourStateValue out;
        out.width = width;
        out.value_bits = (base.value_bits >> shift) & mask;
        out.x_bits = (base.x_bits >> shift) & mask;
        out.z_bits = (base.z_bits >> shift) & mask;
        *out_value = out;
        return true;
      }
      int lo = std::min(expr.msb, expr.lsb);
      int hi = std::max(expr.msb, expr.lsb);
      int width = hi - lo + 1;
      if (width <= 0) {
        if (error) {
          *error = "part select width must be > 0";
        }
        return false;
      }
      if (width > 64) {
        if (error) {
          *error = "part select width exceeds 64 bits";
        }
        return false;
      }
      if (lo < 0) {
        if (error) {
          *error = "part select index must be >= 0";
        }
        return false;
      }
      if (lo >= base_width || lo >= 64) {
        *out_value = MakeKnown(0, width);
        return true;
      }
      uint64_t mask = MaskForWidth(width);
      FourStateValue out;
      out.width = width;
      out.value_bits = (base.value_bits >> lo) & mask;
      out.x_bits = (base.x_bits >> lo) & mask;
      out.z_bits = (base.z_bits >> lo) & mask;
      *out_value = out;
      return true;
    }
    case ExprKind::kIndex: {
      if (!expr.base || !expr.index) {
        if (error) {
          *error = "missing base expression in index";
        }
        return false;
      }
      FourStateValue base;
      FourStateValue index_value;
      if (!EvalConstExpr4State(*expr.base, params, &base, error) ||
          !EvalConstExpr4State(*expr.index, params, &index_value, error)) {
        return false;
      }
      if (index_value.HasXorZ()) {
        if (error) {
          *error = "index requires a known value";
        }
        return false;
      }
      int index_width = ValueWidth(index_value);
      int64_t index = ExprIsSigned(*expr.index)
                          ? SignedValue(index_value.value_bits, index_width)
                          : static_cast<int64_t>(index_value.value_bits);
      if (index < 0) {
        if (error) {
          *error = "index must be >= 0";
        }
        return false;
      }
      int base_width = ValueWidth(base);
      if (base_width <= 0) {
        if (error) {
          *error = "invalid base width in constant index";
        }
        return false;
      }
      if (index >= base_width || index >= 64) {
        *out_value = MakeKnown(0, 1);
        return true;
      }
      FourStateValue out;
      out.width = 1;
      out.value_bits = (base.value_bits >> index) & 1ull;
      out.x_bits = (base.x_bits >> index) & 1ull;
      out.z_bits = (base.z_bits >> index) & 1ull;
      *out_value = out;
      return true;
    }
    case ExprKind::kConcat:
      {
        int64_t repeat = expr.repeat;
        if (expr.repeat_expr) {
          FourStateValue repeat_value;
          if (!EvalConstExpr4State(*expr.repeat_expr, params, &repeat_value,
                                   error)) {
            return false;
          }
          if (repeat_value.HasXorZ()) {
            if (error) {
              *error = "repeat count not allowed to be x/z in constant expression";
            }
            return false;
          }
          repeat = SignedValue(repeat_value.value_bits,
                               ValueWidth(repeat_value));
        }
        if (repeat < 0) {
          if (error) {
            *error = "repeat count must be >= 0 in constant expression";
          }
          return false;
        }
        FourStateValue out;
        out.width = 0;
        out.value_bits = 0;
        out.x_bits = 0;
        out.z_bits = 0;
        auto append = [&](const FourStateValue& part) {
          int part_width = ValueWidth(part);
          if (part_width <= 0) {
            return;
          }
          if (part_width > 64) {
            part_width = 64;
          }
          if (out.width >= 64) {
            out.width = 64;
            return;
          }
          uint64_t part_mask = MaskForWidth(part_width);
          uint64_t part_val = part.value_bits & part_mask;
          uint64_t part_x = part.x_bits & part_mask;
          uint64_t part_z = part.z_bits & part_mask;
          if (out.width + part_width <= 64) {
            out.value_bits = (out.value_bits << part_width) | part_val;
            out.x_bits = (out.x_bits << part_width) | part_x;
            out.z_bits = (out.z_bits << part_width) | part_z;
            out.width += part_width;
            return;
          }
          int keep = 64 - out.width;
          if (keep <= 0) {
            out.width = 64;
            return;
          }
          uint64_t keep_mask = MaskForWidth(keep);
          out.value_bits = (out.value_bits << keep) | (part_val & keep_mask);
          out.x_bits = (out.x_bits << keep) | (part_x & keep_mask);
          out.z_bits = (out.z_bits << keep) | (part_z & keep_mask);
          out.width = 64;
        };
        for (int64_t r = 0; r < repeat; ++r) {
          for (const auto& element : expr.elements) {
            if (!element) {
              continue;
            }
            FourStateValue element_value;
            if (!EvalConstExpr4State(*element, params, &element_value, error)) {
              return false;
            }
            append(element_value);
          }
        }
        if (out.width == 0) {
          out.width = 1;
        }
        *out_value = out;
        return true;
      }
    case ExprKind::kCall:
      if (error) {
        *error = "function call not allowed in constant expression";
      }
      return false;
  }
  if (error) {
    *error = "unsupported constant expression";
  }
  return false;
}

bool EvalConstExpr(const Expr& expr,
                   const std::unordered_map<std::string, int64_t>& params,
                   int64_t* out_value, std::string* error) {
  FourStateValue value;
  if (!EvalConstExpr4State(expr, params, &value, error)) {
    return false;
  }
  if (value.HasXorZ()) {
    uint64_t unknown = value.x_bits | value.z_bits;
    value.value_bits &= ~unknown;
    value.x_bits = 0;
    value.z_bits = 0;
  }
  if (out_value) {
    int width = ValueWidth(value);
    if (ExprIsSigned(expr)) {
      *out_value = SignedValue(value.value_bits, width);
    } else {
      *out_value = static_cast<int64_t>(value.value_bits);
    }
  }
  return true;
}

bool IsSignedElement(const Expr& expr, const Module& module) {
  if (expr.kind != ExprKind::kIndex || !expr.base ||
      expr.base->kind != ExprKind::kIdentifier) {
    return false;
  }
  for (const auto& net : module.nets) {
    if (net.name == expr.base->ident) {
      return net.is_signed && net.array_size > 0;
    }
  }
  return false;
}

}  // namespace gpga
