#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "lexer.hpp"
#include "parser.hpp"
#include "sema.hpp"

static int report(const std::string &file, const std::vector<Diagnostic> &errors)
{
    for (const Diagnostic &d : errors)
        std::cerr << file << ':' << d.line << ':' << d.col << ": error: " << d.message << '\n';
    return 1;
}

int main(int argc, char *argv[])
{
    std::string flag = argc >= 3 ? argv[2] : "";
    if (argc < 3 || (flag != "-t" && flag != "-p" && flag != "-c"))
    {
        std::cerr << "Usage: niklang <file.nl> (-t | -p | -c)\n";
        return 1;
    }

    std::string path = argv[1];
    std::ifstream file(path, std::ios::binary);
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
            lexErrors.push_back({token.line, token.col, token.text});
    }
    if (!lexErrors.empty())
        return report(path, lexErrors);
    if (flag == "-t")
        return 0;

    ParseResult result = parse(tokens);
    if (!result.errors.empty())
        return report(path, result.errors);
    if (flag == "-p")
    {
        dump(result.program, std::cout);
        return 0;
    }

    std::vector<Diagnostic> semaErrors = analyze(result.program);
    return semaErrors.empty() ? 0 : report(path, semaErrors);
}
