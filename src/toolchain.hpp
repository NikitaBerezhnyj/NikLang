#pragma once
#include <filesystem>
#include <string>

// Path for a throwaway executable named after a source file (adds .exe on Windows).
std::filesystem::path temporaryExecutable(const std::string &name);

// Compiles LLVM IR and the built-in C runtime into an executable using clang and the system C compiler.
bool buildExecutable(const std::string &ir, const std::filesystem::path &exe);

// Runs an executable, passing stdin/stdout through, and returns its exit code.
int runExecutable(const std::filesystem::path &exe);
