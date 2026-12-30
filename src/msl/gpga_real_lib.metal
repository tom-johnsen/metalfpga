#define gpga_bits_to_real gpga_real_impl_bits_to_real
#define gpga_real_to_bits gpga_real_impl_real_to_bits
#define gpga_double_from_u64 gpga_real_impl_double_from_u64
#define gpga_double_from_s64 gpga_real_impl_double_from_s64
#define gpga_double_from_u32 gpga_real_impl_double_from_u32
#define gpga_double_from_s32 gpga_real_impl_double_from_s32
#define gpga_double_to_s64 gpga_real_impl_double_to_s64
#define gpga_double_neg gpga_real_impl_double_neg
#define gpga_double_add gpga_real_impl_double_add
#define gpga_double_sub gpga_real_impl_double_sub
#define gpga_double_mul gpga_real_impl_double_mul
#define gpga_double_div gpga_real_impl_double_div
#define gpga_double_pow gpga_real_impl_double_pow
#define gpga_double_log10 gpga_real_impl_double_log10
#define gpga_double_ln gpga_real_impl_double_ln
#define gpga_double_exp_real gpga_real_impl_double_exp_real
#define gpga_double_sqrt gpga_real_impl_double_sqrt
#define gpga_double_floor gpga_real_impl_double_floor
#define gpga_double_ceil gpga_real_impl_double_ceil
#define gpga_double_sin gpga_real_impl_double_sin
#define gpga_double_cos gpga_real_impl_double_cos
#define gpga_double_tan gpga_real_impl_double_tan
#define gpga_double_asin gpga_real_impl_double_asin
#define gpga_double_acos gpga_real_impl_double_acos
#define gpga_double_atan gpga_real_impl_double_atan
#define gpga_double_sinh gpga_real_impl_double_sinh
#define gpga_double_cosh gpga_real_impl_double_cosh
#define gpga_double_tanh gpga_real_impl_double_tanh
#define gpga_double_asinh gpga_real_impl_double_asinh
#define gpga_double_acosh gpga_real_impl_double_acosh
#define gpga_double_atanh gpga_real_impl_double_atanh
#define gpga_double_atan2 gpga_real_impl_double_atan2
#define gpga_double_hypot gpga_real_impl_double_hypot
#define gpga_double_eq gpga_real_impl_double_eq
#define gpga_double_lt gpga_real_impl_double_lt
#define gpga_double_gt gpga_real_impl_double_gt
#define gpga_double_le gpga_real_impl_double_le
#define gpga_double_ge gpga_real_impl_double_ge
#define gpga_double_is_zero gpga_real_impl_double_is_zero

#include "gpga_real.h"

#undef gpga_bits_to_real
#undef gpga_real_to_bits
#undef gpga_double_from_u64
#undef gpga_double_from_s64
#undef gpga_double_from_u32
#undef gpga_double_from_s32
#undef gpga_double_to_s64
#undef gpga_double_neg
#undef gpga_double_add
#undef gpga_double_sub
#undef gpga_double_mul
#undef gpga_double_div
#undef gpga_double_pow
#undef gpga_double_log10
#undef gpga_double_ln
#undef gpga_double_exp_real
#undef gpga_double_sqrt
#undef gpga_double_floor
#undef gpga_double_ceil
#undef gpga_double_sin
#undef gpga_double_cos
#undef gpga_double_tan
#undef gpga_double_asin
#undef gpga_double_acos
#undef gpga_double_atan
#undef gpga_double_sinh
#undef gpga_double_cosh
#undef gpga_double_tanh
#undef gpga_double_asinh
#undef gpga_double_acosh
#undef gpga_double_atanh
#undef gpga_double_atan2
#undef gpga_double_hypot
#undef gpga_double_eq
#undef gpga_double_lt
#undef gpga_double_gt
#undef gpga_double_le
#undef gpga_double_ge
#undef gpga_double_is_zero

gpga_double gpga_bits_to_real(ulong bits) {
  return gpga_real_impl_bits_to_real(bits);
}

ulong gpga_real_to_bits(gpga_double value) {
  return gpga_real_impl_real_to_bits(value);
}

