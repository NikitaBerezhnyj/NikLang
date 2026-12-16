#include "toolchain.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace
{

// cmd.exe drops the outer quotes of a command that starts with a quote unless the whole line is wrapped again.
int shell(const std::string &command)
{
#ifdef _WIN32
    return std::system(("\"" + command + "\"").c_str());
#else
    return std::system(command.c_str());
#endif
}

std::string quoted(const fs::path &path)
{
    return "\"" + path.string() + "\"";
}

} // namespace

bool buildExecutable(const std::string &ir, const fs::path &exe)
{
    fs::path ll = fs::path(exe).replace_extension(".ll");
    fs::path obj = fs::path(exe).replace_extension(".o");
    {
        std::ofstream out(ll, std::ios::binary);
        out << ir;
    }

    bool ok = shell(quoted(NIKLANG_CLANG) + " --target=x86_64-w64-windows-gnu -c " + quoted(ll) + " -o " +
                    quoted(obj)) == 0 &&
              shell(quoted(NIKLANG_CC) + " " + quoted(obj) + " " + quoted(NIKLANG_RUNTIME) + " -o " + quoted(exe)) == 0;

    std::error_code ignored;
    fs::remove(ll, ignored);
    fs::remove(obj, ignored);
    if (!ok)
        std::cerr << "error: building the executable failed\n";
    return ok;
}

int runExecutable(const fs::path &exe)
{
    return shell(quoted(exe));
}
