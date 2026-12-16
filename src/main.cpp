#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "lexer.hpp"

int main(int argc, char *argv[])
{
    if (argc < 3 || std::string(argv[2]) != "-t")
    {
        std::cerr << "Usage: niklang <file.nl> -t\n";
        return 1;
    }

    std::ifstream file(argv[1], std::ios::binary);
    if (!file)
    {
        std::cerr << "Cannot open " << argv[1] << "\n";
        return 1;
    }
    std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    bool failed = false;
    for (const Token &token : tokenize(source))
    {
        std::cout << token.line << ':' << token.col << ' ' << kindName(token.kind) << ' ' << token.text << '\n';
        failed = failed || token.kind == TokenKind::Error;
    }
    return failed ? 1 : 0;
}
