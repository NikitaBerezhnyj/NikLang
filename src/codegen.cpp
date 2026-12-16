#include "codegen.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <unordered_map>

namespace
{

const char *header = R"(declare void @nl_print_int(i64)
declare void @nl_print_float(double)
declare void @nl_print_bool(i32)
declare void @nl_print_char(i32)
declare void @nl_print_str(ptr)
declare void @nl_print_newline()
declare ptr @nl_input()
declare i64 @nl_to_int(ptr)
declare double @nl_to_float(ptr)
declare ptr @nl_int_to_str(i64)
declare ptr @nl_float_to_str(double)
declare ptr @nl_bool_to_str(i32)
declare ptr @nl_char_to_str(i32)
declare i32 @nl_str_eq(ptr, ptr)
declare ptr @nl_str_concat(ptr, ptr)
declare i64 @nl_str_len(ptr)
declare ptr @nl_substring(ptr, i64, i64)
declare i64 @nl_index_of(ptr, ptr)
declare ptr @nl_repeat(ptr, i64)

)";

const char *llvmType(Type type)
{
    switch (type.kind)
    {
    case TypeKind::Int:
        return "i64";
    case TypeKind::Float:
        return "double";
    case TypeKind::Bool:
        return "i1";
    case TypeKind::Char:
        return "i8";
    case TypeKind::String:
    case TypeKind::Array:
    case TypeKind::List:
        return "ptr";
    default:
        return "void";
    }
}

// LLVM accepts doubles written as the hex of their bit pattern, which avoids any decimal rounding question.
std::string floatConst(double value)
{
    uint64_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    char buffer[24];
    std::snprintf(buffer, sizeof buffer, "0x%016llX", static_cast<unsigned long long>(bits));
    return buffer;
}

std::string zeroValue(Type type, const std::string &emptyString)
{
    switch (type.kind)
    {
    case TypeKind::Float:
        return "0.0";
    case TypeKind::Bool:
        return "false";
    case TypeKind::String:
        return emptyString;
    default:
        return "0";
    }
}

std::string escapeBytes(const std::string &text)
{
    std::string out;
    for (unsigned char c : text)
    {
        if (c >= 32 && c < 127 && c != '"' && c != '\\')
        {
            out += static_cast<char>(c);
        }
        else
        {
            char buffer[8];
            std::snprintf(buffer, sizeof buffer, "\\%02X", c);
            out += buffer;
        }
    }
    return out;
}

std::string arith(TokenKind op, Type type, const std::string &a, const std::string &b)
{
    bool f = type == Type::Float;
    const char *name = "add";
    switch (op)
    {
    case TokenKind::Plus:
        name = f ? "fadd" : "add";
        break;
    case TokenKind::Minus:
        name = f ? "fsub" : "sub";
        break;
    case TokenKind::Star:
        name = f ? "fmul" : "mul";
        break;
    case TokenKind::Slash:
        name = f ? "fdiv" : "sdiv";
        break;
    case TokenKind::Percent:
        name = "srem";
        break;
    default:
        break;
    }
    return std::string(name) + " " + llvmType(type) + " " + a + ", " + b;
}

std::string compare(TokenKind op, Type type, const std::string &a, const std::string &b)
{
    bool f = type == Type::Float;
    const char *pred = "eq";
    switch (op)
    {
    case TokenKind::Lt:
        pred = f ? "olt" : "slt";
        break;
    case TokenKind::Gt:
        pred = f ? "ogt" : "sgt";
        break;
    case TokenKind::Le:
        pred = f ? "ole" : "sle";
        break;
    case TokenKind::Ge:
        pred = f ? "oge" : "sge";
        break;
    case TokenKind::Eq:
        pred = f ? "oeq" : "eq";
        break;
    case TokenKind::NotEq:
        pred = f ? "une" : "ne";
        break;
    default:
        break;
    }
    return std::string(f ? "fcmp " : "icmp ") + pred + " " + llvmType(type) + " " + a + ", " + b;
}

TokenKind baseOp(TokenKind compound)
{
    switch (compound)
    {
    case TokenKind::PlusAssign:
        return TokenKind::Plus;
    case TokenKind::MinusAssign:
        return TokenKind::Minus;
    case TokenKind::StarAssign:
        return TokenKind::Star;
    default:
        return TokenKind::Slash;
    }
}

