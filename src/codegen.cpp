#include "codegen.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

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
declare i64 @nl_str_cmp(ptr, ptr)
declare ptr @nl_str_concat(ptr, ptr)
declare i64 @nl_str_len(ptr)
declare ptr @nl_substring(ptr, i64, i64)
declare i64 @nl_index_of(ptr, ptr)
declare ptr @nl_repeat(ptr, i64)
@nl_error = external global ptr
@nl_error_tag = external global i64
@nl_class_names = external global ptr
declare void @nl_uncaught()
@nl_stack_limit = external global i64
declare void @nl_gc_init(ptr, ptr, i64)
declare void @nl_gc()
declare i64 @nl_memory_used()
declare ptr @llvm.frameaddress.p0(i32)
declare { i64, i1 } @llvm.sadd.with.overflow.i64(i64, i64)
declare { i64, i1 } @llvm.ssub.with.overflow.i64(i64, i64)
declare { i64, i1 } @llvm.smul.with.overflow.i64(i64, i64)
declare ptr @nl_box(i64)
declare ptr @nl_object_new(i64, i64)
declare ptr @nl_list_new(i64, i64, i64)
declare ptr @nl_elem(ptr, i64)
declare i64 @nl_list_len(ptr)
declare ptr @nl_list_push(ptr)
declare ptr @nl_list_pop(ptr)
declare ptr @nl_list_to_str(ptr)
declare i32 @nl_str_at(ptr, i64)

)";

// Slots of 8 bytes in a struct, its type tag included, by program-wide name. A struct value is an array of that many
// i64, laid out exactly like an object so that a copy on the heap can stand in for it.
std::unordered_map<std::string, int> structSlots;

