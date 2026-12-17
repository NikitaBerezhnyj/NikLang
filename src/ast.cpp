#include "ast.hpp"

#include "utf8.hpp"

#include <ostream>
#include <sstream>

const char *accessName(Access access)
{
    return access == Access::Public ? "public" : access == Access::Protected ? "protected" : "private";
}

const Type Type::Int{TypeKind::Int, nullptr, 0, ""};
const Type Type::Float{TypeKind::Float, nullptr, 0, ""};
const Type Type::Bool{TypeKind::Bool, nullptr, 0, ""};
const Type Type::String{TypeKind::String, nullptr, 0, ""};
const Type Type::Char{TypeKind::Char, nullptr, 0, ""};
const Type Type::Void{TypeKind::Void, nullptr, 0, ""};
const Type Type::Error{TypeKind::Error, nullptr, 0, ""};
const Type Type::Null{TypeKind::Null, nullptr, 0, ""};

Type Type::array(Type elem, long long length)
{
    return {TypeKind::Array, std::make_shared<const Type>(std::move(elem)), length, ""};
}

Type Type::list(Type elem)
{
    return {TypeKind::List, std::make_shared<const Type>(std::move(elem)), 0, ""};
}

Type Type::classType(std::string name)
{
    return {TypeKind::Class, nullptr, 0, std::move(name)};
}

Type Type::structType(std::string name)
{
    return {TypeKind::Struct, nullptr, 0, std::move(name)};
}

Type Type::enumType(std::string name)
{
    return {TypeKind::Enum, nullptr, 0, std::move(name)};
}

bool Type::operator==(const Type &other) const
{
    if (kind != other.kind || nullable != other.nullable)
        return false;
    if (kind == TypeKind::Array)
        return length == other.length && *elem == *other.elem;
    if (kind == TypeKind::List)
        return *elem == *other.elem;
    if (kind == TypeKind::Class || kind == TypeKind::Enum || kind == TypeKind::Struct)
        return name == other.name;
    return true;
}

std::string typeName(const Type &type)
{
    std::string name = typeNameWithoutMark(type);
    return type.nullable && type.kind != TypeKind::Array && type.kind != TypeKind::List ? name + "?" : name;
}

std::string typeNameWithoutMark(const Type &type)
{
    switch (type.kind)
    {
    case TypeKind::Int:
        return "int";
    case TypeKind::Float:
        return "float";
    case TypeKind::Bool:
        return "bool";
    case TypeKind::String:
        return "string";
    case TypeKind::Char:
        return "char";
    case TypeKind::Void:
        return "void";
    case TypeKind::Error:
        return "<error>";
    case TypeKind::Null:
        return "null";
    case TypeKind::Class:
    case TypeKind::Struct:
    case TypeKind::Enum:
        return type.name.substr(type.name.rfind('.') + 1);
    case TypeKind::Array:
    case TypeKind::List:
    {
        // The leftmost bracket is the outermost: int[2][] is an array of two lists.
        std::string brackets;
        const Type *t = &type;
        for (; t->kind == TypeKind::Array || t->kind == TypeKind::List; t = t->elem.get())
            brackets += (t->kind == TypeKind::Array ? "[" + std::to_string(t->length) + "]" : "[]") +
                        std::string(t->nullable ? "?" : "");
        return typeName(*t) + brackets;
    }
    }
    return "?";
}

