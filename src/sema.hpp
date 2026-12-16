#pragma once
#include <vector>

#include "ast.hpp"
#include "diag.hpp"

// Checks names and types and fills in Expr::type. Returns every error found.
std::vector<Diagnostic> analyze(Project &project);