struct Var
{
    std::string ptr;
    Type type;
};

// Where break and continue jump to inside the innermost loop.
struct Loop
{
    std::string breakTo;
    std::string continueTo;
};

// The function being written: its own temporaries, labels and the entry block's allocas.
struct Fn
{
    std::string allocas;
    std::string body;
    int temps = 0;
    int labels = 0;
    int vars = 0;
    std::string current = "entry";
    bool terminated = false;
    Type ret = Type::Void;
};

class Generator
{
  public:
    explicit Generator(const Program &program) : program_(program) {}

    std::string run()
    {
        Fn mainFn;
        fn_ = &mainFn;
        scopes_.emplace_back();
        for (const StmtPtr &item : program_.items)
            genStmt(*item);
        terminate("ret i32 0");

        std::ostringstream out;
        out << header << strings_ << "\n" << globals_ << "\n" << functions_;
        out << "define i32 @main() {\nentry:\n" << mainFn.allocas << mainFn.body << "}\n";
        return out.str();
    }

  private:
    const Program &program_;
    Fn *fn_ = nullptr;
    std::vector<std::unordered_map<std::string, Var>> scopes_;
    std::vector<Loop> loops_;
    std::unordered_map<std::string, std::string> stringIds_;
    std::string strings_;
    std::string globals_;
    std::string functions_;

    std::string temp() { return "%t" + std::to_string(fn_->temps++); }
    std::string label(const std::string &base) { return base + "." + std::to_string(fn_->labels++); }

    void startBlock(const std::string &name)
    {
        fn_->body += name + ":\n";
        fn_->current = name;
        fn_->terminated = false;
    }

    // Code after a return lands in a fresh block nobody jumps to, so the IR stays well-formed.
    void ensureOpen()
    {
        if (fn_->terminated)
            startBlock(label("dead"));
    }

    void line(const std::string &text)
    {
        ensureOpen();
        fn_->body += "  " + text + "\n";
    }

    void terminate(const std::string &text)
    {
        line(text);
        fn_->terminated = true;
    }

    void branchTo(const std::string &target)
    {
        if (!fn_->terminated)
            terminate("br label %" + target);
    }

    std::string emit(const std::string &instruction)
    {
        std::string result = temp();
        line(result + " = " + instruction);
        return result;
    }

    std::string stringConstant(const std::string &text)
    {
        auto it = stringIds_.find(text);
        if (it != stringIds_.end())
            return it->second;
        std::string id = "@.str." + std::to_string(stringIds_.size());
        strings_ += id + " = private unnamed_addr constant [" + std::to_string(text.size() + 1) + " x i8] c\"" +
                    escapeBytes(text) + "\\00\"\n";
        stringIds_[text] = id;
        return id;
    }

    std::string zero(Type type) { return zeroValue(type, type == Type::String ? stringConstant("") : ""); }

