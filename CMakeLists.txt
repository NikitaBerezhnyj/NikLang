cmake_minimum_required(VERSION 3.20)
project(NikLang C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_program(CLANG clang HINTS "C:/Program Files/LLVM/bin")

add_executable(niklang src/main.cpp src/lexer.cpp src/ast.cpp src/parser.cpp src/sema.cpp src/codegen.cpp
  src/toolchain.cpp)
target_compile_definitions(niklang PRIVATE
  NIKLANG_CLANG="${CLANG}" NIKLANG_CC="${CMAKE_C_COMPILER}" NIKLANG_RUNTIME="${CMAKE_SOURCE_DIR}/runtime/rt.c")
target_compile_options(niklang PRIVATE -Wall -Wextra)
target_link_options(niklang PRIVATE -static)

enable_testing()

function(add_golden_test name input flag expected)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND} -DNIKLANG=$<TARGET_FILE:niklang> -DINPUT=${input} -DFLAG=${flag}
      -DEXPECTED=${expected} -DSTDIN=${ARGN} -DSRC=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/test/run_golden.cmake)
endfunction()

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
