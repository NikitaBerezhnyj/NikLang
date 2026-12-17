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
    List,  // growable, int[]
    Class, // a user-defined class, held by reference
    Struct, // a user-defined struct, a value stored where it is declared and copied on assignment
    Enum,  // a user-defined enum, stored as the number of the chosen name
    Null   // the type of the `null` literal
};

struct Type
{
    TypeKind kind = TypeKind::Error;
    std::shared_ptr<const Type> elem; // element type of Array and List
    long long length = 0;             // Array only
    std::string name;                 // Class only
    bool nullable = false;            // T?: may hold null

    static const Type Int, Float, Bool, String, Char, Void, Error, Null;
    static Type array(Type elem, long long length);
    static Type list(Type elem);
    static Type classType(std::string name);
    static Type structType(std::string name);
    static Type enumType(std::string name);

    bool operator==(const Type &other) const;
    Type withNullable(bool value) const
    {
        Type copy = *this;
        copy.nullable = value;
        return copy;
    }
};

// Who may use a class member: Private is the class itself, Protected adds its subclasses.
enum class Access
{
    Private,
    Protected,
    Public
};

std::string typeName(const Type &type);
std::string typeNameWithoutMark(const Type &type);
const char *accessName(Access access);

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
    int32_t value;
};
struct BoolLit
{
    bool value;
};
struct Ident
{
    std::string name;
    std::string symbol; // set by sema for an imported constant: the program-wide name of its global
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
struct NullLit
{
};
struct Member // a field read or write: base.name
{
    ExprPtr base;
    std::string name;
    int enumValue = -1;    // set by sema when this is Color.Red: the number of the name
    bool optional = false; // base?.name: null when the base is null
    std::string staticSymbol; // set by sema when this is Class.field of a static field: its program-wide name
};
struct FieldInit
{
    std::string name;
    ExprPtr value;
    int line;
    int col;
};
struct ClassLit // Point { x: 1, y: 2 }
{
    std::string name;
    std::vector<FieldInit> fields;
};
struct SuperCall // super(1, 2) inside a constructor: runs the constructor of the base class
{
    std::vector<ExprPtr> args;
    int ctor = 0; // which constructor of the base class, set by sema
};
struct New // new Point(1, 2)
{
    std::string name;
    std::vector<ExprPtr> args;
    int ctor = 0; // which constructor of the class, set by sema
};
// For a method call `a.push(x)` the receiver is args[0] and method is set.
struct Call
{
    std::string callee;
    std::vector<ExprPtr> args;
    bool method = false;
    bool isSuper = false;  // super.name(...): the receiver is `this`, the base class method is called directly
    std::string symbol;    // set by sema for a user function: its program-wide name; for super calls, the class
    bool optional = false; // receiver?.name(...): null when the receiver is null
};

struct SwitchValueArm
{
    std::vector<ExprPtr> patterns; // empty for the `default` arm
    bool isElse = false;
    ExprPtr value;
};
// var s = switch (x) { case 1: "one", case 2, 3: "few", default: "many" };
struct SwitchExpr
{
    ExprPtr subject;
    std::vector<SwitchValueArm> arms;
};

struct Expr
{
    std::variant<IntLit, FloatLit, StringLit, CharLit, BoolLit, Ident, Unary, Binary, Assign, IncDec, Template,
                 ArrayLit, Index, NullLit, Member, ClassLit, New, SuperCall, Call, SwitchExpr>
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
    bool exported = false;
    bool isAuto = false; // `var x = ...`: sema fills in type from the initializer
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
struct SwitchArm
{
    std::vector<ExprPtr> patterns; // empty for the `else` arm
    bool isElse = false;
    Block body;
};
struct Switch
{
    ExprPtr subject;
    std::vector<SwitchArm> arms;
    bool exhaustive = false; // set by sema: an `else` arm, or every name of an enum is covered
};
struct Throw
{
    ExprPtr value; // a string or an object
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
    std::vector<CatchClause> handlers; // tried in order, the first whose type fits takes the error
    std::optional<Block> finallyBody;
};
struct Param
{
    Type type;
    std::string name;
    Access access = Access::Private; // fields only
    bool isFinal = false;            // fields only: set in the constructor or the class literal, never later
};
struct FuncDecl
{
    std::string name;
    std::vector<Param> params;
    Type ret;
    Block body;
    bool exported = false;
    bool isExtern = false;           // a C function declared without a body
    Access access = Access::Private; // methods only
    bool isOverride = false;
    bool isFinal = false;    // cannot be overridden
    bool isStatic = false;   // belongs to the class: called as Class.name(...), has no `this`
    bool isAbstract = false; // an interface or abstract class method: a signature without a body
};

struct StaticField // static int count = 0;  one variable shared by the class, read as Class.count
{
    Param field;
    ExprPtr init; // null means the zero value of the type
};

struct ClassDecl
{
    std::string name;
    std::vector<Param> fields;
    std::vector<StaticField> staticFields;
    std::vector<FuncDecl> methods;
    std::vector<FuncDecl> constructors;  // chosen by the types of the arguments
    std::string base;                    // `extends`, program-wide after sema
    std::vector<std::string> interfaces; // `implements`, program-wide after sema
    bool isInterface = false;
    bool isStruct = false;
    bool isAbstract = false; // cannot be created, may have abstract methods
    bool isFinal = false;    // cannot be extended
    bool exported = false;
};
struct EnumDecl
{
    std::string name;
    std::vector<std::string> members;
    bool exported = false;
};
struct ImportDecl
{
    std::vector<std::string> names;
    std::vector<std::string> locals; // the name each import goes by in this file, `a as b` gives b
    std::string from;
    int module = -1; // index in Project::modules, set by the loader
};

struct Stmt
{
    std::variant<VarDecl, ExprStmt, If, While, For, Return, Break, Continue, Throw, Try, Block, Switch, FuncDecl,
                 ClassDecl, EnumDecl, ImportDecl>
        node;
    int line;
    int col;
};

struct Program
{
    std::vector<StmtPtr> items;
};

// One source file. Names declared in it are prefixed with `prefix` program-wide ("" for the main file).
struct Module
{
    std::string path;
    std::string prefix;
    Program program;
    bool isMain = false;
};

// Every file of a build, each module after the modules it imports and the main file last.
struct Project
{
    std::vector<Module> modules;
};

void dump(const Program &program, std::ostream &out);
