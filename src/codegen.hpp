#pragma once
#include <string>

#include "ast.hpp"

// Turns a program that passed sema into the text of an LLVM IR module.
std::string generate(const Program &program);