gpga_double gpga_double_from_u64(ulong value) {
  return gpga_real_impl_double_from_u64(value);
}

gpga_double gpga_double_from_s64(long value) {
  return gpga_real_impl_double_from_s64(value);
}

gpga_double gpga_double_from_u32(uint value) {
  return gpga_real_impl_double_from_u32(value);
}

gpga_double gpga_double_from_s32(int value) {
  return gpga_real_impl_double_from_s32(value);
}

long gpga_double_to_s64(gpga_double value) {
  return gpga_real_impl_double_to_s64(value);
}

gpga_double gpga_double_neg(gpga_double value) {
  return gpga_real_impl_double_neg(value);
}

gpga_double gpga_double_add(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_add(a, b);
}

gpga_double gpga_double_sub(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_sub(a, b);
}

gpga_double gpga_double_mul(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_mul(a, b);
}

gpga_double gpga_double_div(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_div(a, b);
}

gpga_double gpga_double_pow(gpga_double base, gpga_double exp) {
  return gpga_real_impl_double_pow(base, exp);
}

gpga_double gpga_double_log10(gpga_double value) {
  return gpga_real_impl_double_log10(value);
}

gpga_double gpga_double_ln(gpga_double value) {
  return gpga_real_impl_double_ln(value);
}

gpga_double gpga_double_exp_real(gpga_double value) {
  return gpga_real_impl_double_exp_real(value);
}

gpga_double gpga_double_sqrt(gpga_double value) {
  return gpga_real_impl_double_sqrt(value);
}

gpga_double gpga_double_floor(gpga_double value) {
  return gpga_real_impl_double_floor(value);
}

gpga_double gpga_double_ceil(gpga_double value) {
  return gpga_real_impl_double_ceil(value);
}

gpga_double gpga_double_sin(gpga_double value) {
  return gpga_real_impl_double_sin(value);
}

gpga_double gpga_double_cos(gpga_double value) {
  return gpga_real_impl_double_cos(value);
}

gpga_double gpga_double_tan(gpga_double value) {
  return gpga_real_impl_double_tan(value);
}

gpga_double gpga_double_asin(gpga_double value) {
  return gpga_real_impl_double_asin(value);
}

gpga_double gpga_double_acos(gpga_double value) {
  return gpga_real_impl_double_acos(value);
}

gpga_double gpga_double_atan(gpga_double value) {
  return gpga_real_impl_double_atan(value);
}

gpga_double gpga_double_sinh(gpga_double value) {
  return gpga_real_impl_double_sinh(value);
}

gpga_double gpga_double_cosh(gpga_double value) {
  return gpga_real_impl_double_cosh(value);
}

gpga_double gpga_double_tanh(gpga_double value) {
  return gpga_real_impl_double_tanh(value);
}

gpga_double gpga_double_asinh(gpga_double value) {
  return gpga_real_impl_double_asinh(value);
}

gpga_double gpga_double_acosh(gpga_double value) {
  return gpga_real_impl_double_acosh(value);
}

gpga_double gpga_double_atanh(gpga_double value) {
  return gpga_real_impl_double_atanh(value);
}

gpga_double gpga_double_atan2(gpga_double y, gpga_double x) {
  return gpga_real_impl_double_atan2(y, x);
}

gpga_double gpga_double_hypot(gpga_double x, gpga_double y) {
  return gpga_real_impl_double_hypot(x, y);
}

bool gpga_double_eq(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_eq(a, b);
}

bool gpga_double_lt(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_lt(a, b);
}

bool gpga_double_gt(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_gt(a, b);
}

bool gpga_double_le(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_le(a, b);
}

bool gpga_double_ge(gpga_double a, gpga_double b) {
  return gpga_real_impl_double_ge(a, b);
}

bool gpga_double_is_zero(gpga_double value) {
  return gpga_real_impl_double_is_zero(value);
}

#if 0  // only for comparing with CRLIBM; costs minutes to compile
#include "gpga_real_test_ops.h"

