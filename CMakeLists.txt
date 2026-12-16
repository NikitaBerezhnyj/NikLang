cmake_minimum_required(VERSION 3.20)
project(NikLang CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(niklang src/main.cpp)
target_compile_options(niklang PRIVATE -Wall -Wextra)

enable_testing()
