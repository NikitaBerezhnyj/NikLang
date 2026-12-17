#include "toolchain.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>

#include "pathutil.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{

const char *runtimeSource =
#include "runtime_source.inc"
    ;

// The command line in the encoding the C library expects: UTF-16 on Windows, so Cyrillic paths survive.
using Native = fs::path::string_type;

Native native(const std::string &utf8)
{
    return pathFromUtf8(utf8).native();
}

#ifdef _WIN32
const char *cCompiler = "gcc";
const char *libraries = ""; // MinGW's C library already contains the math functions
// The IR carries no target triple. Windows needs the MinGW one so the object links with MinGW's gcc.
// -Wno-override-module: clang gives triple-less IR the host triple first, then warns when --target replaces it.
const char *irFlags = " -Wno-override-module --target=x86_64-w64-windows-gnu";

// cmd.exe drops the outer quotes of a command that starts with a quote unless the whole line is wrapped again.
int shell(const Native &command)
{
    return _wsystem((L"\"" + command + L"\"").c_str());
}
#else
const char *cCompiler = "cc";
const char *libraries = " -lm"; // extern functions from std/math live in libm
const char *irFlags = " -Wno-override-module -fPIC";

int shell(const Native &command)
{
    int status = std::system(command.c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
#endif

Native quoted(const fs::path &path)
{
    return native("\"") + path.native() + native("\"");
}

Native quoted(const std::string &text)
{
    return native("\"" + text + "\"");
}

// A file name that every C compiler accepts whatever code page it runs in.
std::string asciiOnly(const std::string &name)
{
    std::string result;
    for (unsigned char c : name)
        result += c < 128 && (std::isalnum(c) || c == '_' || c == '-') ? static_cast<char>(c) : '_';
    return result.empty() ? "program" : result;
}

// The directory for build files. When the system one has non-ASCII characters (a Cyrillic user name), its short 8.3
// form is used and also exported as TEMP, because gcc makes its own temporary files there with the ANSI API.
fs::path buildDirectory()
{
    fs::path dir = fs::temp_directory_path();
#ifdef _WIN32
    auto plain = [](const fs::path &p)
    {
        for (wchar_t c : p.native())
            if (c > 127)
                return false;
        return true;
    };
    if (plain(dir))
        return dir;
    wchar_t shortName[MAX_PATH];
    DWORD size = GetShortPathNameW(dir.c_str(), shortName, MAX_PATH);
    if (size > 0 && size < MAX_PATH)
    {
        fs::path shorter(shortName);
        if (plain(shorter))
        {
            _wputenv_s(L"TEMP", shortName);
            _wputenv_s(L"TMP", shortName);
            return shorter;
        }
    }
#endif
    return dir;
}

// clang from PATH, or on Windows the folder the LLVM installer uses when it was not added to PATH.
// NL_CFLAGS adds flags to the C compiler that builds the runtime; the CI sanitizer job uses it for -fsanitize=address.
std::string extraCFlags()
{
    const char *flags = std::getenv("NL_CFLAGS");
    return flags ? std::string(" ") + flags : "";
}

Native clangCommand()
{
#ifdef _WIN32
    wchar_t found[MAX_PATH];
    if (!SearchPathW(nullptr, L"clang.exe", nullptr, MAX_PATH, found, nullptr))
    {
        fs::path installed = L"C:\\Program Files\\LLVM\\bin\\clang.exe";
        if (fs::exists(installed))
            return quoted(installed);
    }
#endif
    return quoted(std::string("clang"));
}

unsigned long processId()
{
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(getpid());
#endif
}

} // namespace

fs::path temporaryExecutable(const std::string &name)
{
#ifdef _WIN32
    return fs::temp_directory_path() /
           pathFromUtf8("niklang_" + asciiOnly(name) + "_" + std::to_string(processId()) + ".exe");
#else
    return fs::temp_directory_path() / pathFromUtf8("niklang_" + asciiOnly(name) + "_" + std::to_string(processId()));
#endif
}

// Builds in the temporary directory under plain ASCII names and moves the result into place. clang and gcc on
// Windows read their arguments in the ANSI code page, so a Cyrillic folder or user name would break them; the build
// commands run with that directory as the working directory and mention only ASCII file names.
bool buildExecutable(const std::string &ir, const fs::path &exe)
{
    fs::path dir = buildDirectory();
    std::string stem = "niklang_build_" + std::to_string(processId());
    fs::path ll = dir / pathFromUtf8(stem + ".ll");
    fs::path obj = dir / pathFromUtf8(stem + ".o");
    fs::path rt = dir / pathFromUtf8(stem + ".rt.c");
#ifdef _WIN32
    fs::path built = dir / pathFromUtf8(stem + ".exe");
#else
    fs::path built = dir / pathFromUtf8(stem);
#endif
    std::ofstream(ll, std::ios::binary) << ir;
    std::ofstream(rt, std::ios::binary) << runtimeSource;

    auto name = [&](const char *suffix) { return quoted(stem + suffix); };
    Native enter = native("cd /d ") + quoted(dir) + native(" && ");
#ifndef _WIN32
    enter = native("cd ") + quoted(dir) + native(" && ");
#endif
    bool ok = shell(enter + clangCommand() + native(irFlags) + native(" -c ") + name(".ll") + native(" -o ") +
                    name(".o")) == 0 &&
              shell(enter + quoted(std::string(cCompiler)) + native(" ") + name(".o") + native(" ") + name(".rt.c") +
                    native(" -o ") + quoted(built.filename()) + native(libraries) + native(extraCFlags())) == 0;

    std::error_code ignored;
    fs::remove(ll, ignored);
    fs::remove(obj, ignored);
    fs::remove(rt, ignored);
    if (ok && built != exe)
    {
        fs::remove(exe, ignored); // copy_file fails with "File exists" on MinGW even with overwrite_existing
        fs::copy_file(built, exe, ignored);
        ok = !ignored;
        fs::remove(built, ignored);
    }
    if (!ok)
        std::cerr << "error: building the executable failed (needs clang and a C compiler in PATH)\n";
    return ok;
}

int runExecutable(const fs::path &exe)
{
    return shell(quoted(exe));
}
