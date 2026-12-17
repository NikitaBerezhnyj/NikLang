#include "loader.hpp"

#include "pathutil.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>

#include "lexer.hpp"
#include "parser.hpp"

namespace fs = std::filesystem;

namespace
{

struct StdSource
{
    const char *name;
    const char *text;
};

const StdSource stdSources[] = {
#include "std_sources.inc"
};

bool isFilePath(const std::string &specifier)
{
    return specifier.rfind("./", 0) == 0 || specifier.rfind("../", 0) == 0;
}

class Loader
{
  public:
    LoadResult run(const std::string &entryPath)
    {
        std::string source;
        if (!readFile(pathFromUtf8(entryPath), source))
        {
            errors_.push_back({0, 0, "Cannot open " + entryPath, entryPath});
            return {std::move(project_), std::move(errors_)};
        }
        fs::path entry = pathFromUtf8(entryPath);
        loadModule(utf8Of(fs::weakly_canonical(entry)), entryPath, entry.parent_path(), source, true);
        return {std::move(project_), std::move(errors_)};
    }

  private:
    Project project_;
    std::vector<Diagnostic> errors_;
    std::vector<std::pair<std::string, std::string>> stack_; // id and display name of the modules being loaded
    std::unordered_map<std::string, int> loaded_;

    static bool readFile(const fs::path &path, std::string &out)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
            return false;
        out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        return true;
    }

    void fail(const std::string &file, int line, int col, std::string message)
    {
        errors_.push_back({line, col, std::move(message), file});
    }

    struct Resolved
    {
        std::string id;
        std::string display;
        fs::path dir; // where relative imports of this module start; empty for the standard library
        std::string source;
    };

    bool resolve(const std::string &specifier, const fs::path &fromDir, bool fromStd, const Stmt &at,
                 const std::string &file, Resolved &out)
    {
        if (!isFilePath(specifier))
        {
            for (const StdSource &lib : stdSources)
                if (specifier == lib.name)
                {
                    out = {"std:" + specifier, "<" + specifier + ">", {}, lib.text};
                    return true;
                }
            fail(file, at.line, at.col, "there is no library '" + specifier + "'");
            return false;
        }
        if (fromStd)
        {
            fail(file, at.line, at.col, "a library cannot import files by path");
            return false;
        }
        fs::path path = (fromDir / pathFromUtf8(specifier)).lexically_normal();
        if (!readFile(path, out.source))
        {
            fail(file, at.line, at.col, "cannot open '" + specifier + "'");
            return false;
        }
        out.id = utf8Of(fs::weakly_canonical(path));
        out.display = genericUtf8Of(path);
        out.dir = path.parent_path();
        return true;
    }

    void loadModule(const std::string &id, const std::string &display, const fs::path &dir, const std::string &source,
                    bool isMain)
    {
        bool fromStd = id.rfind("std:", 0) == 0;
        stack_.push_back({id, display});

        std::vector<Token> tokens = tokenize(source);
        size_t before = errors_.size();
        for (const Token &token : tokens)
            if (token.kind == TokenKind::Error)
                fail(display, token.line, token.col, token.text);
        Program program;
        if (errors_.size() == before)
        {
            ParseResult parsed = parse(tokens);
            for (Diagnostic &d : parsed.errors)
            {
                d.file = display;
                errors_.push_back(std::move(d));
            }
            program = std::move(parsed.program);
        }

        for (StmtPtr &item : program.items)
        {
            if (auto *import = std::get_if<ImportDecl>(&item->node))
                import->module = loadImport(*import, *item, dir, fromStd, display);
            else if (!isMain && !isDeclaration(*item))
                fail(display, item->line, item->col,
                     "statements are only allowed in the main file, move this into a function");
        }

        stack_.pop_back();
        // Starts with a digit so it can never equal a name written in source.
        std::string prefix = isMain ? "" : std::to_string(project_.modules.size()) + ".";
        loaded_[id] = static_cast<int>(project_.modules.size());
        project_.modules.push_back({display, prefix, std::move(program), isMain});
    }

    static bool isDeclaration(const Stmt &s)
    {
        return std::holds_alternative<FuncDecl>(s.node) || std::holds_alternative<ClassDecl>(s.node) ||
               std::holds_alternative<EnumDecl>(s.node) || std::holds_alternative<VarDecl>(s.node);
    }

    int loadImport(const ImportDecl &import, const Stmt &at, const fs::path &dir, bool fromStd, const std::string &file)
    {
        Resolved target;
        if (!resolve(import.from, dir, fromStd, at, file, target))
            return -1;
        for (size_t i = 0; i < stack_.size(); ++i)
            if (stack_[i].first == target.id)
            {
                std::string cycle;
                for (size_t j = i; j < stack_.size(); ++j)
                    cycle += stack_[j].second + " -> ";
                fail(file, at.line, at.col, "import cycle: " + cycle + target.display);
                return -1;
            }
        auto known = loaded_.find(target.id);
        if (known != loaded_.end())
            return known->second;
        loadModule(target.id, target.display, target.dir, target.source, false);
        return loaded_.at(target.id);
    }
};

} // namespace

LoadResult loadProject(const std::string &entryPath)
{
    return Loader().run(entryPath);
}
