#pragma once
#include <filesystem>
#include <string>

// Compiles LLVM IR and the runtime into an executable with the tools found at configure time.
bool buildExecutable(const std::string &ir, const std::filesystem::path &exe);

// Runs an executable, passing stdin/stdout through, and returns its exit code.
int runExecutable(const std::filesystem::path &exe);
