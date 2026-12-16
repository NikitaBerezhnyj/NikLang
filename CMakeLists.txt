cmake_minimum_required(VERSION 3.20)

file(STRINGS VERSION NIKLANG_VERSION LIMIT_COUNT 1)
project(NikLang VERSION ${NIKLANG_VERSION} LANGUAGES C CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION runtime/rt.c)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The C runtime is compiled into the compiler binary, so a release is a single file.
file(READ runtime/rt.c NIKLANG_RUNTIME_SOURCE)
file(WRITE ${CMAKE_BINARY_DIR}/generated/runtime_source.inc "R\"NLRT(${NIKLANG_RUNTIME_SOURCE})NLRT\"")

add_executable(niklang src/main.cpp src/lexer.cpp src/ast.cpp src/parser.cpp src/sema.cpp src/codegen.cpp
  src/toolchain.cpp)
target_include_directories(niklang PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(niklang PRIVATE NIKLANG_VERSION="${PROJECT_VERSION}")

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(niklang PRIVATE -Wall -Wextra)
endif()
# Ship binaries that do not depend on a libstdc++ DLL or .so found on the user's machine.
if(WIN32)
  target_link_options(niklang PRIVATE -static)
elseif(UNIX AND NOT APPLE)
  target_link_options(niklang PRIVATE -static-libstdc++ -static-libgcc)
endif()

enable_testing()

function(add_golden_test name input flag expected)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND} -DNIKLANG=$<TARGET_FILE:niklang> -DINPUT=${input} -DFLAG=${flag}
      -DEXPECTED=${expected} -DSTDIN=${ARGN} -DSRC=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/test/run_golden.cmake)
endfunction()

add_test(NAME version COMMAND niklang --version)
set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "^niklang ${PROJECT_VERSION}")

foreach(name mainTest subTest_1 subTest_2 subTest_3 subTest_4)
  add_golden_test(tokens_${name} test/${name}.nl -t test/golden/${name}.tokens)
  add_golden_test(ast_${name} test/${name}.nl -p test/golden/${name}.ast)
  add_golden_test(check_${name} test/${name}.nl -c test/golden/${name}.check)
  set(stdin "")
  if(EXISTS ${CMAKE_SOURCE_DIR}/test/${name}.in)
    set(stdin test/${name}.in)
  endif()
  add_golden_test(run_${name} test/${name}.nl -r test/golden/${name}.out ${stdin})
endforeach()
add_golden_test(tokens_edge test/lexer/edge.nl -t test/golden/edge.tokens)
add_golden_test(ast_prec test/parser/prec.nl -p test/golden/prec.ast)
add_golden_test(ast_decl test/parser/decl.nl -p test/golden/decl.ast)
add_golden_test(ast_errors test/parser/errors.nl -p test/golden/errors.ast)
add_golden_test(check_ok test/sema/ok.nl -c test/golden/sema_ok.check)
add_golden_test(check_errors test/sema/errors.nl -c test/golden/sema_errors.check)
add_golden_test(run_features test/run/features.nl -r test/run/features.expected)
add_golden_test(run_names test/run/names.nl -r test/run/names.expected)
add_golden_test(run_badint test/run/badint.nl -r test/run/badint.expected)

add_golden_test(ast_loops test/run/loops.nl -p test/golden/loops.ast)
add_golden_test(run_loops test/run/loops.nl -r test/run/loops.expected)
add_golden_test(tokens_template test/lexer/template.nl -t test/golden/template.tokens)
add_golden_test(tokens_template_errors test/lexer/template_errors.nl -t test/golden/template_errors.tokens)
add_golden_test(ast_template test/parser/template.nl -p test/golden/template.ast)
add_golden_test(run_strings test/run/strings.nl -r test/run/strings.expected)
add_golden_test(run_substring_error test/run/substring_error.nl -r test/run/substring_error.expected)
add_golden_test(ast_arrays test/parser/arrays.nl -p test/golden/arrays.ast)
add_golden_test(ast_array_errors test/parser/array_errors.nl -p test/golden/array_errors.ast)
add_golden_test(check_arrays test/sema/arrays.nl -c test/golden/sema_arrays.check)
add_golden_test(run_arrays test/run/arrays.nl -r test/run/arrays.expected)
add_golden_test(run_index_error test/run/index_error.nl -r test/run/index_error.expected)
add_golden_test(run_pop_error test/run/pop_error.nl -r test/run/pop_error.expected)
add_golden_test(check_methods test/sema/methods.nl -c test/golden/sema_methods.check)
add_golden_test(ast_try test/parser/try.nl -p test/golden/try.ast)
add_golden_test(ast_try_errors test/parser/try_errors.nl -p test/golden/try_errors.ast)
add_golden_test(check_try test/sema/errors_try.nl -c test/golden/sema_try.check)
add_golden_test(run_try_catch test/run/try_catch.nl -r test/run/try_catch.expected)
add_golden_test(run_try_uncaught test/run/try_uncaught.nl -r test/run/try_uncaught.expected)
