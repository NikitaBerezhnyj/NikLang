#pragma once
#include <vector>

#include "ast.hpp"
#include "diag.hpp"

struct ParseResult
{
    Program program;
    std::vector<Diagnostic> errors;
};

ParseResult parse(const std::vector<Token> &tokens);
