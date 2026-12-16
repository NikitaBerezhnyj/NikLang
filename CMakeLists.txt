cmake_minimum_required(VERSION 3.20)
project(NikLang CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(niklang src/main.cpp src/lexer.cpp src/ast.cpp src/parser.cpp src/sema.cpp)
target_compile_options(niklang PRIVATE -Wall -Wextra)

enable_testing()

find_program(CLANG clang HINTS "C:/Program Files/LLVM/bin")
if(CLANG)
  add_test(NAME smoke_toolchain
    COMMAND ${CMAKE_COMMAND}
      -DCLANG=${CLANG} -DCC=gcc
      -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${CMAKE_BINARY_DIR}
      -P ${CMAKE_SOURCE_DIR}/test/smoke/run.cmake)
endif()

function(add_golden_test name input flag expected)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND} -DNIKLANG=$<TARGET_FILE:niklang> -DINPUT=${input} -DFLAG=${flag}
      -DEXPECTED=${expected} -DSRC=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/test/run_golden.cmake)
endfunction()

foreach(name mainTest subTest_1 subTest_2 subTest_3 subTest_4)
  add_golden_test(tokens_${name} test/${name}.nl -t test/golden/${name}.tokens)
  add_golden_test(ast_${name} test/${name}.nl -p test/golden/${name}.ast)
  add_golden_test(check_${name} test/${name}.nl -c test/golden/${name}.check)
endforeach()
add_golden_test(tokens_edge test/lexer/edge.nl -t test/golden/edge.tokens)
add_golden_test(ast_prec test/parser/prec.nl -p test/golden/prec.ast)
add_golden_test(ast_decl test/parser/decl.nl -p test/golden/decl.ast)
add_golden_test(ast_errors test/parser/errors.nl -p test/golden/errors.ast)
add_golden_test(check_ok test/sema/ok.nl -c test/golden/sema_ok.check)
add_golden_test(check_errors test/sema/errors.nl -c test/golden/sema_errors.check)
