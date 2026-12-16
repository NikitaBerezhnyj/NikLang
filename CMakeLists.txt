cmake_minimum_required(VERSION 3.20)
project(NikLang CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(niklang src/main.cpp)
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