std::string llvmType(Type type)
{
    if (type.nullable)
        return "ptr"; // a reference may be null; a nullable number is a pointer to a one-slot box
    switch (type.kind)
    {
    case TypeKind::Struct:
        return "[" + std::to_string(structSlots.at(type.name)) + " x i64]";
    case TypeKind::Int:
    case TypeKind::Enum:
        return "i64";
    case TypeKind::Float:
        return "double";
    case TypeKind::Bool:
        return "i1";
    case TypeKind::Char:
        return "i32";
    case TypeKind::String:
    case TypeKind::Array:
    case TypeKind::List:
    case TypeKind::Class:
    case TypeKind::Null:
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

bool isAggregate(const Type &type)
{
    return (type.kind == TypeKind::Array || type.kind == TypeKind::List) && !type.nullable;
}

// Numbers, booleans, characters and enum values: T? for these is boxed, for every other type it is the same pointer.
bool isValueKind(const Type &type)
{
    return type.kind == TypeKind::Int || type.kind == TypeKind::Float || type.kind == TypeKind::Bool ||
           type.kind == TypeKind::Char || type.kind == TypeKind::Enum || type.kind == TypeKind::Struct;
}

bool isStructValue(const Type &type)
{
    return type.kind == TypeKind::Struct && !type.nullable;
}

// How many 8-byte slots a value of this type takes inside an object, a struct or a list.
int slotsOf(const Type &type)
{
    return isStructValue(type) ? structSlots.at(type.name) : 1;
}

bool isBoxed(const Type &type)
{
    return type.nullable && isValueKind(type);
}

// Tag the runtime uses to print list elements; aggregates carry their own header.
int elemKind(const Type &type)
{
    if (type.nullable)
        return 10 + elemKind(type.withNullable(false)); // the slot holds a pointer to the value, or null
    switch (type.kind)
    {
    case TypeKind::Int:
    case TypeKind::Enum:
        return 0;
    case TypeKind::Float:
        return 1;
    case TypeKind::Bool:
        return 2;
    case TypeKind::Char:
        return 3;
    case TypeKind::String:
        return 4;
    default:
        return 5;
    }
}

int elemSize(const Type &type)
{
    if (isStructValue(type))
        return 8 * slotsOf(type);
    if (type.nullable)
        return 8;
    return type.kind == TypeKind::Bool ? 1 : type.kind == TypeKind::Char ? 4 : 8;
}

std::string zeroValue(Type type, const std::string &emptyString)
{
    if (type.nullable)
        return "null";
    switch (type.kind)
    {
    case TypeKind::Float:
        return "0.0";
    case TypeKind::Bool:
        return "false";
    case TypeKind::String:
        return emptyString;
    case TypeKind::Class:
    case TypeKind::Null:
        return "null";
    case TypeKind::Struct:
        return "zeroinitializer";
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
    bool holdsAddress = false; // `this` in a struct method: ptr is a slot holding the address of the struct
};

// Where break and continue jump to inside the innermost loop.
struct Loop
{
    std::string breakTo;
    std::string continueTo;
    size_t finallyDepth; // finally blocks entered since this loop began run before a jump out of it
};

// A `finally` body that must run on every way out of its try statement.
struct FinallyFrame
{
    const Block *body = nullptr;
    size_t handlerDepth = 0; // handlers_ size outside the try, where the finally body itself runs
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
    bool propagates = false; // some call may fail, so the function needs its `propagate` block
    Type ret = Type::Void;
};

class Generator
{
  public:
    explicit Generator(const Project &project) : project_(project)
    {
        for (const Module &mod : project.modules)
            for (const StmtPtr &item : mod.program.items)
            {
                if (auto *en = std::get_if<EnumDecl>(&item->node))
                    enums_[mod.prefix + en->name] = en;
                else if (auto *cls = std::get_if<ClassDecl>(&item->node))
                {
                    classes_[mod.prefix + cls->name] = {cls, static_cast<int>(classesByTag_.size())};
                    classesByTag_.push_back(mod.prefix + cls->name);
                    for (const FuncDecl &method : cls->methods)
                        if (method.isStatic)
                            functions_by_symbol_[mod.prefix + cls->name + "." + method.name] = &method;
                }
                else if (auto *func = std::get_if<FuncDecl>(&item->node))
                    functions_by_symbol_[mod.prefix + func->name] = func;
            }
        structSlots.clear();
        for (const auto &entry : classes_)
            if (entry.second.decl->isStruct)
                computeSlots(entry.first);
    }

    int computeSlots(const std::string &name)
    {
        if (auto known = structSlots.find(name); known != structSlots.end())
            return known->second;
        int total = 1;
        for (const Param &field : classes_.at(name).decl->fields)
            total += isStructValue(field.type) ? computeSlots(field.type.name) : 1;
        return structSlots[name] = total;
    }

    std::string run()
    {
        Fn mainFn;
        fn_ = &mainFn;
        mainFn_ = &mainFn;
        for (const Module &mod : project_.modules)
        {
            prefix_ = mod.prefix;
            scopes_.clear();
            scopes_.emplace_back();
            for (const StmtPtr &item : mod.program.items)
                genStmt(*item);
        }
        terminate("ret i32 0");
        std::string names;
        for (size_t t = 0; t < classesByTag_.size(); ++t)
            names += std::string(t ? ", " : "") + "ptr " +
                     stringConstant(classesByTag_[t].substr(classesByTag_[t].rfind('.') + 1));
        globals_ +=
            "@nl.classnames = private constant [" + std::to_string(classesByTag_.size()) + " x ptr] [" + names + "]\n";
        globalInit_ = "  store ptr @nl.classnames, ptr @nl_class_names\n" + globalInit_;
        std::string roots;
        for (const std::string &name : pointerGlobals_)
            roots += std::string(roots.empty() ? "" : ", ") + "ptr " + name;
        globals_ +=
            "@nl.roots = private constant [" + std::to_string(pointerGlobals_.size()) + " x ptr] [" + roots + "]\n";
        globalInit_ = "  %frame = call ptr @llvm.frameaddress.p0(i32 0)\n  call void @nl_gc_init(ptr %frame, ptr "
                      "@nl.roots, i64 " +
                      std::to_string(pointerGlobals_.size()) + ")\n" + globalInit_;
        if (mainFn.propagates)
            mainFn.body += "propagate:\n  call void @nl_uncaught()\n  ret i32 1\n";

        std::ostringstream out;
        out << header << strings_ << "\n" << globals_ << "\n" << functions_ << dispatchTables();
        out << "define i32 @main() {\nentry:\n" << mainFn.allocas << globalInit_ << mainFn.body << "}\n";
        return out.str();
    }

  private:
    const Project &project_;
    std::string prefix_; // of the module being generated
    std::unordered_map<std::string, const FuncDecl *> functions_by_symbol_;
    std::unordered_set<std::string> externs_;
    Fn *fn_ = nullptr;
    Fn *mainFn_ = nullptr; // the code of the top level, as opposed to the function being generated
    std::vector<std::unordered_map<std::string, Var>> scopes_;
    struct ClassInfo
    {
        const ClassDecl *decl;
        int tag;
    };
    std::unordered_map<std::string, ClassInfo> classes_;
    std::unordered_map<std::string, const EnumDecl *> enums_;
    std::unordered_set<std::string> enumTables_; // enums whose name table has been emitted
    std::vector<std::string> classesByTag_;
    std::set<std::pair<std::string, std::string>>
        dispatched_;           // (declaring class or interface, method) called virtually
    std::string currentClass_; // program-wide name while its methods are generated
    std::vector<Loop> loops_;
    std::vector<std::string> handlers_; // labels of the active catch / finally-unwind blocks, innermost last
    std::vector<FinallyFrame> finallies_;
    std::unordered_map<std::string, std::string> stringIds_;
    std::string strings_;
    std::string globals_;
    std::vector<std::string> pointerGlobals_; // globals the collector must treat as roots
    std::string globalInit_; // allocates global arrays and lists before the first top-level statement runs
    std::string functions_;
    std::unordered_map<std::string, int> zeroConstructors_;
    std::unordered_set<std::string> zeroStructs_;
    int globalInits_ = 0;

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

    // Where a failing call jumps: the function-level block that returns to the caller with the error still set.
    std::string handler()
    {
        if (!handlers_.empty())
            return handlers_.back();
        fn_->propagates = true;
        return "propagate";
    }

    // Emits the finally bodies from the innermost down to index `downTo`, each as if outside its own try.
    void runFinallies(size_t downTo)
    {
        std::vector<std::string> savedHandlers = handlers_;
        std::vector<FinallyFrame> savedFinallies = finallies_;
        for (size_t i = savedFinallies.size(); i-- > downTo;)
        {
            handlers_.resize(savedFinallies[i].handlerDepth);
            finallies_.resize(i);
            genBlock(*savedFinallies[i].body);
        }
        handlers_ = savedHandlers;
        finallies_ = savedFinallies;
    }

    void raiseConstant(const std::string &message)
    {
        line("store ptr " + stringConstant(message) + ", ptr @nl_error");
        line("store i64 -1, ptr @nl_error_tag");
        terminate("br label %" + handler());
    }

    // a op b on i64 through LLVM's checked intrinsics; a result that does not fit raises "integer overflow"
    // Runaway recursion becomes a catchable error: every function compares its frame with the limit set at startup.
    void genStackCheck()
    {
        std::string frame = emit("call ptr @llvm.frameaddress.p0(i32 0)");
        std::string address = emit("ptrtoint ptr " + frame + " to i64");
        std::string low = emit("icmp ult i64 " + address + ", " + emit("load i64, ptr @nl_stack_limit"));
        std::string fail = label("stack.overflow");
        std::string ok = label("stack.ok");
        terminate("br i1 " + low + ", label %" + fail + ", label %" + ok);
        startBlock(fail);
        raiseConstant("stack overflow");
        startBlock(ok);
    }

    std::string checkedArith(const char *intrinsic, const std::string &a, const std::string &b)
    {
        std::string pair = emit(std::string("call { i64, i1 } @llvm.") + intrinsic + ".with.overflow.i64(i64 " + a +
                                ", i64 " + b + ")");
        std::string overflowed = emit("extractvalue { i64, i1 } " + pair + ", 1");
        std::string fail = label("overflow");
        std::string ok = label("overflow.ok");
        terminate("br i1 " + overflowed + ", label %" + fail + ", label %" + ok);
        startBlock(fail);
        raiseConstant("integer overflow");
        startBlock(ok);
        return emit("extractvalue { i64, i1 } " + pair + ", 0");
    }

    std::string genArith(TokenKind op, Type type, const std::string &a, const std::string &b)
    {
        if (type == Type::Int && op == TokenKind::Plus)
            return checkedArith("sadd", a, b);
        if (type == Type::Int && op == TokenKind::Minus)
            return checkedArith("ssub", a, b);
        if (type == Type::Int && op == TokenKind::Star)
            return checkedArith("smul", a, b);
        if (type == Type::Int && (op == TokenKind::Slash || op == TokenKind::Percent))
        {
            std::string isZero = emit("icmp eq i64 " + b + ", 0");
            std::string fail = label("div.zero");
            std::string ok = label("div.ok");
            terminate("br i1 " + isZero + ", label %" + fail + ", label %" + ok);
            startBlock(fail);
            raiseConstant("division by zero");
            startBlock(ok);
            // INT_MIN / -1 does not fit and would trap the processor
            std::string isMin = emit("icmp eq i64 " + a + ", -9223372036854775808");
            std::string isMinusOne = emit("icmp eq i64 " + b + ", -1");
            std::string both = emit("and i1 " + isMin + ", " + isMinusOne);
            std::string overflow = label("div.overflow");
            std::string fine = label("div.fine");
            terminate("br i1 " + both + ", label %" + overflow + ", label %" + fine);
            startBlock(overflow);
            raiseConstant("integer overflow");
            startBlock(fine);
        }
        return emit(arith(op, type, a, b));
    }

    void checkError()
    {
        std::string failed = emit("icmp ne ptr " + emit("load ptr, ptr @nl_error") + ", null");
        std::string ok = label("ok");
        terminate("br i1 " + failed + ", label %" + handler() + ", label %" + ok);
        startBlock(ok);
    }

    // A call into the runtime that can raise an error.
    std::string emitChecked(const std::string &instruction)
    {
        std::string result = emit(instruction);
        checkError();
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

    // Initializer text of a global: aggregates start as null and are allocated by globalInit_.
    std::string staticZero(Type type)
    {
        if (isAggregate(type))
            return "null";
        return zeroValue(type, type == Type::String ? stringConstant("") : "");
    }

    // True when the zero value of the type is not all zero bits: strings must be empty and lists must exist.
    bool needsFill(const Type &type) const
    {
        if (type.nullable)
            return false;
        if (type.kind == TypeKind::String || isAggregate(type))
            return true;
        if (type.kind == TypeKind::Struct)
            for (const Param &field : classes_.at(type.name).decl->fields)
                if (needsFill(field.type))
                    return true;
        return false;
    }

    std::string zero(Type type)
    {
        if (isAggregate(type))
            return emit(zeroConstructor(type));
        if (isStructValue(type) && needsFill(type))
            return emit(zeroStructCall(type));
        return staticZero(type);
    }

    // A function that builds the zero value of a struct whose strings and lists need filling.
    std::string zeroStructCall(const Type &type)
    {
        std::string symbol = "@nl.zero.struct." + type.name;
        if (zeroStructs_.insert(type.name).second)
        {
            Fn local;
            Fn *saved = fn_;
            fn_ = &local;
            std::string slot = emit("alloca " + llvmType(type));
            line("store " + llvmType(type) + " zeroinitializer, ptr " + slot);
            for (const Param *field : allFields(type.name))
                if (needsFill(field->type))
                {
                    std::string at = emit("getelementptr i8, ptr " + slot + ", i64 " +
                                          std::to_string(fieldOffset(type.name, field->name)));
                    line("store " + llvmType(field->type) + " " + zero(field->type) + ", ptr " + at);
                }
            std::string value = emit("load " + llvmType(type) + ", ptr " + slot);
            terminate("ret " + llvmType(type) + " " + value);
            functions_ += "define " + llvmType(type) + " " + symbol + "() {\nentry:\n" + local.allocas + local.body +
                          "}\n\n";
            fn_ = saved;
        }
        return "call " + llvmType(type) + " " + symbol + "()";
    }

    // The call that builds a fresh zero value of an array or list type. Arrays of strings or of
    // other aggregates need every slot filled, which a generated helper function does in a loop.
    std::string zeroConstructor(const Type &type)
    {
        const Type &elem = *type.elem;
        long long length = type.kind == TypeKind::Array ? type.length : 0;
        std::string shape = std::to_string(length) + ", i64 " + std::to_string(elemSize(elem)) + ", i64 " +
                            std::to_string(elemKind(elem));
        bool fillNeeded = type.kind == TypeKind::Array && needsFill(elem);
        if (!fillNeeded)
            return "call ptr @nl_list_new(i64 " + shape + ")";

        std::string name = typeName(type);
        auto known = zeroConstructors_.find(name);
        if (known == zeroConstructors_.end())
        {
            int id = static_cast<int>(zeroConstructors_.size());
            known = zeroConstructors_.emplace(name, id).first;
            bool isString = elem.kind == TypeKind::String;
            std::string fill = isString ? "" : "  %z = " + (isStructValue(elem) ? zeroStructCall(elem) : zeroConstructor(elem)) + "\n";
            std::string zeroPtr = isString ? stringConstant("") : "%z";
            std::string fn = "define ptr @nl.zero." + std::to_string(id) +
                             "() {\nentry:\n  %l = call ptr @nl_list_new(i64 " + shape +
                             ")\n  br label %loop\nloop:\n  %i = phi i64 [ 0, %entry ], [ %next, %body ]\n" +
                             "  %c = icmp slt i64 %i, " + std::to_string(length) +
                             "\n  br i1 %c, label %body, label %done\nbody:\n" + fill +
                             "  %p = call ptr @nl_elem(ptr %l, i64 %i)\n  store " + llvmType(elem) + " " + zeroPtr + ", ptr %p\n" +
                             "  %next = add i64 %i, 1\n  br label %loop\ndone:\n  ret ptr %l\n}\n\n";
            functions_ += fn;
        }
        return "call ptr @nl.zero." + std::to_string(known->second) + "()";
    }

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
        if (isStructValue(from) && to.kind == TypeKind::Class)
            return box(value, from);
        if (isBoxed(to) && !from.nullable && from.kind != TypeKind::Null)
            return box(convert(value, from, to.withNullable(false)), to.withNullable(false));
        return value;
    }

    // A nullable number lives in a heap block of one 8-byte slot; null means absent.
    std::string box(const std::string &value, const Type &type)
    {
        if (type.kind == TypeKind::Struct)
        {
            // A heap copy shaped like an object, so it can be used as a nullable struct or through an interface.
            std::string object = emit("call ptr @nl_object_new(i64 " + std::to_string(8 * slotsOf(type)) + ", i64 " +
                                      std::to_string(classes_.at(type.name).tag) + ")");
            line("store " + llvmType(type) + " " + value + ", ptr " + object);
            line("store i64 " + std::to_string(classes_.at(type.name).tag) + ", ptr " + object);
            return object;
        }
        std::string bits = value;
        if (type.kind == TypeKind::Float)
            bits = emit("bitcast double " + value + " to i64");
        else if (type.kind == TypeKind::Bool)
            bits = emit("zext i1 " + value + " to i64");
        else if (type.kind == TypeKind::Char)
            bits = emit("zext i32 " + value + " to i64");
        return emit("call ptr @nl_box(i64 " + bits + ")");
    }

    std::string unbox(const std::string &boxed, const Type &type)
    {
        if (!isValueKind(type))
            return boxed;
        if (type.kind == TypeKind::Struct)
            return emit("load " + llvmType(type) + ", ptr " + boxed);
        std::string bits = emit("load i64, ptr " + boxed);
        if (type.kind == TypeKind::Float)
            return emit("bitcast i64 " + bits + " to double");
        if (type.kind == TypeKind::Bool)
            return emit("trunc i64 " + bits + " to i1");
        if (type.kind == TypeKind::Char)
            return emit("trunc i64 " + bits + " to i32");
        return bits;
    }

    // Runs `body` only when `receiver` is not null and yields its value as a nullable, or null.
    std::string optionalChain(const std::string &receiver, const Type &inner, const std::function<std::string()> &body)
    {
        bool hasValue = inner != Type::Void;
        std::string isNull = emit("icmp eq ptr " + receiver + ", null");
        std::string some = label("opt.some"), none = label("opt.null"), end = label("opt.end");
        terminate("br i1 " + isNull + ", label %" + none + ", label %" + some);
        startBlock(some);
        std::string value = body();
        if (hasValue && isValueKind(inner) && !inner.nullable)
            value = box(value, inner);
        std::string someBlock = fn_->current;
        terminate("br label %" + end);
        startBlock(none);
        terminate("br label %" + end);
        startBlock(end);
        return hasValue ? emit("phi ptr [ " + value + ", %" + someBlock + " ], [ null, %" + none + " ]") : "";
    }

    // value empty: a global keeps its static zero, a local is explicitly zeroed
    void declare(const std::string &name, Type type, const std::string &value)
    {
        std::string store = value;
        std::string ptr;
        if (scopes_.size() == 1)
        {
            ptr = "@nl." + prefix_ + name;
            globals_ += ptr + " = global " + llvmType(type) + " " + staticZero(type) + "\n";
            globals_ += ptr + ".init = global i1 false\n";
            if (std::string(llvmType(type)) == "ptr")
                pointerGlobals_.push_back(ptr);
            if (isStructValue(type))
            {
                for (int slot = 0; slot < slotsOf(type); ++slot)
                    pointerGlobals_.push_back("getelementptr inbounds (" + llvmType(type) + ", ptr " + ptr +
                                              ", i64 0, i64 " + std::to_string(slot) + ")");
                if (store.empty() && needsFill(type))
                    store = zero(type);
            }
            if (isAggregate(type))
            {
                std::string made = "%gi." + std::to_string(globalInits_++);
                globalInit_ +=
                    "  " + made + " = " + zeroConstructor(type) + "\n  store ptr " + made + ", ptr " + ptr + "\n";
            }
        }
        else
        {
            ptr = "%v." + name + "." + std::to_string(fn_->vars++);
            fn_->allocas += "  " + ptr + " = alloca " + llvmType(type) + "\n";
            if (store.empty())
                store = zero(type);
        }
        scopes_.back()[name] = {ptr, type};
        if (scopes_.size() == 1 && fn_ == mainFn_)
            line("store i1 true, ptr " + ptr + ".init");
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

    std::string matchesAny(const std::vector<ExprPtr> &patterns, const std::string &subject, const Type &type)
    {
        std::string any;
        for (const ExprPtr &pattern : patterns)
        {
            std::string value = genExpr(*pattern);
            std::string same = type == Type::String
                                   ? emit(compare(TokenKind::Eq, Type::Int,
                                                  emit("call i64 @nl_str_cmp(ptr " + subject + ", ptr " + value + ")"), "0"))
                                   : emit(compare(TokenKind::Eq, type, subject, value));
            any = any.empty() ? same : emit("or i1 " + any + ", " + same);
        }
        return any;
    }

    std::string val(const SwitchExpr &n, const Expr &e)
    {
        std::string subject = genExpr(*n.subject);
        Type type = n.subject->type;
        std::string slot = "%sw." + std::to_string(fn_->vars++);
        fn_->allocas += "  " + slot + " = alloca " + llvmType(e.type) + "\n";
        std::string endLabel = label("switch.end");
        for (const SwitchValueArm &arm : n.arms)
        {
            std::string bodyLabel = label("switch.arm");
            std::string nextLabel = label("switch.next");
            if (arm.isElse)
                branchTo(bodyLabel);
            else
                terminate("br i1 " + matchesAny(arm.patterns, subject, type) + ", label %" + bodyLabel + ", label %" +
                          nextLabel);
            startBlock(bodyLabel);
            line(std::string("store ") + llvmType(e.type) + " " +
                 convert(genExpr(*arm.value), arm.value->type, e.type) + ", ptr " + slot);
            branchTo(endLabel);
            startBlock(nextLabel);
        }
        terminate("unreachable");
        startBlock(endLabel);
        return emit(std::string("load ") + llvmType(e.type) + ", ptr " + slot);
    }

    void stmt(const Switch &n)
    {
        std::string subject = genExpr(*n.subject);
        Type type = n.subject->type;
        std::string endLabel = label("switch.end");
        for (const SwitchArm &arm : n.arms)
        {
            std::string bodyLabel = label("switch.arm");
            std::string nextLabel = label("switch.next");
            if (arm.isElse)
                branchTo(bodyLabel);
            else
                terminate("br i1 " + matchesAny(arm.patterns, subject, type) + ", label %" + bodyLabel + ", label %" +
                          nextLabel);
            startBlock(bodyLabel);
            genBlock(arm.body);
            branchTo(endLabel);
            startBlock(nextLabel);
        }
        branchTo(endLabel);
        startBlock(endLabel);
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
        loops_.push_back({endLabel, condLabel, finallies_.size()});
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
        loops_.push_back({endLabel, stepLabel, finallies_.size()});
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

    void stmt(const Break &)
    {
        runFinallies(loops_.back().finallyDepth);
        terminate("br label %" + loops_.back().breakTo);
    }

    void stmt(const Continue &)
    {
        runFinallies(loops_.back().finallyDepth);
        terminate("br label %" + loops_.back().continueTo);
    }

    void stmt(const Throw &n)
    {
        std::string value = genExpr(*n.value);
        if (n.value->type != Type::String)
            checkObject(value);
        std::string tag = n.value->type == Type::String ? "-1" : emit("load i64, ptr " + value);
        line("store ptr " + value + ", ptr @nl_error");
        line("store i64 " + tag + ", ptr @nl_error_tag");
        terminate("br label %" + handler());
    }

    void stmt(const Try &n)
    {
        std::string end = label("try.end");
        std::string catchLabel = !n.handlers.empty() ? label("catch") : "";
        std::string unwindLabel = n.finallyBody ? label("finally.unwind") : "";
        if (n.finallyBody)
            finallies_.push_back({&*n.finallyBody, handlers_.size()});

        handlers_.push_back(!n.handlers.empty() ? catchLabel : unwindLabel);
        genBlock(n.body);
        handlers_.pop_back();
        leaveTry(n, end);

        if (!n.handlers.empty())
        {
            startBlock(catchLabel);
            if (n.finallyBody)
                handlers_.push_back(unwindLabel);
            std::string tag = emit("load i64, ptr @nl_error_tag");
            for (const CatchClause &clause : n.handlers)
            {
                std::string bodyLabel = label("catch.body");
                std::string nextLabel = label("catch.next");
                terminate("br i1 " + catchMatches(clause.type, tag) + ", label %" + bodyLabel + ", label %" +
                          nextLabel);
                startBlock(bodyLabel);
                std::string value = emit("load ptr, ptr @nl_error");
                line("store ptr null, ptr @nl_error");
                scopes_.emplace_back();
                declare(clause.name, clause.type, value);
                genBlock(clause.body);
                scopes_.pop_back();
                leaveTry(n, end);
                startBlock(nextLabel);
            }
            terminate("br label %" + handler()); // no clause wants this error: it keeps travelling outwards
            if (n.finallyBody)
                handlers_.pop_back();
        }

        if (n.finallyBody)
        {
            // An error is on its way out: park it so the finally body runs with a clean flag, then put it back
            // unless the finally body raised a new one.
            startBlock(unwindLabel);
            std::string pending = emit("load ptr, ptr @nl_error");
            std::string pendingTag = emit("load i64, ptr @nl_error_tag");
            line("store ptr null, ptr @nl_error");
            runFinallies(finallies_.size() - 1);
            std::string current = emit("load ptr, ptr @nl_error");
            std::string currentTag = emit("load i64, ptr @nl_error_tag");
            std::string clean = emit("icmp eq ptr " + current + ", null");
            line("store ptr " + emit("select i1 " + clean + ", ptr " + pending + ", ptr " + current) +
                 ", ptr @nl_error");
            line("store i64 " + emit("select i1 " + clean + ", i64 " + pendingTag + ", i64 " + currentTag) +
                 ", ptr @nl_error_tag");
            finallies_.pop_back();
            terminate("br label %" + handler());
        }
        startBlock(end);
    }

    // True when the error in flight, whose tag is -1 for a string or the class number of an object, fits the clause.
    std::string catchMatches(const Type &type, const std::string &tag)
    {
        if (type == Type::String)
            return emit("icmp eq i64 " + tag + ", -1");
        std::string any = "false";
        for (size_t t = 0; t < classesByTag_.size(); ++t)
            if (!classes_.at(classesByTag_[t]).decl->isInterface && isSubtype(classesByTag_[t], type.name))
                any = emit("or i1 " + any + ", " + emit("icmp eq i64 " + tag + ", " + std::to_string(t)));
        return any;
    }

    // The normal way out of the try body or the catch body: run the finally body, then continue after the statement.
    void leaveTry(const Try &n, const std::string &end)
    {
        if (fn_->terminated)
            return;
        if (n.finallyBody)
            runFinallies(finallies_.size() - 1);
        branchTo(end);
    }

    void stmt(const Return &n)
    {
        std::string value = n.value ? convert(genExpr(*n.value), n.value->type, fn_->ret) : "";
        runFinallies(0);
        terminate(n.value ? std::string("ret ") + llvmType(fn_->ret) + " " + value : "ret void");
    }

    void stmt(const Block &n) { genBlock(n); }

    void stmt(const FuncDecl &n)
    {
        if (!n.isExtern)
        {
            genFunction(n, prefix_ + n.name, nullptr);
            return;
        }
        if (!externs_.insert(n.name).second)
            return;
        std::string params;
        for (const Param &p : n.params)
            params += std::string(params.empty() ? "" : ", ") + llvmType(p.type);
        functions_ += std::string("declare ") + llvmType(n.ret) + " @" + n.name + "(" + params + ")\n\n";
    }

    void stmt(const ImportDecl &) {}
    void stmt(const EnumDecl &) {}

    void stmt(const ClassDecl &n)
    {
        if (n.isInterface)
            return;
        Type self = n.isStruct ? Type::structType(prefix_ + n.name) : Type::classType(prefix_ + n.name);
        currentClass_ = self.name;
        for (size_t i = 0; i < n.constructors.size(); ++i)
            genFunction(n.constructors[i], prefix_ + n.name + ".constructor." + std::to_string(i), &self);
        for (const StaticField &item : n.staticFields)
        {
            std::string value = item.init ? convert(genExpr(*item.init), item.init->type, item.field.type) : "";
            declare(n.name + "." + item.field.name, item.field.type, value);
        }
        for (const FuncDecl &method : n.methods)
            if (!method.isAbstract)
                genFunction(method, prefix_ + n.name + "." + method.name, method.isStatic ? nullptr : &self);
    }

    void genFunction(const FuncDecl &n, const std::string &symbol, const Type *self)
    {
        Fn local;
        local.ret = n.ret;
        Fn *saved = fn_;
        fn_ = &local;
        scopes_.emplace_back();

        std::string params = self ? "ptr %this.arg" : "";
        if (self && self->kind == TypeKind::Struct)
        {
            std::string slot = "%v.this";
            local.allocas += "  " + slot + " = alloca ptr\n";
            line("store ptr %this.arg, ptr " + slot);
            scopes_.back()["this"] = {slot, *self, true};
        }
        else if (self)
            declare("this", *self, "%this.arg");
        for (const Param &p : n.params)
            params += std::string(params.empty() ? "" : ", ") + llvmType(p.type) + " %" + p.name + ".arg";
        for (const Param &p : n.params)
            declare(p.name, p.type, "%" + p.name + ".arg");
        genStackCheck();
        for (const StmtPtr &s : n.body.stmts)
            genStmt(*s);
        if (!local.terminated)
            terminate(n.ret == Type::Void ? "ret void" : "unreachable");
        if (local.propagates)
            local.body +=
                std::string("propagate:\n  ret ") +
                (n.ret == Type::Void ? std::string("void") : std::string(llvmType(n.ret)) + " " + staticZero(n.ret)) +
                "\n";

        scopes_.pop_back();
        functions_ += std::string("define ") + llvmType(n.ret) + " @nl." + symbol + "(" + params + ") {\nentry:\n" +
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
    std::string val(const CharLit &n, const Expr &) { return std::to_string(n.value); }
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

    std::string val(const NullLit &, const Expr &) { return "null"; }

    // Every field takes an 8-byte slot after the type tag in slot 0.
    // The fields of the base class come first, so a derived object can be used wherever its base is expected.
    std::vector<const Param *> allFields(const std::string &className) const
    {
        const ClassDecl &decl = *classes_.at(className).decl;
        std::vector<const Param *> fields;
        if (!decl.base.empty())
            fields = allFields(decl.base);
        for (const Param &field : decl.fields)
            fields.push_back(&field);
        return fields;
    }

    int fieldOffset(const std::string &className, const std::string &field) const
    {
        int slot = 1;
        for (const Param *candidate : allFields(className))
        {
            if (candidate->name == field)
                return 8 * slot;
            slot += slotsOf(candidate->type);
        }
        return 0;
    }

    int objectSlots(const std::string &className) const
    {
        int slots = 1;
        for (const Param *field : allFields(className))
            slots += slotsOf(field->type);
        return slots;
    }

    struct MethodRef
    {
        std::string owner;
        const FuncDecl *decl = nullptr;
    };

    MethodRef findMethod(const std::string &className, const std::string &name) const
    {
        for (std::string owner = className; !owner.empty(); owner = classes_.at(owner).decl->base)
            for (const FuncDecl &method : classes_.at(owner).decl->methods)
                if (method.name == name)
                    return {owner, &method};
        for (const std::string &parent : classes_.at(className).decl->interfaces)
            if (classes_.at(className).decl->isInterface)
                if (MethodRef inherited = findMethod(parent, name); inherited.decl)
                    return inherited;
        return {};
    }

    bool isSubtype(const std::string &sub, const std::string &sup) const
    {
        for (std::string name = sub; !name.empty(); name = classes_.at(name).decl->base)
        {
            if (name == sup)
                return true;
            for (const std::string &implemented : classes_.at(name).decl->interfaces)
                if (extendsInterface(implemented, sup))
                    return true;
        }
        return false;
    }

    bool extendsInterface(const std::string &iface, const std::string &sup) const
    {
        if (iface == sup)
            return true;
        for (const std::string &parent : classes_.at(iface).decl->interfaces)
            if (extendsInterface(parent, sup))
                return true;
        return false;
    }

    // One table per overridable method, indexed by the type tag stored in every object.
    std::string dispatchTables() const
    {
        std::string out;
        for (const auto &[root, name] : dispatched_)
        {
            out += "@nl.dt." + root + "." + name + " = private constant [" + std::to_string(classesByTag_.size()) +
                   " x ptr] [";
            for (size_t tag = 0; tag < classesByTag_.size(); ++tag)
            {
                const std::string &cls = classesByTag_[tag];
                MethodRef impl = isSubtype(cls, root) ? findMethod(cls, name) : MethodRef{};
                bool callable = impl.decl && !impl.decl->isAbstract;
                out += std::string(tag ? ", " : "") + "ptr " + (callable ? "@nl." + impl.owner + "." + name : "null");
            }
            out += "]\n";
        }
        return out;
    }

    void checkObject(const std::string &object)
    {
        std::string isNull = emit("icmp eq ptr " + object + ", null");
        std::string fail = label("null.ref");
        std::string ok = label("null.ok");
        terminate("br i1 " + isNull + ", label %" + fail + ", label %" + ok);
        startBlock(fail);
        raiseConstant("null reference");
        startBlock(ok);
    }

    std::string fieldAddress(const Member &n)
    {
        if (!n.staticSymbol.empty())
        {
            checkGlobalReady("@nl." + n.staticSymbol, n.name);
            return "@nl." + n.staticSymbol;
        }
        std::string object;
        if (n.base->type.kind == TypeKind::Struct)
            object = n.base->type.nullable ? genExpr(*n.base) : addressOf(*n.base);
        else
        {
            object = genExpr(*n.base);
            checkObject(object);
        }
        return emit("getelementptr i8, ptr " + object + ", i64 " +
                    std::to_string(fieldOffset(n.base->type.name, n.name)));
    }

    // Where the value of an expression is stored, so that a struct can be read or changed in place. A value that is
    // not stored anywhere, such as the result of a call, is put in a temporary first.
    std::string addressOf(const Expr &e)
    {
        if (auto *id = std::get_if<Ident>(&e.node))
        {
            if (!id->symbol.empty())
                return "@nl." + id->symbol;
            const Var &var = lookup(id->name);
            if (var.holdsAddress || var.type.nullable)
                return emit("load ptr, ptr " + var.ptr); // `this`, or a nullable struct already checked for null
            if (var.ptr.rfind("@nl.", 0) == 0)
                checkGlobalReady(var.ptr, id->name);
            return var.ptr;
        }
        if (auto *member = std::get_if<Member>(&e.node); member && member->enumValue < 0 && !member->optional)
            return fieldAddress(*member);
        if (auto *index = std::get_if<Index>(&e.node))
        {
            std::string base = genExpr(*index->base);
            std::string at = genExpr(*index->index);
            return emitChecked("call ptr @nl_elem(ptr " + base + ", i64 " + at + ")");
        }
        std::string value = genExpr(e);
        std::string slot = "%tmp." + std::to_string(fn_->vars++);
        fn_->allocas += "  " + slot + " = alloca " + llvmType(e.type) + "\n";
        line("store " + llvmType(e.type) + " " + value + ", ptr " + slot);
        return slot;
    }

    std::string val(const Member &n, const Expr &e)
    {
        if (n.enumValue >= 0)
            return std::to_string(n.enumValue);
        if (n.optional)
        {
            std::string object = genExpr(*n.base);
            Type fieldType = Type::Error;
            for (const Param *field : allFields(n.base->type.name))
                if (field->name == n.name)
                    fieldType = field->type;
            return optionalChain(object, fieldType,
                                 [&]
                                 {
                                     std::string address = emit("getelementptr i8, ptr " + object + ", i64 " +
                                                                std::to_string(fieldOffset(n.base->type.name, n.name)));
                                     return emit(std::string("load ") + llvmType(fieldType) + ", ptr " + address);
                                 });
        }
        return emit(std::string("load ") + llvmType(e.type) + ", ptr " + fieldAddress(n));
    }

    // A zeroed object whose string and aggregate fields, except those in `given`, hold empty values.
    std::string newObject(const std::string &className, const std::unordered_set<std::string> &given)
    {
        std::vector<const Param *> fields = allFields(className);
        std::string object = emit("call ptr @nl_object_new(i64 " + std::to_string(8 * objectSlots(className)) +
                                  ", i64 " + std::to_string(classes_.at(className).tag) + ")");
        for (const Param *field : fields)
        {
            if (given.count(field->name) || !needsFill(field->type))
                continue;
            std::string value = zero(field->type);
            std::string ptr = emit("getelementptr i8, ptr " + object + ", i64 " +
                                   std::to_string(fieldOffset(className, field->name)));
            line("store " + llvmType(field->type) + " " + value + ", ptr " + ptr);
        }
        return object;
    }

    // A struct under construction lives in a temporary until it is loaded as a value.
    std::string newStructSlot(const Type &type)
    {
        std::string slot = "%tmp." + std::to_string(fn_->vars++);
        fn_->allocas += "  " + slot + " = alloca " + llvmType(type) + "\n";
        line("store " + llvmType(type) + " " + zero(type) + ", ptr " + slot);
        return slot;
    }

    std::string val(const New &n, const Expr &e)
    {
        const ClassInfo &info = classes_.at(n.name);
        std::string object = isStructValue(e.type) ? newStructSlot(e.type) : newObject(n.name, {});
        std::string args = "ptr " + object;
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            Type paramType = info.decl->constructors[n.ctor].params[i].type;
            args += std::string(", ") + llvmType(paramType) + " " +
                    convert(genExpr(*n.args[i]), n.args[i]->type, paramType);
        }
        line("call void @nl." + n.name + ".constructor." + std::to_string(n.ctor) + "(" + args + ")");
        checkError();
        return isStructValue(e.type) ? emit("load " + llvmType(e.type) + ", ptr " + object) : object;
    }

    std::string val(const ClassLit &n, const Expr &e)
    {
        std::vector<const Param *> fields = allFields(n.name);
        std::unordered_set<std::string> given;
        for (const FieldInit &init : n.fields)
            given.insert(init.name);
        std::string object = isStructValue(e.type) ? newStructSlot(e.type) : newObject(n.name, given);
        for (const FieldInit &init : n.fields)
        {
            const Param *field = nullptr;
            for (const Param *candidate : fields)
                if (candidate->name == init.name)
                    field = candidate;
            std::string value = convert(genExpr(*init.value), init.value->type, field->type);
            std::string ptr =
                emit("getelementptr i8, ptr " + object + ", i64 " + std::to_string(fieldOffset(n.name, init.name)));
            line(std::string("store ") + llvmType(field->type) + " " + value + ", ptr " + ptr);
        }
        return isStructValue(e.type) ? emit("load " + llvmType(e.type) + ", ptr " + object) : object;
    }

    std::string val(const SuperCall &n, const Expr &)
    {
        const std::string &base = classes_.at(currentClass_).decl->base;
        const FuncDecl &ctor = classes_.at(base).decl->constructors[n.ctor];
        std::string args = "ptr " + emit("load ptr, ptr " + lookup("this").ptr);
        for (size_t i = 0; i < n.args.size(); ++i)
            args += std::string(", ") + llvmType(ctor.params[i].type) + " " +
                    convert(genExpr(*n.args[i]), n.args[i]->type, ctor.params[i].type);
        line("call void @nl." + base + ".constructor." + std::to_string(n.ctor) + "(" + args + ")");
        checkError();
        return "";
    }

    std::string genMethodCall(const Call &n, const Expr &e)
    {
        const std::string &className = n.args[0]->type.name;
        MethodRef found = findMethod(n.isSuper ? n.symbol : className, n.callee);
        const FuncDecl *method = found.decl;
        bool isStruct = n.args[0]->type.kind == TypeKind::Struct;
        std::string receiver = isStruct && !n.args[0]->type.nullable ? addressOf(*n.args[0]) : genExpr(*n.args[0]);
        if (isStruct && !n.optional && n.args[0]->type.nullable)
            checkObject(receiver);
        if (n.optional)
            return optionalChain(receiver, method->ret, [&] { return invokeMethod(n, found, receiver, isStruct); });
        if (!isStruct)
            checkObject(receiver);
        return invokeMethod(n, found, receiver, isStruct);
    }

    std::string invokeMethod(const Call &n, const MethodRef &found, const std::string &receiver, bool direct)
    {
        const FuncDecl *method = found.decl;
        std::string args = "ptr " + receiver;
        for (size_t i = 1; i < n.args.size(); ++i)
        {
            Type paramType = method->params[i - 1].type;
            args += std::string(", ") + llvmType(paramType) + " " +
                    convert(genExpr(*n.args[i]), n.args[i]->type, paramType);
        }
        std::string target = "@nl." + found.owner + "." + n.callee;
        if (!direct && !n.isSuper && method->access != Access::Private)
        {
            // The method that runs depends on the object's class, which the tag in slot 0 identifies.
            std::string root = found.owner;
            for (std::string up = classes_.at(root).decl->base; !up.empty(); up = classes_.at(up).decl->base)
                if (findMethod(up, n.callee).owner == up)
                    root = up;
            dispatched_.insert({root, n.callee});
            std::string tag = emit("load i64, ptr " + receiver);
            std::string slot = emit("getelementptr ptr, ptr @nl.dt." + root + "." + n.callee + ", i64 " + tag);
            target = emit("load ptr, ptr " + slot);
        }
        std::string call = std::string("call ") + llvmType(method->ret) + " " + target + "(" + args + ")";
        if (method->ret == Type::Void)
        {
            line(call);
            checkError();
            return "";
        }
        return emitChecked(call);
    }

    // A function can run before the line that declares a global has: reading it then is an error, not a zero.
    void checkGlobalReady(const std::string &ptr, const std::string &name)
    {
        if (fn_ == mainFn_)
            return;
        std::string ready = emit("load i1, ptr " + ptr + ".init");
        std::string fail = label("global.early");
        std::string ok = label("global.ready");
        terminate("br i1 " + ready + ", label %" + ok + ", label %" + fail);
        startBlock(fail);
        raiseConstant("the global '" + name + "' is read before its declaration has run");
        startBlock(ok);
    }

    std::string val(const Ident &n, const Expr &e)
    {
        if (!n.symbol.empty())
        {
            checkGlobalReady("@nl." + n.symbol, n.name);
            return emit(std::string("load ") + llvmType(e.type) + ", ptr @nl." + n.symbol);
        }
        const Var &var = lookup(n.name);
        if (var.holdsAddress)
            return emit("load " + llvmType(var.type) + ", ptr " + emit("load ptr, ptr " + var.ptr));
        if (var.ptr.rfind("@nl.", 0) == 0)
            checkGlobalReady(var.ptr, n.name);
        std::string value = emit(std::string("load ") + llvmType(var.type) + ", ptr " + var.ptr);
        return isBoxed(var.type) && !e.type.nullable ? unbox(value, e.type) : value; // narrowed by a null check
    }

    std::string val(const Unary &n, const Expr &e)
    {
        std::string operand = genExpr(*n.operand);
        if (n.op == TokenKind::Bang)
            return emit("xor i1 " + operand + ", true");
        if (e.type == Type::Float)
            return emit("fneg double " + operand);
        return checkedArith("ssub", "0", operand);
    }

    std::string val(const Binary &n, const Expr &e)
    {
        if (n.op == TokenKind::AndAnd || n.op == TokenKind::OrOr)
            return shortCircuit(n);
        if (n.op == TokenKind::QuestionQuestion)
            return genCoalesce(n, e);

        std::string l = genExpr(*n.lhs);
        std::string r = genExpr(*n.rhs);
        Type lt = n.lhs->type;
        Type rt = n.rhs->type;
        if ((lt.kind == TypeKind::Null && !rt.nullable && rt.kind != TypeKind::Null) ||
            (rt.kind == TypeKind::Null && !lt.nullable && lt.kind != TypeKind::Null))
            return n.op == TokenKind::Eq ? "false" : "true"; // a variable already narrowed to non-null
        if (e.type == Type::String)
            return emit("call ptr @nl_str_concat(ptr " + l + ", ptr " + r + ")");
        if (isStructValue(lt) && isStructValue(rt))
        {
            std::string a = spill(l, lt), b = spill(r, rt);
            std::string same = equalAt(lt, a, b);
            return n.op == TokenKind::Eq ? same : emit("xor i1 " + same + ", true");
        }
        bool isCompare = e.type == Type::Bool;
        bool objects = lt.kind == TypeKind::Class || lt.kind == TypeKind::Null || lt.nullable || rt.nullable;
        Type opType = isCompare ? (lt == rt ? lt : objects ? Type::Null : Type::Float) : e.type;
        l = convert(l, lt, opType);
        r = convert(r, rt, opType);

        if (!isCompare)
            return genArith(n.op, opType, l, r);
        if (opType == Type::String)
        {
            return emit(compare(n.op, Type::Int, emit("call i64 @nl_str_cmp(ptr " + l + ", ptr " + r + ")"), "0"));
        }
        return emit(compare(n.op, opType, l, r));
    }

    std::string spill(const std::string &value, const Type &type)
    {
        std::string slot = "%tmp." + std::to_string(fn_->vars++);
        fn_->allocas += "  " + slot + " = alloca " + llvmType(type) + "\n";
        line("store " + llvmType(type) + " " + value + ", ptr " + slot);
        return slot;
    }

    // Whether the values of this type stored at the two addresses are equal, field by field for a struct.
    std::string equalAt(const Type &type, const std::string &a, const std::string &b)
    {
        if (isStructValue(type))
        {
            std::string all = "true";
            for (const Param *field : allFields(type.name))
            {
                std::string off = std::to_string(fieldOffset(type.name, field->name));
                std::string same = equalAt(field->type, emit("getelementptr i8, ptr " + a + ", i64 " + off),
                                           emit("getelementptr i8, ptr " + b + ", i64 " + off));
                all = all == "true" ? same : emit("and i1 " + all + ", " + same);
            }
            return all;
        }
        std::string x = emit("load " + llvmType(type) + ", ptr " + a);
        std::string y = emit("load " + llvmType(type) + ", ptr " + b);
        if (type == Type::String)
            return emit(compare(TokenKind::Eq, Type::Int, emit("call i64 @nl_str_cmp(ptr " + x + ", ptr " + y + ")"), "0"));
        return emit(compare(TokenKind::Eq, type, x, y));
    }

    // a ?? b: b is evaluated only when a is null
    std::string genCoalesce(const Binary &n, const Expr &e)
    {
        Type left = n.lhs->type;
        std::string l = genExpr(*n.lhs);
        if (!left.nullable)
            return l; // narrowed to non-null by an earlier check, the right side never runs
        std::string isNull = emit("icmp eq ptr " + l + ", null");
        std::string some = label("coalesce.some"), none = label("coalesce.none"), end = label("coalesce.end");
        terminate("br i1 " + isNull + ", label %" + none + ", label %" + some);
        startBlock(some);
        std::string present = e.type.nullable ? l : unbox(l, left.withNullable(false));
        std::string someBlock = fn_->current;
        terminate("br label %" + end);
        startBlock(none);
        std::string fallback = convert(genExpr(*n.rhs), n.rhs->type, e.type);
        std::string noneBlock = fn_->current;
        terminate("br label %" + end);
        startBlock(end);
        return emit(std::string("phi ") + llvmType(e.type) + " [ " + present + ", %" + someBlock + " ], [ " + fallback +
                    ", %" + noneBlock + " ]");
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

    // An assignment target in two steps: operands first, address last, because evaluating the
    // right-hand side may push onto the list and move its storage.
    struct Place
    {
        Type type;
        std::string ptr;  // set for variables
        std::string list; // set for elements
        std::string index;
    };

    Place prepare(const Expr &target)
    {
        if (auto *id = std::get_if<Ident>(&target.node))
        {
            const Var &var = lookup(id->name);
            return {var.type, var.ptr, "", ""};
        }
        if (auto *member = std::get_if<Member>(&target.node))
            return {target.type, fieldAddress(*member), "", ""};
        const Index &element = std::get<Index>(target.node);
        std::string list = genExpr(*element.base);
        return {target.type, "", list, genExpr(*element.index)};
    }

    std::string address(const Place &place)
    {
        if (!place.ptr.empty())
            return place.ptr;
        return emitChecked("call ptr @nl_elem(ptr " + place.list + ", i64 " + place.index + ")");
    }

    std::string val(const Assign &n, const Expr &)
    {
        Place place = prepare(*n.target);
        std::string value = convert(genExpr(*n.value), n.value->type, place.type);
        std::string ptr = address(place);
        if (n.op != TokenKind::Assign)
        {
            std::string old = emit(std::string("load ") + llvmType(place.type) + ", ptr " + ptr);
            value = place.type == Type::String ? emit("call ptr @nl_str_concat(ptr " + old + ", ptr " + value + ")")
                                               : genArith(baseOp(n.op), place.type, old, value);
        }
        line(std::string("store ") + llvmType(place.type) + " " + value + ", ptr " + ptr);
        return value;
    }

    std::string val(const IncDec &n, const Expr &)
    {
        Place place = prepare(*n.target);
        std::string ptr = address(place);
        std::string old = emit(std::string("load ") + llvmType(place.type) + ", ptr " + ptr);
        std::string one = place.type == Type::Float ? "1.0" : "1";
        TokenKind op = n.op == TokenKind::PlusPlus ? TokenKind::Plus : TokenKind::Minus;
        std::string updated = genArith(op, place.type, old, one);
        line(std::string("store ") + llvmType(place.type) + " " + updated + ", ptr " + ptr);
        return old;
    }

    std::string val(const Index &n, const Expr &e)
    {
        std::string base = genExpr(*n.base);
        std::string index = genExpr(*n.index);
        if (n.base->type == Type::String)
            return emitChecked("call i32 @nl_str_at(ptr " + base + ", i64 " + index + ")");
        std::string ptr = emitChecked("call ptr @nl_elem(ptr " + base + ", i64 " + index + ")");
        return emit(std::string("load ") + llvmType(e.type) + ", ptr " + ptr);
    }

    std::string val(const ArrayLit &n, const Expr &e)
    {
        const Type &elem = *e.type.elem;
        std::string list = emit("call ptr @nl_list_new(i64 " + std::to_string(n.elems.size()) + ", i64 " +
                                std::to_string(elemSize(elem)) + ", i64 " + std::to_string(elemKind(elem)) + ")");
        for (size_t i = 0; i < n.elems.size(); ++i)
        {
            std::string value = convert(genExpr(*n.elems[i]), n.elems[i]->type, elem);
            std::string ptr = emit("call ptr @nl_elem(ptr " + list + ", i64 " + std::to_string(i) + ")");
            line(std::string("store ") + llvmType(elem) + " " + value + ", ptr " + ptr);
        }
        return list;
    }

    std::string val(const Call &n, const Expr &e)
    {
        if (n.method && (n.args[0]->type.kind == TypeKind::Class || n.args[0]->type.kind == TypeKind::Struct))
            return genMethodCall(n, e);
        if (n.callee == "print")
            return genPrint(n);
        if (n.callee == "toString")
            return genToString(*n.args[0]);
        if (n.callee == "input")
            return emit("call ptr @nl_input()");
        if (n.callee == "gc")
        {
            line("call void @nl_gc()");
            return "";
        }
        if (n.callee == "memoryUsed")
            return emit("call i64 @nl_memory_used()");
        if (n.callee == "toInt")
            return emitChecked("call i64 @nl_to_int(ptr " + genExpr(*n.args[0]) + ")");
        if (n.callee == "len" && n.optional)
        {
            std::string receiver = genExpr(*n.args[0]);
            return optionalChain(
                receiver, Type::Int,
                [&]
                {
                    return emit(std::string("call i64 ") +
                                (n.args[0]->type == Type::String.withNullable(true) ? "@nl_str_len" : "@nl_list_len") +
                                "(ptr " + receiver + ")");
                });
        }
        if (n.callee == "len")
            return emit(std::string("call i64 ") + (n.args[0]->type == Type::String ? "@nl_str_len" : "@nl_list_len") +
                        "(ptr " + genExpr(*n.args[0]) + ")");
        if (n.callee == "push")
        {
            const Type &elem = *n.args[0]->type.elem;
            std::string list = genExpr(*n.args[0]);
            std::string value = convert(genExpr(*n.args[1]), n.args[1]->type, elem);
            std::string slot = emitChecked("call ptr @nl_list_push(ptr " + list + ")");
            line(std::string("store ") + llvmType(elem) + " " + value + ", ptr " + slot);
            return "";
        }
        if (n.callee == "pop")
            return emit(std::string("load ") + llvmType(e.type) + ", ptr " +
                        emitChecked("call ptr @nl_list_pop(ptr " + genExpr(*n.args[0]) + ")"));
        if (n.callee == "substring")
        {
            std::string s = genExpr(*n.args[0]);
            std::string from = genExpr(*n.args[1]);
            return emitChecked("call ptr @nl_substring(ptr " + s + ", i64 " + from + ", i64 " + genExpr(*n.args[2]) +
                               ")");
        }
        if (n.callee == "indexOf")
        {
            std::string s = genExpr(*n.args[0]);
            return emit("call i64 @nl_index_of(ptr " + s + ", ptr " + genExpr(*n.args[1]) + ")");
        }
        if (n.callee == "repeat")
        {
            std::string s = genExpr(*n.args[0]);
            return emitChecked("call ptr @nl_repeat(ptr " + s + ", i64 " + genExpr(*n.args[1]) + ")");
        }
        if (n.callee == "toFloat")
            return emitChecked("call double @nl_to_float(ptr " + genExpr(*n.args[0]) + ")");
        return genUserCall(n, e);
    }

    std::string genUserCall(const Call &n, const Expr &e)
    {
        const FuncDecl *target = functions_by_symbol_.at(n.symbol);

        std::string args;
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            Type paramType = target->params[i].type;
            std::string value = convert(genExpr(*n.args[i]), n.args[i]->type, paramType);
            args += std::string(i ? ", " : "") + llvmType(paramType) + " " + value;
        }
        std::string call = std::string("call ") + llvmType(e.type) +
                           (target->isExtern ? " @" + target->name : " @nl." + n.symbol) + "(" + args + ")";
        if (e.type == Type::Void)
        {
            line(call);
            if (!target->isExtern)
                checkError();
            return "";
        }
        return target->isExtern ? emit(call) : emitChecked(call);
    }

    std::string genPrint(const Call &n)
    {
        // Evaluate everything first: an argument that throws must not leave half a line printed.
        std::vector<std::string> values;
        for (const ExprPtr &arg : n.args)
            values.push_back(genExpr(*arg));
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            const ExprPtr &arg = n.args[i];
            const std::string &v = values[i];
            if (arg->type.nullable)
            {
                line("call void @nl_print_str(ptr " + toStr(v, arg->type) + ")");
                continue;
            }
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
                line("call void @nl_print_char(i32 " + v + ")");
                break;
            default:
                line("call void @nl_print_str(ptr " + toStr(v, arg->type) + ")");
            }
        }
        line("call void @nl_print_newline()");
        return "";
    }

    // The names of an enum, indexed by value, so that printing a value shows its name.
    std::string enumNames(const std::string &name)
    {
        std::string table = "@nl.enum." + name;
        if (!enumTables_.insert(name).second)
            return table;
        const std::vector<std::string> &members = enums_.at(name)->members;
        std::string items;
        for (size_t i = 0; i < members.size(); ++i)
            items += std::string(i ? ", " : "") + "ptr " + stringConstant(members[i]);
        globals_ += table + " = private constant [" + std::to_string(members.size()) + " x ptr] [" + items + "]\n";
        return table;
    }

    std::string genToString(const Expr &arg) { return toStr(genExpr(arg), arg.type); }

    std::string toStr(const std::string &v, Type type)
    {
        if (type.nullable)
        {
            std::string isNull = emit("icmp eq ptr " + v + ", null");
            std::string some = label("text.some"), none = label("text.null"), end = label("text.end");
            terminate("br i1 " + isNull + ", label %" + none + ", label %" + some);
            startBlock(some);
            std::string text = toStr(unbox(v, type.withNullable(false)), type.withNullable(false));
            std::string someBlock = fn_->current;
            terminate("br label %" + end);
            startBlock(none);
            terminate("br label %" + end);
            startBlock(end);
            return emit("phi ptr [ " + text + ", %" + someBlock + " ], [ " + stringConstant("null") + ", %" + none +
                        " ]");
        }
        switch (type.kind)
        {
        case TypeKind::Int:
            return emit("call ptr @nl_int_to_str(i64 " + v + ")");
        case TypeKind::Float:
            return emit("call ptr @nl_float_to_str(double " + v + ")");
        case TypeKind::Bool:
            return emit("call ptr @nl_bool_to_str(i32 " + emit("zext i1 " + v + " to i32") + ")");
        case TypeKind::Char:
            return emit("call ptr @nl_char_to_str(i32 " + v + ")");
        case TypeKind::Array:
        case TypeKind::List:
            return emit("call ptr @nl_list_to_str(ptr " + v + ")");
        case TypeKind::Enum:
            return emit("load ptr, ptr " + emit("getelementptr ptr, ptr " + enumNames(type.name) + ", i64 " + v));
        default:
            return v;
        }
    }
};

} // namespace

std::string generate(const Project &project)
{
    std::string ir = Generator(project).run();
    // Identifiers may be Cyrillic; LLVM names allow only ASCII, so each such byte becomes _xHH.
    std::string safe;
    for (unsigned char c : ir)
    {
        if (c < 0x80)
        {
            safe += static_cast<char>(c);
            continue;
        }
        char buffer[8];
        std::snprintf(buffer, sizeof buffer, "_x%02X", c);
        safe += buffer;
    }
    return safe;
}