namespace
{

std::string str(const Expr &e);

std::string str(const IntLit &n)
{
    return std::to_string(n.value);
}
std::string str(const FloatLit &n)
{
    std::ostringstream s;
    s << n.value;
    return s.str();
}
std::string str(const StringLit &n)
{
    return "\"" + n.value + "\"";
}
std::string str(const CharLit &n)
{
    std::string text = "'";
    appendUtf8(text, n.value);
    return text + "'";
}
std::string str(const BoolLit &n)
{
    return n.value ? "true" : "false";
}
std::string str(const Ident &n)
{
    return n.name;
}
std::string str(const Unary &n)
{
    return "(" + std::string(operatorText(n.op)) + " " + str(*n.operand) + ")";
}
std::string str(const Binary &n)
{
    return "(" + std::string(operatorText(n.op)) + " " + str(*n.lhs) + " " + str(*n.rhs) + ")";
}
std::string str(const Assign &n)
{
    return "(" + std::string(operatorText(n.op)) + " " + str(*n.target) + " " + str(*n.value) + ")";
}
std::string str(const IncDec &n)
{
    return "(" + str(*n.target) + std::string(operatorText(n.op)) + ")";
}
std::string str(const ArrayLit &n)
{
    std::string s = "(list";
    for (const ExprPtr &elem : n.elems)
        s += " " + str(*elem);
    return s + ")";
}
std::string str(const NullLit &)
{
    return "null";
}
std::string str(const Member &n)
{
    return std::string(n.optional ? "(?. " : "(. ") + str(*n.base) + " " + n.name + ")";
}
std::string str(const ClassLit &n)
{
    std::string s = "(new " + n.name;
    for (const FieldInit &field : n.fields)
        s += " " + field.name + ": " + str(*field.value);
    return s + ")";
}
std::string str(const New &n)
{
    std::string s = "(construct " + n.name;
    for (const ExprPtr &arg : n.args)
        s += " " + str(*arg);
    return s + ")";
}
std::string str(const SuperCall &n)
{
    std::string s = "(super";
    for (const ExprPtr &arg : n.args)
        s += " " + str(*arg);
    return s + ")";
}
std::string str(const Index &n)
{
    return "(index " + str(*n.base) + " " + str(*n.index) + ")";
}
std::string str(const Template &n)
{
    std::string s = "(template";
    for (const ExprPtr &part : n.parts)
        s += " " + str(*part);
    return s + ")";
}
std::string str(const SwitchExpr &n)
{
    std::string s = "(switch " + str(*n.subject);
    for (const SwitchValueArm &arm : n.arms)
    {
        s += arm.isElse ? " (default" : " (case";
        for (const ExprPtr &pattern : arm.patterns)
            s += " " + str(*pattern);
        s += ": " + str(*arm.value) + ")";
    }
    return s + ")";
}
std::string str(const Call &n)
{
    std::string s = (n.isSuper    ? "(super-method "
                     : n.optional ? "(optional-method "
                     : n.method   ? "(method "
                                  : "(call ") +
                    n.callee;
    for (const ExprPtr &arg : n.args)
        s += " " + str(*arg);
    return s + ")";
}
std::string str(const Expr &e)
{
    return std::visit([](const auto &n) { return str(n); }, e.node);
}

class Printer
{
  public:
    explicit Printer(std::ostream &out) : out_(out) {}

    void stmt(const Stmt &s, int depth)
    {
        std::visit([&](const auto &n) { print(n, depth); }, s.node);
    }

    void block(const Block &b, int depth)
    {
        for (const StmtPtr &s : b.stmts)
            stmt(*s, depth);
    }

  private:
    std::ostream &out_;

    std::ostream &line(int depth)
    {
        for (int i = 0; i < depth; ++i)
            out_ << "  ";
        return out_;
    }

    std::string inlineStmt(const Stmt *s)
    {
        if (!s)
            return "";
        std::ostringstream tmp;
        Printer(tmp).stmt(*s, 0);
        std::string text = tmp.str();
        text.pop_back();
        return text;
    }