    const Var &lookup(const std::string &name) const
    {
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope)
        {
            auto it = scope->find(name);
            if (it != scope->end())
                return it->second;
        }
        static const Var missing{"", Type::Error};
        return missing;
    }

    std::string convert(const std::string &value, Type from, Type to)
    {
        if (from == Type::Int && to == Type::Float)
            return emit("sitofp i64 " + value + " to double");
        return value;
    }

    // value empty: a global keeps its static zero, a local is explicitly zeroed
    void declare(const std::string &name, Type type, const std::string &value)
    {
        std::string store = value;
        std::string ptr;
        if (scopes_.size() == 1)
        {
            ptr = "@nl." + name;
            globals_ += ptr + " = global " + llvmType(type) + " " + zero(type) + "\n";
        }
        else
        {
            ptr = "%v." + name + "." + std::to_string(fn_->vars++);
            fn_->allocas += "  " + ptr + " = alloca " + llvmType(type) + "\n";
            if (store.empty())
                store = zero(type);
        }
        scopes_.back()[name] = {ptr, type};
        if (!store.empty())
            line(std::string("store ") + llvmType(type) + " " + store + ", ptr " + ptr);
    }

    void genBlock(const Block &block)
    {
        scopes_.emplace_back();
        for (const StmtPtr &s : block.stmts)
            genStmt(*s);
        scopes_.pop_back();
    }

    void genStmt(const Stmt &s)
    {
        std::visit([&](const auto &node) { stmt(node); }, s.node);
    }

    void stmt(const VarDecl &n)
    {
        std::string value = n.init ? convert(genExpr(*n.init), n.init->type, n.type) : "";
        declare(n.name, n.type, value);
    }

    void stmt(const ExprStmt &n) { genExpr(*n.expr); }

    void stmt(const If &n)
    {
        std::string end = label("if.end");
        for (size_t i = 0; i < n.branches.size(); ++i)
        {
            const IfBranch &branch = n.branches[i];
            std::string cond = genExpr(*branch.cond);
            std::string thenLabel = label("if.then");
            bool lastWithoutElse = i + 1 == n.branches.size() && !n.otherwise;
            std::string elseLabel = lastWithoutElse ? end : label("if.else");
            terminate("br i1 " + cond + ", label %" + thenLabel + ", label %" + elseLabel);
            startBlock(thenLabel);
            genBlock(branch.body);
            branchTo(end);
            if (elseLabel != end)
                startBlock(elseLabel);
        }
        if (n.otherwise)
        {
            genBlock(*n.otherwise);
            branchTo(end);
        }
        startBlock(end);
    }

    void stmt(const While &n)
    {
        std::string condLabel = label("while.cond");
        std::string bodyLabel = label("while.body");
        std::string endLabel = label("while.end");
        branchTo(condLabel);
        startBlock(condLabel);
        terminate("br i1 " + genExpr(*n.cond) + ", label %" + bodyLabel + ", label %" + endLabel);
        startBlock(bodyLabel);
        loops_.push_back({endLabel, condLabel});
        genBlock(n.body);
        loops_.pop_back();
        branchTo(condLabel);
        startBlock(endLabel);
    }

    void stmt(const For &n)
    {
        scopes_.emplace_back();
        if (n.init)
            genStmt(*n.init);
        std::string condLabel = label("for.cond");
        std::string bodyLabel = label("for.body");
        std::string stepLabel = label("for.step");
        std::string endLabel = label("for.end");
        branchTo(condLabel);
        startBlock(condLabel);
        if (n.cond)
            terminate("br i1 " + genExpr(*n.cond) + ", label %" + bodyLabel + ", label %" + endLabel);
        else
            terminate("br label %" + bodyLabel);
        startBlock(bodyLabel);
        loops_.push_back({endLabel, stepLabel});
        genBlock(n.body);
        loops_.pop_back();
        branchTo(stepLabel);
        startBlock(stepLabel);
        if (n.step)
            genExpr(*n.step);
        branchTo(condLabel);
        startBlock(endLabel);
        scopes_.pop_back();
    }

    void stmt(const Break &) { terminate("br label %" + loops_.back().breakTo); }

    void stmt(const Continue &) { terminate("br label %" + loops_.back().continueTo); }

    void stmt(const Return &n)
    {
        if (n.value)
        {
            std::string value = convert(genExpr(*n.value), n.value->type, fn_->ret);
            terminate(std::string("ret ") + llvmType(fn_->ret) + " " + value);
        }
        else
        {
            terminate("ret void");
        }
    }

    void stmt(const Block &n) { genBlock(n); }

    void stmt(const FuncDecl &n)
    {
        Fn local;
        local.ret = n.ret;
        Fn *saved = fn_;
        fn_ = &local;
        scopes_.emplace_back();

        std::string params;
        for (const Param &p : n.params)
            params += std::string(params.empty() ? "" : ", ") + llvmType(p.type) + " %" + p.name + ".arg";
        for (const Param &p : n.params)
            declare(p.name, p.type, "%" + p.name + ".arg");
        for (const StmtPtr &s : n.body.stmts)
            genStmt(*s);
        if (!local.terminated)
            terminate(n.ret == Type::Void ? "ret void" : "unreachable");

        scopes_.pop_back();
        functions_ += std::string("define ") + llvmType(n.ret) + " @nl." + n.name + "(" + params + ") {\nentry:\n" +
                      local.allocas + local.body + "}\n\n";
        fn_ = saved;
    }

    std::string genExpr(const Expr &e)
    {
        return std::visit([&](const auto &node) { return val(node, e); }, e.node);
    }

    std::string val(const IntLit &n, const Expr &) { return std::to_string(n.value); }
    std::string val(const FloatLit &n, const Expr &) { return floatConst(n.value); }
    std::string val(const StringLit &n, const Expr &) { return stringConstant(n.value); }
    std::string val(const CharLit &n, const Expr &) { return std::to_string(static_cast<unsigned char>(n.value)); }
    std::string val(const BoolLit &n, const Expr &) { return n.value ? "true" : "false"; }

    std::string val(const Template &n, const Expr &)
    {
        if (n.parts.empty())
            return stringConstant("");
        std::string result = toStr(genExpr(*n.parts[0]), n.parts[0]->type);
        for (size_t i = 1; i < n.parts.size(); ++i)
        {
            std::string next = toStr(genExpr(*n.parts[i]), n.parts[i]->type);
            result = emit("call ptr @nl_str_concat(ptr " + result + ", ptr " + next + ")");
        }
        return result;
    }

    std::string val(const Ident &n, const Expr &)
    {
        const Var &var = lookup(n.name);
        return emit(std::string("load ") + llvmType(var.type) + ", ptr " + var.ptr);
    }

    std::string val(const Unary &n, const Expr &e)
    {
        std::string operand = genExpr(*n.operand);
        if (n.op == TokenKind::Bang)
            return emit("xor i1 " + operand + ", true");
        if (e.type == Type::Float)
            return emit("fneg double " + operand);
        return emit("sub i64 0, " + operand);
    }

    std::string val(const Binary &n, const Expr &e)
    {
        if (n.op == TokenKind::AndAnd || n.op == TokenKind::OrOr)
            return shortCircuit(n);

        std::string l = genExpr(*n.lhs);
        std::string r = genExpr(*n.rhs);
        Type lt = n.lhs->type;
        Type rt = n.rhs->type;
        if (e.type == Type::String)
            return emit("call ptr @nl_str_concat(ptr " + l + ", ptr " + r + ")");
        bool isCompare = e.type == Type::Bool;
        Type opType = isCompare ? (lt == rt ? lt : Type::Float) : e.type;
        l = convert(l, lt, opType);
        r = convert(r, rt, opType);

        if (!isCompare)
            return emit(arith(n.op, opType, l, r));
        if (opType == Type::String)
        {
            std::string equal = emit("call i32 @nl_str_eq(ptr " + l + ", ptr " + r + ")");
            return emit(std::string("icmp ") + (n.op == TokenKind::Eq ? "ne" : "eq") + " i32 " + equal + ", 0");
        }
        return emit(compare(n.op, opType, l, r));
    }

    // a && b: b is evaluated only when a is true. a || b: only when a is false. phi picks the result by the path taken.
    std::string shortCircuit(const Binary &n)
    {
        bool isAnd = n.op == TokenKind::AndAnd;
        std::string l = genExpr(*n.lhs);
        std::string lhsBlock = fn_->current;
        std::string rhsLabel = label(isAnd ? "and.rhs" : "or.rhs");
        std::string endLabel = label(isAnd ? "and.end" : "or.end");
        terminate("br i1 " + l + ", label %" + (isAnd ? rhsLabel : endLabel) + ", label %" +
                  (isAnd ? endLabel : rhsLabel));
        startBlock(rhsLabel);
        std::string r = genExpr(*n.rhs);
        std::string rhsBlock = fn_->current;
        terminate("br label %" + endLabel);
        startBlock(endLabel);
        return emit(std::string("phi i1 [ ") + (isAnd ? "false" : "true") + ", %" + lhsBlock + " ], [ " + r + ", %" +
                    rhsBlock + " ]");
    }

    std::string val(const Assign &n, const Expr &)
    {
        const Var &var = lookup(n.target);
        std::string value = convert(genExpr(*n.value), n.value->type, var.type);
        if (n.op != TokenKind::Assign)
        {
            std::string old = emit(std::string("load ") + llvmType(var.type) + ", ptr " + var.ptr);
            value = var.type == Type::String ? emit("call ptr @nl_str_concat(ptr " + old + ", ptr " + value + ")")
                                             : emit(arith(baseOp(n.op), var.type, old, value));
        }
        line(std::string("store ") + llvmType(var.type) + " " + value + ", ptr " + var.ptr);
        return value;
    }

    std::string val(const IncDec &n, const Expr &)
    {
        const Var &var = lookup(n.target);
        std::string old = emit(std::string("load ") + llvmType(var.type) + ", ptr " + var.ptr);
        std::string one = var.type == Type::Float ? "1.0" : "1";
        TokenKind op = n.op == TokenKind::PlusPlus ? TokenKind::Plus : TokenKind::Minus;
        std::string updated = emit(arith(op, var.type, old, one));
        line(std::string("store ") + llvmType(var.type) + " " + updated + ", ptr " + var.ptr);
        return old;
    }

    std::string val(const Call &n, const Expr &e)
    {
        if (n.callee == "print")
            return genPrint(n);
        if (n.callee == "toString")
            return genToString(*n.args[0]);
        if (n.callee == "input")
            return emit("call ptr @nl_input()");
        if (n.callee == "toInt")
            return emit("call i64 @nl_to_int(ptr " + genExpr(*n.args[0]) + ")");
        if (n.callee == "len")
            return emit("call i64 @nl_str_len(ptr " + genExpr(*n.args[0]) + ")");
        if (n.callee == "substring")
        {
            std::string s = genExpr(*n.args[0]);
            std::string from = genExpr(*n.args[1]);
            return emit("call ptr @nl_substring(ptr " + s + ", i64 " + from + ", i64 " + genExpr(*n.args[2]) + ")");
        }
        if (n.callee == "indexOf")
        {
            std::string s = genExpr(*n.args[0]);
            return emit("call i64 @nl_index_of(ptr " + s + ", ptr " + genExpr(*n.args[1]) + ")");
        }
        if (n.callee == "repeat")
        {
            std::string s = genExpr(*n.args[0]);
            return emit("call ptr @nl_repeat(ptr " + s + ", i64 " + genExpr(*n.args[1]) + ")");
        }
        if (n.callee == "toFloat")
            return emit("call double @nl_to_float(ptr " + genExpr(*n.args[0]) + ")");
        return genUserCall(n, e);
    }

    std::string genUserCall(const Call &n, const Expr &e)
    {
        const FuncDecl *target = nullptr;
        for (const StmtPtr &item : program_.items)
            if (auto *f = std::get_if<FuncDecl>(&item->node); f && f->name == n.callee)
                target = f;

        std::string args;
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            Type paramType = target->params[i].type;
            std::string value = convert(genExpr(*n.args[i]), n.args[i]->type, paramType);
            args += std::string(i ? ", " : "") + llvmType(paramType) + " " + value;
        }
        std::string call = std::string("call ") + llvmType(e.type) + " @nl." + n.callee + "(" + args + ")";
        if (e.type == Type::Void)
        {
            line(call);
            return "";
        }
        return emit(call);
    }

    std::string genPrint(const Call &n)
    {
        for (const ExprPtr &arg : n.args)
        {
            std::string v = genExpr(*arg);
            switch (arg->type.kind)
            {
            case TypeKind::Int:
                line("call void @nl_print_int(i64 " + v + ")");
                break;
            case TypeKind::Float:
                line("call void @nl_print_float(double " + v + ")");
                break;
            case TypeKind::Bool:
                line("call void @nl_print_bool(i32 " + emit("zext i1 " + v + " to i32") + ")");
                break;
            case TypeKind::Char:
                line("call void @nl_print_char(i32 " + emit("zext i8 " + v + " to i32") + ")");
                break;
            default:
                line("call void @nl_print_str(ptr " + v + ")");
            }
        }
        line("call void @nl_print_newline()");
        return "";
    }

    std::string genToString(const Expr &arg) { return toStr(genExpr(arg), arg.type); }

    std::string toStr(const std::string &v, Type type)
    {
        switch (type.kind)
        {
        case TypeKind::Int:
            return emit("call ptr @nl_int_to_str(i64 " + v + ")");
        case TypeKind::Float:
            return emit("call ptr @nl_float_to_str(double " + v + ")");
        case TypeKind::Bool:
            return emit("call ptr @nl_bool_to_str(i32 " + emit("zext i1 " + v + " to i32") + ")");
        case TypeKind::Char:
            return emit("call ptr @nl_char_to_str(i32 " + emit("zext i8 " + v + " to i32") + ")");
        default:
            return v;
        }
    }
};

} // namespace

std::string generate(const Program &program)
{
    return Generator(program).run();
}