ulong gpga_real_test_unary(uint operation, ulong input_bits) {
  switch (operation) {
    case GPGA_REAL_TEST_EXP_RN: return gpga_exp_rn(input_bits);
    case GPGA_REAL_TEST_EXP_RD: return gpga_exp_rd(input_bits);
    case GPGA_REAL_TEST_EXP_RU: return gpga_exp_ru(input_bits);
    case GPGA_REAL_TEST_EXP_RZ: return gpga_exp_rz(input_bits);
    case GPGA_REAL_TEST_LOG_RN: return gpga_log_rn(input_bits);
    case GPGA_REAL_TEST_LOG_RD: return gpga_log_rd(input_bits);
    case GPGA_REAL_TEST_LOG_RU: return gpga_log_ru(input_bits);
    case GPGA_REAL_TEST_LOG_RZ: return gpga_log_rz(input_bits);
    case GPGA_REAL_TEST_LOG2_RN: return gpga_log2_rn(input_bits);
    case GPGA_REAL_TEST_LOG2_RD: return gpga_log2_rd(input_bits);
    case GPGA_REAL_TEST_LOG2_RU: return gpga_log2_ru(input_bits);
    case GPGA_REAL_TEST_LOG2_RZ: return gpga_log2_rz(input_bits);
    case GPGA_REAL_TEST_LOG10_RN: return gpga_log10_rn(input_bits);
    case GPGA_REAL_TEST_LOG10_RD: return gpga_log10_rd(input_bits);
    case GPGA_REAL_TEST_LOG10_RU: return gpga_log10_ru(input_bits);
    case GPGA_REAL_TEST_LOG10_RZ: return gpga_log10_rz(input_bits);
    case GPGA_REAL_TEST_LOG1P_RN: return gpga_log1p_rn(input_bits);
    case GPGA_REAL_TEST_LOG1P_RD: return gpga_log1p_rd(input_bits);
    case GPGA_REAL_TEST_LOG1P_RU: return gpga_log1p_ru(input_bits);
    case GPGA_REAL_TEST_LOG1P_RZ: return gpga_log1p_rz(input_bits);
    case GPGA_REAL_TEST_EXPM1_RN: return gpga_expm1_rn(input_bits);
    case GPGA_REAL_TEST_EXPM1_RD: return gpga_expm1_rd(input_bits);
    case GPGA_REAL_TEST_EXPM1_RU: return gpga_expm1_ru(input_bits);
    case GPGA_REAL_TEST_EXPM1_RZ: return gpga_expm1_rz(input_bits);
    case GPGA_REAL_TEST_SIN_RN: return gpga_sin_rn(input_bits);
    case GPGA_REAL_TEST_SIN_RD: return gpga_sin_rd(input_bits);
    case GPGA_REAL_TEST_SIN_RU: return gpga_sin_ru(input_bits);
    case GPGA_REAL_TEST_SIN_RZ: return gpga_sin_rz(input_bits);
    case GPGA_REAL_TEST_COS_RN: return gpga_cos_rn(input_bits);
    case GPGA_REAL_TEST_COS_RD: return gpga_cos_rd(input_bits);
    case GPGA_REAL_TEST_COS_RU: return gpga_cos_ru(input_bits);
    case GPGA_REAL_TEST_COS_RZ: return gpga_cos_rz(input_bits);
    case GPGA_REAL_TEST_TAN_RN: return gpga_tan_rn(input_bits);
    case GPGA_REAL_TEST_TAN_RD: return gpga_tan_rd(input_bits);
    case GPGA_REAL_TEST_TAN_RU: return gpga_tan_ru(input_bits);
    case GPGA_REAL_TEST_TAN_RZ: return gpga_tan_rz(input_bits);
    case GPGA_REAL_TEST_ASIN_RN: return gpga_asin_rn(input_bits);
    case GPGA_REAL_TEST_ASIN_RD: return gpga_asin_rd(input_bits);
    case GPGA_REAL_TEST_ASIN_RU: return gpga_asin_ru(input_bits);
    case GPGA_REAL_TEST_ASIN_RZ: return gpga_asin_rz(input_bits);
    case GPGA_REAL_TEST_ACOS_RN: return gpga_acos_rn(input_bits);
    case GPGA_REAL_TEST_ACOS_RD: return gpga_acos_rd(input_bits);
    case GPGA_REAL_TEST_ACOS_RU: return gpga_acos_ru(input_bits);
    case GPGA_REAL_TEST_ACOS_RZ: return gpga_acos_rz(input_bits);
    case GPGA_REAL_TEST_ATAN_RN: return gpga_atan_rn(input_bits);
    case GPGA_REAL_TEST_ATAN_RD: return gpga_atan_rd(input_bits);
    case GPGA_REAL_TEST_ATAN_RU: return gpga_atan_ru(input_bits);
    case GPGA_REAL_TEST_ATAN_RZ: return gpga_atan_rz(input_bits);
    case GPGA_REAL_TEST_SINH_RN: return gpga_sinh_rn(input_bits);
    case GPGA_REAL_TEST_SINH_RD: return gpga_sinh_rd(input_bits);
    case GPGA_REAL_TEST_SINH_RU: return gpga_sinh_ru(input_bits);
    case GPGA_REAL_TEST_SINH_RZ: return gpga_sinh_rz(input_bits);
    case GPGA_REAL_TEST_COSH_RN: return gpga_cosh_rn(input_bits);
    case GPGA_REAL_TEST_COSH_RD: return gpga_cosh_rd(input_bits);
    case GPGA_REAL_TEST_COSH_RU: return gpga_cosh_ru(input_bits);
    case GPGA_REAL_TEST_COSH_RZ: return gpga_cosh_rz(input_bits);
    case GPGA_REAL_TEST_SINPI_RN: return gpga_sinpi_rn(input_bits);
    case GPGA_REAL_TEST_SINPI_RD: return gpga_sinpi_rd(input_bits);
    case GPGA_REAL_TEST_SINPI_RU: return gpga_sinpi_ru(input_bits);
    case GPGA_REAL_TEST_SINPI_RZ: return gpga_sinpi_rz(input_bits);
    case GPGA_REAL_TEST_COSPI_RN: return gpga_cospi_rn(input_bits);
    case GPGA_REAL_TEST_COSPI_RD: return gpga_cospi_rd(input_bits);
    case GPGA_REAL_TEST_COSPI_RU: return gpga_cospi_ru(input_bits);
    case GPGA_REAL_TEST_COSPI_RZ: return gpga_cospi_rz(input_bits);
    case GPGA_REAL_TEST_TANPI_RN: return gpga_tanpi_rn(input_bits);
    case GPGA_REAL_TEST_TANPI_RD: return gpga_tanpi_rd(input_bits);
    case GPGA_REAL_TEST_TANPI_RU: return gpga_tanpi_ru(input_bits);
    case GPGA_REAL_TEST_TANPI_RZ: return gpga_tanpi_rz(input_bits);
    case GPGA_REAL_TEST_ASINPI_RN: return gpga_asinpi_rn(input_bits);
    case GPGA_REAL_TEST_ASINPI_RD: return gpga_asinpi_rd(input_bits);
    case GPGA_REAL_TEST_ASINPI_RU: return gpga_asinpi_ru(input_bits);
    case GPGA_REAL_TEST_ASINPI_RZ: return gpga_asinpi_rz(input_bits);
    case GPGA_REAL_TEST_ACOSPI_RN: return gpga_acospi_rn(input_bits);
    case GPGA_REAL_TEST_ACOSPI_RD: return gpga_acospi_rd(input_bits);
    case GPGA_REAL_TEST_ACOSPI_RU: return gpga_acospi_ru(input_bits);
    case GPGA_REAL_TEST_ACOSPI_RZ: return gpga_acospi_rz(input_bits);
    case GPGA_REAL_TEST_ATANPI_RN: return gpga_atanpi_rn(input_bits);
    case GPGA_REAL_TEST_ATANPI_RD: return gpga_atanpi_rd(input_bits);
    case GPGA_REAL_TEST_ATANPI_RU: return gpga_atanpi_ru(input_bits);
    case GPGA_REAL_TEST_ATANPI_RZ: return gpga_atanpi_rz(input_bits);
    default: return 0ul;
  }
}

ulong gpga_real_test_binary(uint operation, ulong input0_bits, ulong input1_bits) {
  if (operation == GPGA_REAL_TEST_POW_RN) {
    return gpga_pow_rn(input0_bits, input1_bits);
  }
  return 0ul;
}
#endif
