#include "toolchain.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace
{

const char *runtimeSource =
#include "runtime_source.inc"
    ;

#ifdef _WIN32
const char *cCompiler = "gcc";
const char *libraries = ""; // MinGW's C library already contains the math functions
// The IR carries no target triple. Windows needs the MinGW one so the object links with MinGW's gcc.
// -Wno-override-module: clang gives triple-less IR the host triple first, then warns when --target replaces it.
const char *irFlags = " -Wno-override-module --target=x86_64-w64-windows-gnu";

// cmd.exe drops the outer quotes of a command that starts with a quote unless the whole line is wrapped again.
int shell(const std::string &command)
{
    return std::system(("\"" + command + "\"").c_str());
}
#else
const char *cCompiler = "cc";
const char *libraries = " -lm"; // extern functions from std/math live in libm
const char *irFlags = " -Wno-override-module -fPIC";

int shell(const std::string &command)
{
    int status = std::system(command.c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
#endif

std::string quoted(const fs::path &path)
{
    return "\"" + path.string() + "\"";
}

std::string quoted(const std::string &text)
{
    return "\"" + text + "\"";
}

} // namespace

fs::path temporaryExecutable(const std::string &name)
{
#ifdef _WIN32
    return fs::temp_directory_path() / ("niklang_" + name + ".exe");
#else
    return fs::temp_directory_path() / ("niklang_" + name);
#endif
}

bool buildExecutable(const std::string &ir, const fs::path &exe)
{
    fs::path ll = fs::path(exe).replace_extension(".ll");
    fs::path obj = fs::path(exe).replace_extension(".o");
    fs::path rt = fs::path(exe).replace_extension(".rt.c");
    std::ofstream(ll, std::ios::binary) << ir;
    std::ofstream(rt, std::ios::binary) << runtimeSource;

    bool ok = shell(quoted(std::string("clang")) + irFlags + " -c " + quoted(ll) + " -o " + quoted(obj)) == 0 &&
              shell(quoted(std::string(cCompiler)) + " " + quoted(obj) + " " + quoted(rt) + " -o " + quoted(exe) +
                    libraries) == 0;

    std::error_code ignored;
    fs::remove(ll, ignored);
    fs::remove(obj, ignored);
    fs::remove(rt, ignored);
    if (!ok)
        std::cerr << "error: building the executable failed (needs clang and a C compiler in PATH)\n";
    return ok;
}

int runExecutable(const fs::path &exe)
{
    return shell(quoted(exe));
}
