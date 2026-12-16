#pragma once
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "lexer.hpp"

enum class TypeKind
{
    Int,
    Float,
    Bool,
    String,
    Char,
    Void,
    Error, // result of an expression that already produced a diagnostic
    Array, // fixed length, int[3]
    List   // growable, int[]
};

struct Type
{
    TypeKind kind = TypeKind::Error;
    std::shared_ptr<const Type> elem; // element type of Array and List
    long long length = 0;             // Array only

    static const Type Int, Float, Bool, String, Char, Void, Error;
    static Type array(Type elem, long long length);
    static Type list(Type elem);

    bool operator==(const Type &other) const;
};

std::string typeName(const Type &type);

struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

struct IntLit
{
    long long value;
};
struct FloatLit
{
    double value;
};
struct StringLit
{
    std::string value;
};
struct CharLit
{
    char value;
};
struct BoolLit
{
    bool value;
};
struct Ident
{
    std::string name;
};
struct Unary
{
    TokenKind op;
    ExprPtr operand;
};
struct Binary
{
    TokenKind op;
    ExprPtr lhs;
    ExprPtr rhs;
};
struct Assign
{
    TokenKind op;
    ExprPtr target; // Ident or Index
    ExprPtr value;
};
struct IncDec
{
    TokenKind op;
    ExprPtr target; // Ident or Index
};
struct ArrayLit
{
    std::vector<ExprPtr> elems;
};
struct Index
{
    ExprPtr base;
    ExprPtr index;
};
// `text ${expr} text`: the parts are joined as strings; text parts are StringLit nodes.
struct Template
{
    std::vector<ExprPtr> parts;
};
// For a method call `a.push(x)` the receiver is args[0] and method is set.
struct Call
{
    std::string callee;
    std::vector<ExprPtr> args;
    bool method = false;
};

struct Expr
{
    std::variant<IntLit, FloatLit, StringLit, CharLit, BoolLit, Ident, Unary, Binary, Assign, IncDec, Template,
                 ArrayLit, Index, Call>
        node;
    int line;
    int col;
    Type type = Type::Error; // filled in by sema
};

struct Stmt;
using StmtPtr = std::unique_ptr<Stmt>;

struct Block
{
    std::vector<StmtPtr> stmts;
};
struct VarDecl
{
    Type type;
    std::string name;
    ExprPtr init; // null means the zero value of the type
    bool isConst = false;
};
struct ExprStmt
{
    ExprPtr expr;
};
struct IfBranch
{
    ExprPtr cond;
    Block body;
};
struct If
{
    std::vector<IfBranch> branches; // the `if` followed by every `elif`
    std::optional<Block> otherwise;
};
struct While
{
    ExprPtr cond;
    Block body;
};
struct For
{
    StmtPtr init; // VarDecl, ExprStmt or null
    ExprPtr cond; // null means "always true"
    ExprPtr step;
    Block body;
};
struct Return
{
    ExprPtr value; // null for a bare `return;`
};
struct Break
{
};
struct Continue
{
};
struct Throw
{
    ExprPtr value; // a string
};
struct CatchClause
{
    Type type;
    std::string name;
    Block body;
};
struct Try
{
    Block body;
    std::optional<CatchClause> handler;
    std::optional<Block> finallyBody;
};
struct Param
{
    Type type;
    std::string name;
};
struct FuncDecl
{
    std::string name;
    std::vector<Param> params;
    Type ret;
    Block body;
};

struct Stmt
{
    std::variant<VarDecl, ExprStmt, If, While, For, Return, Break, Continue, Throw, Try, Block, FuncDecl> node;
    int line;
    int col;
};

struct Program
{
    std::vector<StmtPtr> items;
};

void dump(const Program &program, std::ostream &out);
