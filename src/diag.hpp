#pragma once
#include <string>

struct Diagnostic
{
    int line;
    int col;
    std::string message;
    std::string file; // empty means the file given on the command line
};
