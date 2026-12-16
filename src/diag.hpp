#pragma once
#include <string>

struct Diagnostic
{
    int line;
    int col;
    std::string message;
};
