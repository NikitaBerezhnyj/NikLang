#pragma once
#include <string>
#include <vector>

#include "ast.hpp"
#include "diag.hpp"

struct LoadResult
{
    Project project;
    std::vector<Diagnostic> errors;
};

// Reads the main file and, following every import, the files and standard library modules it needs.
LoadResult loadProject(const std::string &entryPath);