    void print(const VarDecl &n, int d)
    {
        line(d) << (n.exported ? "export " : "") << (n.isConst ? "const " : "var ")
                << (n.isAuto ? "auto" : typeName(n.type)) << ' ' << n.name << (n.init ? " = " + str(*n.init) : "")
                << '\n';
    }
    void print(const ExprStmt &n, int d) { line(d) << "expr " << str(*n.expr) << '\n'; }
    void print(const If &n, int d)
    {
        for (size_t i = 0; i < n.branches.size(); ++i)
        {
            line(d) << (i == 0 ? "if " : "elif ") << str(*n.branches[i].cond) << '\n';
            block(n.branches[i].body, d + 1);
        }
        if (n.otherwise)
        {
            line(d) << "else\n";
            block(*n.otherwise, d + 1);
        }
    }
    void print(const Switch &n, int d)
    {
        line(d) << "switch " << str(*n.subject) << '\n';
        for (const SwitchArm &arm : n.arms)
        {
            std::string head = arm.isElse ? "default" : "case " + str(*arm.patterns[0]);
            for (size_t i = 1; i < arm.patterns.size(); ++i)
                head += ", " + str(*arm.patterns[i]);
            line(d + 1) << head << ":\n";
            block(arm.body, d + 2);
        }
    }
    void print(const While &n, int d)
    {
        line(d) << "while " << str(*n.cond) << '\n';
        block(n.body, d + 1);
    }
    void print(const For &n, int d)
    {
        line(d) << "for init=[" << inlineStmt(n.init.get()) << "] cond=[" << (n.cond ? str(*n.cond) : "") << "] step=["
                << (n.step ? str(*n.step) : "") << "]\n";
        block(n.body, d + 1);
    }
    void print(const Return &n, int d) { line(d) << "return" << (n.value ? " " + str(*n.value) : "") << '\n'; }
    void print(const Throw &n, int d) { line(d) << "throw " << str(*n.value) << '\n'; }
    void print(const Try &n, int d)
    {
        line(d) << "try\n";
        block(n.body, d + 1);
        for (const CatchClause &clause : n.handlers)
        {
            line(d) << "catch " << typeName(clause.type) << ' ' << clause.name << '\n';
            block(clause.body, d + 1);
        }
        if (n.finallyBody)
        {
            line(d) << "finally\n";
            block(*n.finallyBody, d + 1);
        }
    }
    void print(const Break &, int d) { line(d) << "break\n"; }
    void print(const Continue &, int d) { line(d) << "continue\n"; }
    void print(const Block &n, int d)
    {
        line(d) << "block\n";
        block(n, d + 1);
    }
    void print(const ImportDecl &n, int d)
    {
        line(d) << "import {";
        for (size_t i = 0; i < n.names.size(); ++i)
            out_ << (i ? ", " : "") << n.names[i] << (n.locals[i] != n.names[i] ? " as " + n.locals[i] : "");
        out_ << "} from \"" << n.from << "\"\n";
    }
    void print(const EnumDecl &n, int d)
    {
        line(d) << (n.exported ? "export " : "") << "enum " << n.name << " {";
        for (size_t i = 0; i < n.members.size(); ++i)
            out_ << (i ? ", " : " ") << n.members[i];
        out_ << " }\n";
    }
    void print(const ClassDecl &n, int d)
    {
        line(d) << (n.exported ? "export " : "") << (n.isAbstract ? "abstract " : "") << (n.isFinal ? "final " : "")
                << (n.isInterface ? "interface " : n.isStruct ? "struct " : "class ") << n.name;
        if (!n.base.empty())
            out_ << " extends " << n.base;
        for (size_t i = 0; i < n.interfaces.size(); ++i)
            out_ << (i ? ", " : n.isInterface ? " extends " : " implements ") << n.interfaces[i];
        out_ << '\n';
        for (const Param &field : n.fields)
            line(d + 1) << "field " << accessName(field.access) << (field.isFinal ? " final " : " ")
                        << typeName(field.type) << ' ' << field.name << '\n';
        for (const StaticField &field : n.staticFields)
            line(d + 1) << "static field " << accessName(field.field.access) << (field.field.isFinal ? " final " : " ")
                        << typeName(field.field.type) << ' ' << field.field.name
                        << (field.init ? " = " + str(*field.init) : "") << '\n';
        for (const FuncDecl &ctor : n.constructors)
            print(ctor, d + 1);
        for (const FuncDecl &method : n.methods)
            print(method, d + 1, !n.isInterface);
    }
    void print(const FuncDecl &n, int d, bool showAbstract = true)
    {
        line(d) << (n.exported ? "export " : "") << (n.isExtern ? "extern " : "") << (n.isOverride ? "override " : "")
                << (n.isStatic ? "static " : "") << (n.isFinal ? "final " : "") << (n.isAbstract && showAbstract ? "abstract " : "") << "func " << n.name << '(';
        for (size_t i = 0; i < n.params.size(); ++i)
            out_ << (i ? ", " : "") << typeName(n.params[i].type) << ' ' << n.params[i].name;
        out_ << ") -> " << typeName(n.ret) << '\n';
        block(n.body, d + 1);
    }
};

} // namespace

void dump(const Program &program, std::ostream &out)
{
    Printer printer(out);
    for (const StmtPtr &item : program.items)
        printer.stmt(*item, 0);
}
