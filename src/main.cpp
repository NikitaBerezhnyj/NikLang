#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "codegen.hpp"
#include "lexer.hpp"
#include "loader.hpp"
#include "parser.hpp"
#include "pathutil.hpp"
#include "sema.hpp"
#include "toolchain.hpp"

static int report(const std::string &file, const std::vector<Diagnostic> &errors)
{
    for (const Diagnostic &d : errors)
    {
        if (d.line == 0)
            std::cerr << d.message << '\n';
        else
            std::cerr << (d.file.empty() ? file : d.file) << ':' << d.line << ':' << d.col << ": error: " << d.message
                      << '\n';
    }
    return 1;
}

static int usage()
{
    std::cerr << "Usage: niklang <file.nl> (-t | -p | -c | --emit-ir | -r | -o <output>)\n"
                 "       niklang --version\n"
                 "  -t        print tokens\n"
                 "  -p        print the syntax tree\n"
                 "  -c        check names and types\n"
                 "  --emit-ir print LLVM IR\n"
                 "  -r        build and run\n"
                 "  -o <exe>  build an executable\n";
    return 1;
}

#ifdef _WIN32
#include <windows.h>

// The narrow argv is in the ANSI code page, which cannot hold Cyrillic; ask for the UTF-16 command line instead.
static std::vector<std::string> commandLine()
{
    int count = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count);
    std::vector<std::string> args;
    for (int i = 0; i < count; ++i)
    {
        int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
        std::string text(size > 0 ? size - 1 : 0, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, text.data(), size, nullptr, nullptr);
        args.push_back(text);
    }
    LocalFree(wide);
    return args;
}
#else
static std::vector<std::string> commandLine(int argc, char *argv[])
{
    return std::vector<std::string>(argv, argv + argc);
}
#endif

int main(int argc, char *argv[])
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    std::vector<std::string> args = commandLine();
    argc = static_cast<int>(args.size());
    (void)argv;
#else
    std::vector<std::string> args = commandLine(argc, argv);
#endif
    if (argc == 2 && args[1] == "--version")
    {
        std::cout << "niklang " NIKLANG_VERSION "\n";
        return 0;
    }
    std::string flag = argc >= 3 ? args[2] : "";
    bool known = flag == "-t" || flag == "-p" || flag == "-c" || flag == "--emit-ir" || flag == "-r" ||
                 (flag == "-o" && argc >= 4);
    if (!known)
        return usage();

    std::string path = args[1];
    if (flag == "-t" || flag == "-p")
    {
        std::ifstream file(pathFromUtf8(path), std::ios::binary);
        if (!file)
        {
            std::cerr << "Cannot open " << path << "\n";
            return 1;
        }
        std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

        std::vector<Token> tokens = tokenize(source);
        std::vector<Diagnostic> lexErrors;
        for (const Token &token : tokens)
        {
            if (flag == "-t")
                std::cout << token.line << ':' << token.col << ' ' << kindName(token.kind) << ' ' << token.text << '\n';
            if (token.kind == TokenKind::Error)
                lexErrors.push_back({token.line, token.col, token.text, ""});
        }
        if (!lexErrors.empty())
            return report(path, lexErrors);
        if (flag == "-t")
            return 0;

        ParseResult result = parse(tokens);
        if (!result.errors.empty())
            return report(path, result.errors);
        dump(result.program, std::cout);
        return 0;
    }

    LoadResult loaded = loadProject(path);
    if (!loaded.errors.empty())
        return report(path, loaded.errors);
    std::vector<Diagnostic> semaErrors = analyze(loaded.project);
    if (!semaErrors.empty())
        return report(path, semaErrors);
    if (flag == "-c")
        return 0;

    std::string ir = generate(loaded.project);
    if (flag == "--emit-ir")
    {
        std::cout << ir;
        return 0;
    }

    std::filesystem::path exe =
        flag == "-o" ? pathFromUtf8(args[3]) : temporaryExecutable(utf8Of(pathFromUtf8(path).stem()));
    if (!buildExecutable(ir, exe))
        return 1;
    if (flag == "-o")
        return 0;

    int exitCode = runExecutable(exe);
    std::error_code ignored;
    std::filesystem::remove(exe, ignored);
    return exitCode;
}
