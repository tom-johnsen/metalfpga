cmake_minimum_required(VERSION 3.20)

project(metalfpga LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(METALFPGA_SOURCES
  src/frontend/ast.cc
  src/frontend/verilog_parser.cc
  src/core/elaboration.cc
  src/core/lowering.cc
  src/ir/ir.cc
  src/codegen/kernel_text.cc
  src/codegen/msl_codegen.cc
  src/codegen/host_codegen.mm
  src/runtime/metal_runtime.mm
  src/utils/diagnostics.cc
)

set(METALFPGA_HEADERS
  src/frontend/ast.hh
  src/frontend/verilog_parser.hh
  src/ir/ir.hh
  src/codegen/msl_codegen.hh
  src/codegen/host_codegen.hh
  src/runtime/metal_runtime.hh
  src/utils/diagnostics.hh
)

set(METALFPGA_MSL
  #src/msl/demo.metal
)

set(METALFPGA_EMBEDDED
  include/gpga_4state.h
  include/gpga_real.h
  include/gpga_real_decl.h
  include/gpga_real_test_ops.h
  include/gpga_sched.h
  include/gpga_wide.h
  src/msl/gpga_real_lib.metal
)
list(TRANSFORM METALFPGA_EMBEDDED PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
list(JOIN METALFPGA_EMBEDDED "|" METALFPGA_EMBEDDED_LIST)
set(METALFPGA_EMBEDDED_CC "${CMAKE_CURRENT_BINARY_DIR}/embedded_headers.cc")
add_custom_command(
  OUTPUT "${METALFPGA_EMBEDDED_CC}"
  COMMAND ${CMAKE_COMMAND} "-DFILES=${METALFPGA_EMBEDDED_LIST}"
          "-DOUT=${METALFPGA_EMBEDDED_CC}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedHeaders.cmake"
  DEPENDS ${METALFPGA_EMBEDDED} cmake/EmbedHeaders.cmake
  VERBATIM
)

add_library(metalfpga STATIC
  ${METALFPGA_SOURCES}
  "${METALFPGA_EMBEDDED_CC}"
  ${METALFPGA_HEADERS}
  ${METALFPGA_MSL}
)

set_source_files_properties(${METALFPGA_MSL} PROPERTIES HEADER_FILE_ONLY ON)

target_include_directories(metalfpga PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(metalfpga PUBLIC cxx_std_17)

add_executable(metalfpga_cli
  src/main.mm
  src/tools/metal_crlibm_compare.mm
  src/tools/metal_real_throughput.mm
)

target_include_directories(metalfpga_cli PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
)

add_executable(metalfpga_smoke
  src/tools/metal_smoke.mm
)

target_link_libraries(metalfpga_smoke PRIVATE metalfpga)

set(CRLIBM_REF_SOURCES
  thirdparty/crlibm/crlibm_private.c
  thirdparty/crlibm/triple-double.c
  thirdparty/crlibm/exp-td.c
  thirdparty/crlibm/exp-td-standalone.c
  thirdparty/crlibm/expm1-standalone.c
  thirdparty/crlibm/expm1.c
  thirdparty/crlibm/log-td.c
  thirdparty/crlibm/log1p.c
  thirdparty/crlibm/log10-td.c
  thirdparty/crlibm/log2-td.c
  thirdparty/crlibm/rem_pio2_accurate.c
  thirdparty/crlibm/trigo_fast.c
  thirdparty/crlibm/trigo_accurate.c
  thirdparty/crlibm/trigpi.c
  thirdparty/crlibm/asincos.c
  thirdparty/crlibm/atan_fast.c
  thirdparty/crlibm/atan_accurate.c
  thirdparty/crlibm/csh_fast.c
  thirdparty/crlibm/pow.c
  thirdparty/crlibm/scs_lib/scs_private.c
  thirdparty/crlibm/scs_lib/addition_scs.c
  thirdparty/crlibm/scs_lib/division_scs.c
  thirdparty/crlibm/scs_lib/print_scs.c
  thirdparty/crlibm/scs_lib/double2scs.c
  thirdparty/crlibm/scs_lib/zero_scs.c
  thirdparty/crlibm/scs_lib/multiplication_scs.c
  thirdparty/crlibm/scs_lib/scs2double.c
)

add_library(crlibm_ref STATIC EXCLUDE_FROM_ALL
  ${CRLIBM_REF_SOURCES}
)

target_include_directories(crlibm_ref PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/crlibm
)

target_compile_definitions(crlibm_ref PRIVATE
  HAVE_CONFIG_H=1
  SCS_NB_WORDS=8
  SCS_NB_BITS=30
)

target_link_libraries(metalfpga_cli PRIVATE metalfpga crlibm_ref)

add_executable(metalfpga_crlibm_compare
  src/tools/crlibm_compare.cc
)

target_include_directories(metalfpga_crlibm_compare PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(metalfpga_crlibm_compare PRIVATE crlibm_ref)

add_executable(metalfpga_trigpi_regression
  src/tools/trigpi_regression.cc
)

target_include_directories(metalfpga_trigpi_regression PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# The MPFR referee is optional: brew install mpfr pkg-config
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(MPFR QUIET IMPORTED_TARGET mpfr)
  pkg_check_modules(GMP QUIET IMPORTED_TARGET gmp)
endif()
if(MPFR_FOUND AND GMP_FOUND)
  add_executable(metalfpga_mpfr_verify
    src/tools/mpfr_verify.cc
  )
  target_link_libraries(metalfpga_mpfr_verify PRIVATE PkgConfig::MPFR PkgConfig::GMP)
endif()

include(CTest)
if(BUILD_TESTING)
  add_test(
    NAME metalfpga_trigpi_regression
    COMMAND metalfpga_trigpi_regression
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/trigpi_near_zero_ulp_cases.tsv
  )
endif()

add_custom_target(metalfpga_tools ALL
  DEPENDS metalfpga_cli metalfpga_smoke metalfpga_crlibm_compare
          metalfpga_trigpi_regression
)
if(TARGET metalfpga_mpfr_verify)
  add_dependencies(metalfpga_tools metalfpga_mpfr_verify)
endif()

if(APPLE)
  target_link_libraries(metalfpga PUBLIC "-framework Metal" "-framework Foundation")
endif()
