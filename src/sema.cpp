#include "sema.hpp"

#include <algorithm>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace
{

struct Symbol
{
    Type type;
    bool isConst = false;
    std::string symbol; // program-wide global name of an imported constant, empty for the file's own variables
};

// What a file offers to the files that import it.
struct Export
{
    enum class Kind
    {
        Func,
        Class,
        Enum,
        Const
    } kind;
    std::string symbol;
    Type type = Type::Error; // Const only
};

// "m1.Point" is the program-wide name of a class; people see "Point".
std::string shortName(const std::string &name)
{
    return name.substr(name.rfind('.') + 1);
}

struct ClassInfo
{
    std::vector<Param> fields;
    std::unordered_map<std::string, std::vector<Type>> methodParams;
    std::unordered_map<std::string, Type> methodReturns;
    std::unordered_map<std::string, Access> methodAccess;
    std::vector<std::string> methodOrder;
    std::string base;                    // program-wide name of the class it extends, or empty
    std::vector<std::string> interfaces; // program-wide names
    bool isInterface = false;
    bool isStruct = false;
    bool isAbstract = false;
    bool isFinal = false;
    std::vector<Param> staticFields;
    std::unordered_set<std::string> staticMethods;
    std::unordered_set<std::string> abstractMethods; // of a class: declared here without a body
    std::unordered_set<std::string> finalMethods;
    bool hasConstructor = false;
    struct Constructor
    {
        std::vector<Type> params;
        Access access;
    };
    std::vector<Constructor> constructors;
};

struct FuncSig
{
    std::vector<Type> params;
    Type ret;
    bool anyArgs = false; // print and toString accept values of any type
};

bool isNumeric(Type t)
{
    return t == Type::Int || t == Type::Float;
}

bool isScalar(const Type &t)
{
    return t.kind != TypeKind::Array && t.kind != TypeKind::List;
}

bool basicAssignable(Type to, Type from)
{
    if (from.kind == TypeKind::Null)
        return to.nullable;
    if (to.nullable && !from.nullable)
        to = to.withNullable(false);
    return to == from || (to == Type::Float && from == Type::Int);
}

// Objects and null have no text form; arrays of them do not either.
bool printable(const Type &t)
{
    if (t.elem && t.elem->kind == TypeKind::Enum)
        return false;
    if (t.kind == TypeKind::Class || t.kind == TypeKind::Struct || t.kind == TypeKind::Null)
        return false;
    return t.elem ? printable(*t.elem) : true;
}

bool isObjectish(const Type &t)
{
    return t.kind == TypeKind::Class || t.kind == TypeKind::Null || (t.kind == TypeKind::Struct && t.nullable);
}

// A value with fields and methods: an object of a class or a struct.
bool hasMembers(const Type &t)
{
    return t.kind == TypeKind::Class || t.kind == TypeKind::Struct;
}

// Every statement and expression below this one that assigns to a plain variable, by name.
void collectAssigned(const Expr &e, std::unordered_set<std::string> &names);

void collectAssigned(const Stmt &s, std::unordered_set<std::string> &names);

void collectAssigned(const Block &block, std::unordered_set<std::string> &names)
{
    for (const StmtPtr &s : block.stmts)
        collectAssigned(*s, names);
}

void collectAssigned(const Expr &e, std::unordered_set<std::string> &names)
{
    auto all = [&](const std::vector<ExprPtr> &list)
    {
        for (const ExprPtr &x : list)
            collectAssigned(*x, names);
    };
    if (auto *n = std::get_if<Unary>(&e.node))
        collectAssigned(*n->operand, names);
    else if (auto *n = std::get_if<Binary>(&e.node))
    {
        collectAssigned(*n->lhs, names);
        collectAssigned(*n->rhs, names);
    }
    else if (auto *n = std::get_if<Assign>(&e.node))
    {
        if (auto *id = std::get_if<Ident>(&n->target->node))
            names.insert(id->name);
        else if (auto *member = std::get_if<Member>(&n->target->node))
            if (auto *base = std::get_if<Ident>(&member->base->node); base && base->name == "this")
                names.insert("this." + member->name);
        collectAssigned(*n->target, names);
        collectAssigned(*n->value, names);
    }
    else if (auto *n = std::get_if<IncDec>(&e.node))
        collectAssigned(*n->target, names);
    else if (auto *n = std::get_if<Template>(&e.node))
        all(n->parts);
    else if (auto *n = std::get_if<ArrayLit>(&e.node))
        all(n->elems);
    else if (auto *n = std::get_if<Index>(&e.node))
    {
        collectAssigned(*n->base, names);
        collectAssigned(*n->index, names);
    }
    else if (auto *n = std::get_if<Member>(&e.node))
        collectAssigned(*n->base, names);
    else if (auto *n = std::get_if<ClassLit>(&e.node))
    {
        for (const FieldInit &init : n->fields)
            collectAssigned(*init.value, names);
    }
    else if (auto *n = std::get_if<SuperCall>(&e.node))
        all(n->args);
    else if (auto *n = std::get_if<New>(&e.node))
        all(n->args);
    else if (auto *n = std::get_if<Call>(&e.node))
        all(n->args);
    else if (auto *n = std::get_if<SwitchExpr>(&e.node))
    {
        collectAssigned(*n->subject, names);
        for (const SwitchValueArm &arm : n->arms)
        {
            all(arm.patterns);
            collectAssigned(*arm.value, names);
        }
    }
}

void collectAssigned(const Stmt &s, std::unordered_set<std::string> &names)
{
    if (auto *n = std::get_if<VarDecl>(&s.node))
    {
        if (n->init)
            collectAssigned(*n->init, names);
    }
    else if (auto *n = std::get_if<ExprStmt>(&s.node))
        collectAssigned(*n->expr, names);
    else if (auto *n = std::get_if<If>(&s.node))
    {
        for (const IfBranch &branch : n->branches)
        {
            collectAssigned(*branch.cond, names);
            collectAssigned(branch.body, names);
        }
        if (n->otherwise)
            collectAssigned(*n->otherwise, names);
    }
    else if (auto *n = std::get_if<While>(&s.node))
    {
        collectAssigned(*n->cond, names);
        collectAssigned(n->body, names);
    }
    else if (auto *n = std::get_if<For>(&s.node))
    {
        if (n->init)
            collectAssigned(*n->init, names);
        if (n->cond)
            collectAssigned(*n->cond, names);
        if (n->step)
            collectAssigned(*n->step, names);
        collectAssigned(n->body, names);
    }
    else if (auto *n = std::get_if<Return>(&s.node))
    {
        if (n->value)
            collectAssigned(*n->value, names);
    }
    else if (auto *n = std::get_if<Throw>(&s.node))
        collectAssigned(*n->value, names);
    else if (auto *n = std::get_if<Switch>(&s.node))
    {
        collectAssigned(*n->subject, names);
        for (const SwitchArm &arm : n->arms)
        {
            for (const ExprPtr &pattern : arm.patterns)
                collectAssigned(*pattern, names);
            collectAssigned(arm.body, names);
        }
    }
    else if (auto *n = std::get_if<Try>(&s.node))
    {
        collectAssigned(n->body, names);
        for (const CatchClause &clause : n->handlers)
            collectAssigned(clause.body, names);
        if (n->finallyBody)
            collectAssigned(*n->finallyBody, names);
    }
    else if (auto *n = std::get_if<Block>(&s.node))
        collectAssigned(*n, names);
}

bool leaves(const Block &block);

// The statement never continues with the next one: it returns, throws, breaks or continues on every path.
bool leaves(const Stmt &s)
{
    if (std::holds_alternative<Return>(s.node) || std::holds_alternative<Throw>(s.node) ||
        std::holds_alternative<Break>(s.node) || std::holds_alternative<Continue>(s.node))
        return true;
    if (auto *block = std::get_if<Block>(&s.node))
        return leaves(*block);
    if (auto *branch = std::get_if<If>(&s.node))
    {
        if (!branch->otherwise || !leaves(*branch->otherwise))
            return false;
        for (const IfBranch &b : branch->branches)
            if (!leaves(b.body))
                return false;
        return true;
    }
    return false;
}

bool leaves(const Block &block)
{
    for (const StmtPtr &s : block.stmts)
        if (leaves(*s))
            return true;
    return false;
}

Type arithmetic(Type l, Type r)
{
    return l == Type::Float || r == Type::Float ? Type::Float : Type::Int;
}

std::string quote(const Type &t)
{
    return "'" + typeName(t) + "'";
}

std::string quote(TokenKind op)
{
    return "'" + std::string(operatorText(op)) + "'";
}

bool returns(const Block &block);

bool returns(const Stmt &s)
{
    if (std::holds_alternative<Return>(s.node) || std::holds_alternative<Throw>(s.node))
        return true;
    if (auto *attempt = std::get_if<Try>(&s.node))
    {
        if (attempt->finallyBody && returns(*attempt->finallyBody))
            return true;
        if (!returns(attempt->body))
            return false;
        for (const CatchClause &clause : attempt->handlers)
            if (!returns(clause.body))
                return false;
        return true;
    }
    if (auto *block = std::get_if<Block>(&s.node))
        return returns(*block);
    if (auto *chosen = std::get_if<Switch>(&s.node))
    {
        if (!chosen->exhaustive)
            return false;
        for (const SwitchArm &arm : chosen->arms)
            if (!returns(arm.body))
                return false;
        return true;
    }
    if (auto *branch = std::get_if<If>(&s.node))
    {
        if (!branch->otherwise || !returns(*branch->otherwise))
            return false;
        for (const IfBranch &b : branch->branches)
            if (!returns(b.body))
                return false;
        return true;
    }
    return false;
}

bool returns(const Block &block)
{
    for (const StmtPtr &s : block.stmts)
        if (returns(*s))
            return true;
    return false;
}

class Analyzer
{
  public:
    explicit Analyzer(Project &project) : project_(project), exports_(project.modules.size())
    {
        for (const auto &entry : funcs_)
            builtins_.insert(entry.first);
    }

    std::vector<Diagnostic> run()
    {
        for (module_ = 0; module_ < project_.modules.size(); ++module_)
            checkModule(project_.modules[module_]);
        return std::move(errors_);
    }

  private:
    Project &project_;
    size_t module_ = 0;
    std::string prefix_; // of the module being checked
    std::string file_;
    std::vector<Diagnostic> errors_;
    std::unordered_set<std::string> builtins_;
    std::unordered_set<const ClassDecl *> accepted_;
    std::unordered_map<std::string, std::string> visibleFuncs_;       // name in this file -> program-wide name
    std::unordered_map<std::string, std::string> visibleClasses_;     // likewise
    std::unordered_map<std::string, std::string> visibleEnums_;       // likewise
    std::unordered_map<std::string, std::vector<std::string>> enums_; // program-wide name -> value names
    std::vector<std::unordered_map<std::string, Export>> exports_;    // per module, by name
    std::vector<std::unordered_map<std::string, Symbol>> scopes_;
    std::optional<Type> expected_; // type the enclosing context wants for the expression being checked
    std::unordered_map<std::string, ClassInfo> classes_;
    std::unordered_map<std::string, FuncSig> funcs_ = {
        {"print", {{}, Type::Void, true}},
        {"toString", {{}, Type::String, true}},
        {"input", {{}, Type::String}},
        {"gc", {{}, Type::Void}},
        {"memoryUsed", {{}, Type::Int}},
        {"toInt", {{Type::String}, Type::Int}},
        {"toFloat", {{Type::String}, Type::Float}},
        {"len", {{}, Type::Int, true}},
        {"push", {{}, Type::Void, true}},
        {"pop", {{}, Type::Void, true}},
        {"substring", {{Type::String, Type::Int, Type::Int}, Type::String}},
        {"indexOf", {{Type::String, Type::String}, Type::Int}},
        {"repeat", {{Type::String, Type::Int}, Type::String}},
    };
    int loopDepth_ = 0;
    int finallyDepth_ = 0;
    std::optional<Type> currentRet_;           // set while checking a function body
    std::unordered_set<std::string> narrowed_; // variables known not to be null at this point
    bool inFunction_ = false;
    const Expr *allowedSuper_ = nullptr; // the super(...) call that opens the constructor being checked
    bool inConstructor_ = false;
    std::unordered_set<std::string> finalStatics_; // "Class.field" of every static final field
    std::string currentClass_;           // program-wide name of the class whose method is being checked, or empty

    template <class Node> void error(const Node &at, std::string message)
    {
        errors_.push_back({at.line, at.col, std::move(message), file_});
    }

    const Symbol *findSymbol(const std::string &name) const
    {
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope)
        {
            auto it = scope->find(name);
            if (it != scope->end())
                return &it->second;
        }
        return nullptr;
    }

    const Type *find(const std::string &name) const
    {
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope)
        {
            auto it = scope->find(name);
            if (it != scope->end())
                return &it->second.type;
        }
        return nullptr;
    }

    bool isConstant(const std::string &name) const
    {
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope)
        {
            auto it = scope->find(name);
            if (it != scope->end())
                return it->second.isConst;
        }
        return false;
    }

    // A class value has no default: without a value it would be null. A struct has none when a field of it is one.
    bool startsNull(const Type &type, int depth = 0) const
    {
        if (type.kind == TypeKind::Class)
            return !type.nullable;
        if (type.kind == TypeKind::Struct && !type.nullable && depth < 16)
        {
            for (const Param &field : classes_.at(type.name).fields)
                if (startsNull(field.type, depth + 1))
                    return true;
            return false;
        }
        return type.kind == TypeKind::Array && !type.nullable && startsNull(*type.elem, depth + 1);
    }

    // Structs are compared field by field, which works for plain values and references but not for lists or
    // nullable numbers and strings; says which field is in the way, or nothing.
    std::string incomparableField(const Type &type, int depth = 0) const
    {
        for (const Param &field : classes_.at(type.name).fields)
        {
            const Type &t = field.type;
            bool plain = !t.nullable && (t.kind == TypeKind::Int || t.kind == TypeKind::Float ||
                                         t.kind == TypeKind::Bool || t.kind == TypeKind::Char ||
                                         t.kind == TypeKind::String || t.kind == TypeKind::Enum);
            if (t.kind == TypeKind::Class || plain)
                continue;
            if (t.kind == TypeKind::Struct && !t.nullable && depth < 16)
            {
                std::string inner = incomparableField(t, depth + 1);
                if (inner.empty())
                    continue;
                return inner;
            }
            return "the field '" + field.name + "' has type " + quote(t);
        }
        return "";
    }

    std::string kindName(const std::string &className) const
    {
        return classes_.at(className).isStruct ? "struct" : "class";
    }

    Type objectType(const std::string &className) const
    {
        return classes_.at(className).isStruct ? Type::structType(className) : Type::classType(className);
    }

    static std::string mayBeNull(const Type &type, const std::string &what)
    {
        return "cannot " + what + " of " + quote(type) +
               ", it may be null: use '?.', '\?\?' or check it with '!= null' first";
    }

    bool isGlobalName(const std::string &name) const { return !scopes_.empty() && scopes_[0].count(name); }

    // A global can only be narrowed in the top-level code, where a call is the only way it could change.
    void narrow(const std::string &name)
    {
        const Type *type = find(name);
        const Symbol *symbol = findSymbol(name);
        if (type && type->nullable && symbol->symbol.empty() && (!isGlobalName(name) || !inFunction_))
            narrowed_.insert(name);
    }

    void dropNarrowedGlobals()
    {
        for (auto it = narrowed_.begin(); it != narrowed_.end();)
            it = isGlobalName(*it) ? narrowed_.erase(it) : std::next(it);
    }

    static const Expr *nullTested(const Expr &e)
    {
        auto *b = std::get_if<Binary>(&e.node);
        if (!b || (b->op != TokenKind::Eq && b->op != TokenKind::NotEq))
            return nullptr;
        if (std::holds_alternative<NullLit>(b->rhs->node))
            return b->lhs.get();
        return std::holds_alternative<NullLit>(b->lhs->node) ? b->rhs.get() : nullptr;
    }

    // Variables that cannot be null when `cond` has the given value.
    void factsOf(const Expr &cond, bool whenTrue, std::vector<std::string> &out) const
    {
        if (auto *u = std::get_if<Unary>(&cond.node); u && u->op == TokenKind::Bang)
            return factsOf(*u->operand, !whenTrue, out);
        auto *b = std::get_if<Binary>(&cond.node);
        if (!b)
            return;
        if ((b->op == TokenKind::AndAnd && whenTrue) || (b->op == TokenKind::OrOr && !whenTrue))
        {
            factsOf(*b->lhs, whenTrue, out);
            factsOf(*b->rhs, whenTrue, out);
            return;
        }
        const Expr *tested = nullTested(cond);
        if (!tested || (b->op == TokenKind::NotEq) != whenTrue)
            return;
        if (auto *id = std::get_if<Ident>(&tested->node))
            out.push_back(id->name);
    }

    void assume(const Expr &cond, bool whenTrue)
    {
        std::vector<std::string> names;
        factsOf(cond, whenTrue, names);
        for (const std::string &name : names)
            narrow(name);
    }

    void forget(const Stmt &s)
    {
        std::unordered_set<std::string> names;
        collectAssigned(s, names);
        for (const std::string &name : names)
            narrowed_.erase(name);
    }

    void declareVar(const std::string &name, Type type, const Stmt &at, bool isConst = false)
    {
        narrowed_.erase(name);
        if (name == "this")
            error(at, "'this' is reserved");
        else if (find(name))
            error(at, "'" + name + "' is already declared");
        else if (visibleClasses_.count(name))
            error(at, "'" + name + "' is already the name of a class");
        else if (visibleFuncs_.count(name))
            error(at, "'" + name + "' is already the name of a function");
        else
            scopes_.back()[name] = {type, isConst, ""};
    }

    const Type *variable(const std::string &name, const Expr &at)
    {
        const Type *type = find(name);
        if (!type)
            error(at, visibleFuncs_.count(name) ? "'" + name + "' is a function, not a variable"
                                                : "undeclared variable '" + name + "'");
        return type;
    }

    // Replaces the class names a type mentions with their program-wide names.
    bool resolveType(Type &type, const Stmt &at)
    {
        if (type.elem)
        {
            Type inner = *type.elem;
            bool ok = resolveType(inner, at);
            type.elem = std::make_shared<const Type>(std::move(inner));
            return ok;
        }
        if (type.kind != TypeKind::Class)
            return true;
        if (auto en = visibleEnums_.find(type.name); en != visibleEnums_.end())
        {
            bool nullable = type.nullable;
            type = Type::enumType(en->second).withNullable(nullable);
            return true;
        }
        auto visible = visibleClasses_.find(type.name);
        if (visible == visibleClasses_.end())
        {
            error(at, "unknown type '" + type.name + "'");
            return false;
        }
        type.name = visible->second;
        if (auto it = classes_.find(type.name); it != classes_.end() && it->second.isStruct)
            type.kind = TypeKind::Struct;
        return true;
    }

    void checkModule(Module &mod)
    {
        prefix_ = mod.prefix;
        file_ = mod.path;
        visibleFuncs_.clear();
        visibleClasses_.clear();
        visibleEnums_.clear();
        for (const std::string &name : builtins_)
            visibleFuncs_[name] = name;
        scopes_.clear();
        scopes_.emplace_back();

        for (StmtPtr &item : mod.program.items)
            if (auto *import = std::get_if<ImportDecl>(&item->node))
                bindImport(*import, *item);
        for (StmtPtr &item : mod.program.items)
            if (auto *en = std::get_if<EnumDecl>(&item->node))
                declareEnum(*en, *item);
        for (StmtPtr &item : mod.program.items)
            if (auto *cls = std::get_if<ClassDecl>(&item->node))
                declareClass(*cls, *item);
        for (StmtPtr &item : mod.program.items)
        {
            if (auto *cls = std::get_if<ClassDecl>(&item->node))
                declareMembers(*cls, *item);
            else if (auto *func = std::get_if<FuncDecl>(&item->node))
                declareFunction(*func, *item);
        }
        for (StmtPtr &item : mod.program.items)
            if (auto *cls = std::get_if<ClassDecl>(&item->node); cls && accepted_.count(cls))
                breakCycles(*cls, *item);
        for (StmtPtr &item : mod.program.items)
            if (auto *cls = std::get_if<ClassDecl>(&item->node); cls && accepted_.count(cls))
                checkHierarchy(*cls, *item);
        for (StmtPtr &item : mod.program.items)
            checkStmt(*item);
        for (StmtPtr &item : mod.program.items)
            if (auto *var = std::get_if<VarDecl>(&item->node); var && var->exported)
                if (const Symbol *symbol = findSymbol(var->name))
                    exports_[module_][var->name] = {Export::Kind::Const, prefix_ + var->name, symbol->type};
    }

    bool assignable(const Type &to, const Type &from) const
    {
        return basicAssignable(to, from) || (to.kind == TypeKind::Class && hasMembers(from) &&
                                             (to.nullable || !from.nullable) && isSubtype(from.name, to.name));
    }

    // A class is a subtype of itself, of every class it extends and of every interface any of them implements.
    bool isSubtype(const std::string &sub, const std::string &sup) const
    {
        for (std::string name = sub; !name.empty();)
        {
            if (name == sup)
                return true;
            auto it = classes_.find(name);
            if (it == classes_.end())
                return false;
            for (const std::string &implemented : it->second.interfaces)
            {
                std::vector<std::string> all = interfaceClosure(implemented);
                if (std::find(all.begin(), all.end(), sup) != all.end())
                    return true;
            }
            name = it->second.base;
        }
        return false;
    }

    // The interface and every interface it extends, directly or not; it ends even when a cycle was written.
    std::vector<std::string> interfaceClosure(const std::string &name) const
    {
        std::vector<std::string> all{name};
        for (size_t i = 0; i < all.size(); ++i)
            for (const std::string &parent : classes_.at(all[i]).interfaces)
                if (std::find(all.begin(), all.end(), parent) == all.end())
                    all.push_back(parent);
        return all;
    }

    struct FieldRef
    {
        const Param *field = nullptr;
        std::string owner;
    };

    // Fields of class type that are not nullable have no default. `forConstructor` stops at the first base class that
    // has its own constructor, because that constructor is responsible for its fields.
    std::vector<const Param *> fieldsNeedingValue(const std::string &className, bool forConstructor) const
    {
        std::vector<const Param *> result;
        for (std::string owner = className; !owner.empty(); owner = classes_.at(owner).base)
        {
            const ClassInfo &info = classes_.at(owner);
            if (forConstructor && owner != className && info.hasConstructor)
                break;
            for (const Param &field : info.fields)
                if (startsNull(field.type))
                    result.push_back(&field);
        }
        return result;
    }

    FieldRef findField(const std::string &className, const std::string &name) const
    {
        for (std::string owner = className; !owner.empty(); owner = classes_.at(owner).base)
            for (const Param &field : classes_.at(owner).fields)
                if (field.name == name)
                    return {&field, owner};
        return {};
    }

    struct MethodRef
    {
        const ClassInfo *info = nullptr;
        std::string owner;
    };

    MethodRef findMethod(const std::string &className, const std::string &name) const
    {
        for (std::string owner = className; !owner.empty(); owner = classes_.at(owner).base)
            if (classes_.at(owner).methodReturns.count(name))
                return {&classes_.at(owner), owner};
        if (classes_.at(className).isInterface)
            for (const std::string &parent : interfaceClosure(className))
                if (classes_.at(parent).methodReturns.count(name))
                    return {&classes_.at(parent), parent};
        return {};
    }

    bool sameSignature(const ClassInfo &a, const ClassInfo &b, const std::string &method) const
    {
        return a.methodParams.at(method) == b.methodParams.at(method) &&
               a.methodReturns.at(method) == b.methodReturns.at(method);
    }

    void bindImport(const ImportDecl &import, const Stmt &at)
    {
        if (import.module < 0)
            return;
        const auto &offered = exports_[import.module];
        for (size_t i = 0; i < import.names.size(); ++i)
        {
            const std::string &exportedName = import.names[i], &name = import.locals[i];
            auto found = offered.find(exportedName);
            if (found == offered.end())
            {
                error(at, "'" + import.from + "' does not export '" + exportedName + "'");
                continue;
            }
            if (visibleFuncs_.count(name) || visibleClasses_.count(name) || visibleEnums_.count(name) ||
                scopes_[0].count(name))
            {
                error(at, "'" + name + "' is already declared");
                continue;
            }
            const Export &item = found->second;
            if (item.kind == Export::Kind::Func)
                visibleFuncs_[name] = item.symbol;
            else if (item.kind == Export::Kind::Class)
                visibleClasses_[name] = item.symbol;
            else if (item.kind == Export::Kind::Enum)
                visibleEnums_[name] = item.symbol;
            else
                scopes_[0][name] = {item.type, true, item.symbol};
        }
    }

    void declareEnum(const EnumDecl &en, const Stmt &at)
    {
        if (visibleClasses_.count(en.name) || visibleEnums_.count(en.name) || visibleFuncs_.count(en.name) ||
            scopes_[0].count(en.name))
        {
            error(at, "'" + en.name + "' is already declared");
            return;
        }
        std::unordered_set<std::string> seen;
        for (const std::string &member : en.members)
            if (!seen.insert(member).second)
                error(at, "'" + member + "' is listed twice in the enum '" + en.name + "'");
        if (en.members.empty())
            error(at, "the enum '" + en.name + "' has no values");
        visibleEnums_[en.name] = prefix_ + en.name;
        enums_[prefix_ + en.name] = en.members;
        if (en.exported)
            exports_[module_][en.name] = {Export::Kind::Enum, prefix_ + en.name};
    }

    void declareClass(const ClassDecl &cls, const Stmt &at)
    {
        if (visibleClasses_.count(cls.name) || visibleEnums_.count(cls.name) || visibleFuncs_.count(cls.name) ||
            scopes_[0].count(cls.name))
        {
            error(at, "'" + cls.name + "' is already declared");
            return;
        }
        visibleClasses_[cls.name] = prefix_ + cls.name;
        classes_[prefix_ + cls.name].isInterface = cls.isInterface;
        classes_[prefix_ + cls.name].isStruct = cls.isStruct;
        classes_[prefix_ + cls.name].isAbstract = cls.isAbstract;
        classes_[prefix_ + cls.name].isFinal = cls.isFinal;
        accepted_.insert(&cls);
        if (cls.exported)
            exports_[module_][cls.name] = {Export::Kind::Class, prefix_ + cls.name};
    }

    // True when a struct holds `target` by value in one of its fields, directly or inside another struct field.
    bool structContains(const std::string &from, const std::string &target, std::unordered_set<std::string> &seen) const
    {
        for (const Param &field : classes_.at(from).fields)
            if (field.type.kind == TypeKind::Struct && !field.type.nullable)
                if (field.type.name == target ||
                    (seen.insert(field.type.name).second && structContains(field.type.name, target, seen)))
                    return true;
        return false;
    }

    // Cuts a class off from its base when following the bases leads back to it, so later walks always end.
    void breakCycles(ClassDecl &cls, const Stmt &at)
    {
        std::unordered_set<std::string> seen;
        for (std::string name = prefix_ + cls.name; !name.empty(); name = classes_.at(name).base)
            if (!seen.insert(name).second)
            {
                error(at, "class '" + cls.name + "' extends itself, directly or through its base classes");
                classes_.at(prefix_ + cls.name).base.clear();
                cls.base.clear();
                return;
            }
    }

    void checkHierarchy(ClassDecl &cls, const Stmt &at)
    {
        const std::string self = prefix_ + cls.name;
        ClassInfo &info = classes_.at(self);
        if (!info.base.empty() && classes_.at(info.base).isInterface)
        {
            error(at, "'" + shortName(info.base) + "' is an interface, write 'implements' instead of 'extends'");
            info.base.clear();
            cls.base.clear();
        }
        if (!info.base.empty() && classes_.at(info.base).isStruct)
        {
            error(at, "'" + shortName(info.base) + "' is a struct and cannot be extended");
            info.base.clear();
            cls.base.clear();
        }
        if (cls.isStruct)
        {
            std::unordered_set<std::string> seen;
            if (structContains(self, self, seen))
                error(at, "struct '" + cls.name + "' contains itself, directly or through other structs; use '" +
                              cls.name + "?' for a field that refers to one");
        }
        for (auto it = info.interfaces.begin(); it != info.interfaces.end();)
        {
            if (classes_.at(*it).isInterface)
                ++it;
            else
            {
                error(at, cls.isInterface ? "'" + shortName(*it) + "' is a class, an interface can only extend interfaces"
                                          : "'" + shortName(*it) + "' is a class, write 'extends' instead of 'implements'");
                it = info.interfaces.erase(it);
            }
        }
        cls.interfaces = info.interfaces;
        if (cls.isInterface)
        {
            if (!cls.constructors.empty())
                error(at, "an interface cannot have a constructor");
            for (const std::string &parent : info.interfaces)
            {
                std::vector<std::string> all = interfaceClosure(parent);
                if (std::find(all.begin(), all.end(), self) != all.end())
                {
                    error(at, "interface '" + cls.name + "' extends itself, directly or through its parents");
                    info.interfaces.clear();
                    cls.interfaces.clear();
                    return;
                }
            }
            for (const std::string &name : interfaceClosure(self))
                if (name != self)
                    for (const std::string &method : classes_.at(name).methodOrder)
                        if (info.methodReturns.count(method) && !sameSignature(info, classes_.at(name), method))
                            error(at, "'" + method + "' in '" + cls.name + "' does not match the one in '" +
                                          shortName(name) + "'");
            return;
        }
        const ClassInfo *base = info.base.empty() ? nullptr : &classes_.at(info.base);
        if (base && base->isFinal)
            error(at, "class '" + shortName(info.base) + "' is final and cannot be extended");
        if (!cls.isAbstract && !info.abstractMethods.empty())
            error(at, "class '" + cls.name + "' has abstract methods, write 'abstract class'");
        for (const FuncDecl &method : cls.methods)
            if (method.isAbstract && method.access == Access::Private)
                error(at, "the abstract method '" + method.name + "' cannot be private");
        for (const Param &field : info.fields)
            if (base && findField(info.base, field.name).field)
                error(at, "field '" + field.name + "' is already declared in '" + shortName(info.base) + "'");
        if (base && base->hasConstructor && cls.constructors.empty())
            error(at, "class '" + cls.name + "' needs a constructor that calls super(...), because '" +
                          shortName(info.base) + "' has one");
        for (const FuncDecl &method : cls.methods)
        {
            if (method.isStatic)
                continue;
            MethodRef inherited = base ? findMethod(info.base, method.name) : MethodRef{};
            if (base && findField(info.base, method.name).field)
                error(at, "'" + method.name + "' is both a field and a method of '" + cls.name + "'");
            if (!inherited.info)
            {
                if (method.isOverride)
                    error(at,
                          "'" + method.name + "' is marked override but no base class of '" + cls.name + "' has it");
                continue;
            }
            Access parent = inherited.info->methodAccess.at(method.name);
            if (inherited.info->finalMethods.count(method.name))
                error(at, "'" + method.name + "' is final in '" + shortName(inherited.owner) +
                              "' and cannot be overridden");
            else if (!method.isOverride)
                error(at, "'" + method.name + "' already exists in '" + shortName(inherited.owner) +
                              "', write 'override' to replace it");
            else if (parent == Access::Private)
                error(at, "'" + method.name + "' is private in '" + shortName(inherited.owner) +
                              "' and cannot be overridden");
            else if (!sameSignature(info, *inherited.info, method.name))
                error(at, "'" + method.name + "' must keep the parameters and result type it has in '" +
                              shortName(inherited.owner) + "'");
            else if (method.access < parent)
                error(at, "'" + method.name + "' cannot be less visible than it is in '" + shortName(inherited.owner) +
                              "'");
        }
        if (!cls.isAbstract)
            for (std::string owner = info.base; !owner.empty(); owner = classes_.at(owner).base)
                for (const std::string &method : classes_.at(owner).methodOrder)
                    if (classes_.at(owner).abstractMethods.count(method) &&
                        findMethod(self, method).info->abstractMethods.count(method))
                        error(at, "class '" + cls.name + "' does not implement the abstract method '" + method +
                                      "' of '" + shortName(owner) + "'");
        std::vector<std::string> required;
        for (const std::string &name : info.interfaces)
            for (const std::string &parent : interfaceClosure(name))
                if (std::find(required.begin(), required.end(), parent) == required.end())
                    required.push_back(parent);
        for (const std::string &name : required)
        {
            const ClassInfo &iface = classes_.at(name);
            for (const std::string &method : iface.methodOrder)
            {
                MethodRef impl = findMethod(self, method);
                if (!impl.info || impl.info->staticMethods.count(method))
                    error(at,
                          kindName(self) + " '" + cls.name + "' does not implement '" + method + "' of '" + shortName(name) + "'");
                else if (!sameSignature(*impl.info, iface, method))
                    error(at,
                          "'" + method + "' in '" + cls.name + "' does not match the one in '" + shortName(name) + "'");
                else if (impl.info->methodAccess.at(method) != Access::Public)
                    error(at, "'" + method + "' in '" + cls.name + "' must be public to implement '" + shortName(name) +
                                  "'");
            }
        }
    }

    // Fields and method signatures are registered before any body is checked, so classes can refer to each other.
    void declareMembers(ClassDecl &cls, const Stmt &at)
    {
        if (!accepted_.count(&cls))
            return;
        ClassInfo &info = classes_[prefix_ + cls.name];
        if (!cls.base.empty())
        {
            auto base = visibleClasses_.find(cls.base);
            if (base == visibleClasses_.end())
                error(at, "unknown class '" + cls.base + "'");
            else
                info.base = base->second;
            cls.base = info.base;
        }
        std::vector<std::string> implemented;
        for (const std::string &name : cls.interfaces)
        {
            auto found = visibleClasses_.find(name);
            if (found == visibleClasses_.end())
                error(at, "unknown interface '" + name + "'");
            else
                implemented.push_back(found->second);
        }
        cls.interfaces = implemented;
        info.interfaces = implemented;
        if (cls.isInterface && !cls.fields.empty())
            error(at, "an interface cannot have fields");
        for (Param &field : cls.fields)
        {
            bool clash = false;
            for (const Param &seen : info.fields)
                clash = clash || seen.name == field.name;
            if (clash)
                error(at, "field '" + field.name + "' is declared twice in '" + cls.name + "'");
            else if (resolveType(field.type, at))
                info.fields.push_back(field);
        }
        for (StaticField &item : cls.staticFields)
        {
            Param &field = item.field;
            bool clash = false;
            for (const Param &seen : info.fields)
                clash = clash || seen.name == field.name;
            for (const Param &seen : info.staticFields)
                clash = clash || seen.name == field.name;
            if (clash)
                error(at, "field '" + field.name + "' is declared twice in '" + cls.name + "'");
            else if (resolveType(field.type, at))
            {
                info.staticFields.push_back(field);
                if (field.isFinal)
                    finalStatics_.insert(prefix_ + cls.name + "." + field.name);
            }
        }
        for (FuncDecl &method : cls.methods)
        {
            if (info.methodReturns.count(method.name))
            {
                error(at, "method '" + method.name + "' is declared twice in '" + cls.name + "'");
                continue;
            }
            for (const Param &field : info.fields)
                if (field.name == method.name)
                    error(at, "'" + method.name + "' is both a field and a method of '" + cls.name + "'");
            std::vector<Type> params;
            bool ok = resolveType(method.ret, at);
            for (Param &p : method.params)
            {
                ok = resolveType(p.type, at) && ok;
                params.push_back(p.type);
            }
            info.methodParams[method.name] = std::move(params);
            info.methodAccess[method.name] = method.access;
            if (method.isAbstract && !cls.isInterface)
                info.abstractMethods.insert(method.name);
            if (method.isFinal)
                info.finalMethods.insert(method.name);
            if (method.isStatic)
                info.staticMethods.insert(method.name);
            info.methodOrder.push_back(method.name);
            info.methodReturns.insert({method.name, ok ? method.ret : Type::Error});
        }
        for (FuncDecl &ctor : cls.constructors)
        {
            info.hasConstructor = true;
            ClassInfo::Constructor declared{{}, ctor.access};
            for (Param &p : ctor.params)
            {
                resolveType(p.type, at);
                declared.params.push_back(p.type);
            }
            bool same = false;
            for (const ClassInfo::Constructor &other : info.constructors)
                same = same || other.params == declared.params;
            if (same)
                error(at, "class '" + cls.name + "' has two constructors with the same parameter types");
            info.constructors.push_back(std::move(declared));
        }
    }

    void declareFunction(FuncDecl &func, const Stmt &at)
    {
        if (visibleFuncs_.count(func.name) || visibleClasses_.count(func.name) || scopes_[0].count(func.name))
        {
            error(at, "function '" + func.name + "' is already declared");
            return;
        }
        bool ok = resolveType(func.ret, at);
        FuncSig sig{{}, ok ? func.ret : Type::Error};
        for (Param &p : func.params)
        {
            ok = resolveType(p.type, at) && ok;
            sig.params.push_back(p.type);
        }
        if (func.isExtern)
        {
            auto plain = [](const Type &t) { return t == Type::Int || t == Type::Float || t == Type::String; };
            bool allowed = plain(func.ret) || func.ret == Type::Void;
            for (const Param &p : func.params)
                allowed = allowed && plain(p.type);
            if (!allowed)
                error(at, "extern functions can only use int, float and string");
        }
        funcs_[prefix_ + func.name] = std::move(sig);
        visibleFuncs_[func.name] = prefix_ + func.name;
        if (func.exported)
            exports_[module_][func.name] = {Export::Kind::Func, prefix_ + func.name};
    }

    void checkStmt(Stmt &s)
    {
        std::visit([&](auto &node) { check(node, s); }, s.node);
    }

    void checkBlock(Block &block)
    {
        scopes_.emplace_back();
        for (StmtPtr &s : block.stmts)
            checkStmt(*s);
        scopes_.pop_back();
    }

    void checkCondition(Expr &cond)
    {
        Type type = valueOf(cond);
        if (type != Type::Error && type != Type::Bool)
            error(cond, "condition must be 'bool' but is " + quote(type));
    }

    void check(VarDecl &n, const Stmt &s)
    {
        if (n.isAuto)
        {
            Type init = valueOf(*n.init);
            if (init == Type::Null)
                error(*n.init, "'var' cannot tell the type from 'null'; write the type");
            n.type = init == Type::Null ? Type::Error : init;
            if (n.name.rfind(".items", 0) == 0 && init != Type::Error && init != Type::String &&
                init.kind != TypeKind::Array && init.kind != TypeKind::List)
            {
                error(*n.init, "'for' ... 'in' needs a string, an array or a list but got " + quote(init));
                n.type = Type::Error;
            }
            declareVar(n.name, n.type, s, n.isConst);
            return;
        }
        resolveType(n.type, s);
        bool nonNullInit = false;
        if (n.init)
        {
            Type init = valueOf(*n.init, &n.type);
            if (init != Type::Error && !assignable(n.type, init))
                error(*n.init, "cannot assign " + quote(init) + " to '" + n.name + "' of type " + quote(n.type));
            nonNullInit = init != Type::Error && init.kind != TypeKind::Null && !init.nullable;
        }
        else if (startsNull(n.type))
            error(s, "'" + n.name + "' must be given a value: " +
                         (n.type.kind == TypeKind::Class
                              ? typeName(n.type) + " cannot be null, write " + typeName(n.type) + "? or add '= ...'"
                          : n.type.kind == TypeKind::Struct
                              ? "a field of " + typeName(n.type) + " cannot be null, add '= ...'"
                              : "its elements would start as null, write the element type "
                                "with a '?' or add '= ...'"));
        declareVar(n.name, n.type, s, n.isConst);
        if (nonNullInit)
            narrow(n.name);
    }

    void check(ExprStmt &n, const Stmt &) { checkExpr(*n.expr); }

    void check(If &n, const Stmt &s)
    {
        auto before = narrowed_;
        for (IfBranch &branch : n.branches)
        {
            checkCondition(*branch.cond);
            auto atBranch = narrowed_;
            assume(*branch.cond, true);
            checkBlock(branch.body);
            narrowed_ = atBranch;
            assume(*branch.cond, false);
        }
        if (n.otherwise)
            checkBlock(*n.otherwise);
        narrowed_ = before;
        forget(s);
        if (n.branches.size() == 1 && leaves(n.branches[0].body))
            assume(*n.branches[0].cond, false);
        else if (n.branches.size() == 1 && n.otherwise && leaves(*n.otherwise))
            assume(*n.branches[0].cond, true);
    }

    void check(Switch &n, const Stmt &s)
    {
        auto before = narrowed_;
        Type subject = valueOf(*n.subject);
        bool usable = subject == Type::Int || subject == Type::Char || subject == Type::String ||
                      subject == Type::Bool || subject.kind == TypeKind::Enum;
        if (subject != Type::Error && !usable)
            error(*n.subject, "cannot switch on a value of type " + quote(subject));
        std::unordered_set<std::string> covered;
        bool hasElse = false;
        for (SwitchArm &arm : n.arms)
        {
            hasElse = hasElse || arm.isElse;
            checkPatterns(subject, usable, arm.patterns, covered);
            narrowed_ = before;
            checkBlock(arm.body);
        }
        narrowed_ = before;
        forget(s);
        n.exhaustive = hasElse || coversAllNames(*n.subject, subject, covered);
    }

    void checkPatterns(const Type &subject, bool usable, std::vector<ExprPtr> &patterns,
                       std::unordered_set<std::string> &covered)
    {
        for (ExprPtr &pattern : patterns)
        {
            Type type = valueOf(*pattern, &subject);
            if (type == Type::Error || subject == Type::Error || !usable)
                continue;
            if (type != subject)
            {
                error(*pattern, "this pattern is " + quote(type) + " but the value switched on is " + quote(subject));
                continue;
            }
            std::string key = patternKey(*pattern);
            if (!key.empty() && !covered.insert(key).second)
                error(*pattern, "this pattern is already handled by an earlier arm");
        }
    }

    // For a switch with no 'default': true when it is on an enum and names every value, otherwise reports what is
    // missing (false when the subject is not an enum, which then has no way to be complete).
    bool coversAllNames(const Expr &at, const Type &subject, const std::unordered_set<std::string> &covered)
    {
        if (subject.kind != TypeKind::Enum)
            return false;
        std::string missing;
        const std::vector<std::string> &names = enums_.at(subject.name);
        for (size_t i = 0; i < names.size(); ++i)
            if (!covered.count("enum:" + std::to_string(i)))
                missing += (missing.empty() ? "" : ", ") + names[i];
        if (!missing.empty())
            error(at, "this switch does not cover " + missing + ", add the missing names or a 'default' case");
        return missing.empty();
    }

    Type infer(SwitchExpr &n, const Expr &e)
    {
        std::optional<Type> expected = expected_;
        auto before = narrowed_;
        Type subject = valueOf(*n.subject);
        bool usable = subject == Type::Int || subject == Type::Char || subject == Type::String ||
                      subject == Type::Bool || subject.kind == TypeKind::Enum;
        if (subject != Type::Error && !usable)
            error(*n.subject, "cannot switch on a value of type " + quote(subject));
        std::unordered_set<std::string> covered;
        bool hasElse = false;
        std::optional<Type> result;
        std::optional<Type> wanted = expected;
        if (wanted && (*wanted == Type::Error || *wanted == Type::Void))
            wanted.reset();
        for (SwitchValueArm &arm : n.arms)
        {
            hasElse = hasElse || arm.isElse;
            checkPatterns(subject, usable, arm.patterns, covered);
            narrowed_ = before;
            Type value = valueOf(*arm.value, expected ? &*expected : nullptr);
            if (value == Type::Error)
                continue;
            if (wanted)
            {
                if (!assignable(*wanted, value))
                    error(*arm.value, "this arm gives " + quote(value) + " where " + quote(*wanted) + " is expected");
                continue;
            }
            if (!result || assignable(*result, value))
                result = result ? result : value;
            else if (assignable(value, *result))
                result = value;
            else if (value.kind == TypeKind::Null && result->kind != TypeKind::Null)
                result = result->withNullable(true);
            else if (result->kind == TypeKind::Null)
                result = value.withNullable(true);
            else
                error(*arm.value, "this arm gives " + quote(value) + " but the earlier ones give " + quote(*result));
        }
        narrowed_ = before;
        std::unordered_set<std::string> assigned;
        collectAssigned(e, assigned);
        for (const std::string &name : assigned)
            narrowed_.erase(name);
        if (!hasElse && !coversAllNames(*n.subject, subject, covered) && subject.kind != TypeKind::Enum)
            error(e, "a switch that gives a value needs a 'default' case");
        if (wanted)
            return *wanted;
        if (result && result->kind == TypeKind::Null)
            error(e, "'var' cannot tell the type of this switch from 'null'; write the type");
        return result && result->kind != TypeKind::Null ? *result : Type::Error;
    }

    // Identifies literal patterns and enum values so that handling one twice can be reported.
    static std::string patternKey(const Expr &pattern)
    {
        if (auto *member = std::get_if<Member>(&pattern.node); member && member->enumValue >= 0)
            return "enum:" + std::to_string(member->enumValue);
        if (auto *i = std::get_if<IntLit>(&pattern.node))
            return "int:" + std::to_string(i->value);
        if (auto *c = std::get_if<CharLit>(&pattern.node))
            return "char:" + std::to_string(static_cast<int>(c->value));
        if (auto *s = std::get_if<StringLit>(&pattern.node))
            return "str:" + s->value;
        if (auto *b = std::get_if<BoolLit>(&pattern.node))
            return b->value ? "bool:1" : "bool:0";
        return "";
    }

    void check(While &n, const Stmt &s)
    {
        forget(s); // the body runs again after it has assigned
        checkCondition(*n.cond);
        auto atLoop = narrowed_;
        assume(*n.cond, true);
        ++loopDepth_;
        checkBlock(n.body);
        --loopDepth_;
        narrowed_ = atLoop;
    }

    void check(For &n, const Stmt &s)
    {
        scopes_.emplace_back();
        if (n.init)
            checkStmt(*n.init);
        forget(s);
        if (n.cond)
            checkCondition(*n.cond);
        if (n.step)
            checkExpr(*n.step);
        auto atLoop = narrowed_;
        if (n.cond)
            assume(*n.cond, true);
        ++loopDepth_;
        checkBlock(n.body);
        --loopDepth_;
        narrowed_ = atLoop;
        scopes_.pop_back();
    }

    void check(Break &, const Stmt &s)
    {
        if (!loopDepth_)
            error(s, finallyDepth_ ? "cannot leave a 'finally' block with 'break'" : "'break' outside of a loop");
    }

    void check(Continue &, const Stmt &s)
    {
        if (!loopDepth_)
            error(s, finallyDepth_ ? "cannot leave a 'finally' block with 'continue'" : "'continue' outside of a loop");
    }

    void check(Throw &n, const Stmt &)
    {
        Type value = valueOf(*n.value);
        if (value != Type::Error && value != Type::String && value.kind != TypeKind::Class)
            error(*n.value, "'throw' needs a 'string' or an object but got " + quote(value));
        else if (value.nullable)
            error(*n.value, "cannot throw " + quote(value) + ", it may be null");
    }

    void check(Try &n, const Stmt &s)
    {
        auto before = narrowed_;
        checkBlock(n.body);
        narrowed_ = before;
        std::unordered_set<std::string> assignedInTry;
        collectAssigned(n.body, assignedInTry);
        for (const std::string &name : assignedInTry)
            narrowed_.erase(name);
        auto atHandlers = narrowed_;
        std::vector<Type> handled;
        for (CatchClause &clause : n.handlers)
        {
            bool known = resolveType(clause.type, s);
            if (known && clause.type != Type::String && clause.type.kind != TypeKind::Class)
                error(s, "'catch' can receive a 'string' or an object but declares " + quote(clause.type));
            else if (known)
            {
                for (const Type &earlier : handled)
                    if (assignable(earlier, clause.type))
                    {
                        error(s, "this 'catch' is never reached, an earlier one already handles " + quote(clause.type));
                        break;
                    }
                handled.push_back(clause.type);
            }
            scopes_.emplace_back();
            declareVar(clause.name, clause.type, s);
            narrowed_ = atHandlers;
            checkBlock(clause.body);
            scopes_.pop_back();
        }
        narrowed_ = before;
        forget(s);
        if (n.finallyBody)
        {
            int savedLoops = loopDepth_;
            loopDepth_ = 0;
            ++finallyDepth_;
            checkBlock(*n.finallyBody);
            --finallyDepth_;
            loopDepth_ = savedLoops;
        }
    }

    void check(Return &n, const Stmt &s)
    {
        std::optional<Type> value;
        if (n.value)
            value = valueOf(*n.value, currentRet_ ? &*currentRet_ : nullptr);
        if (finallyDepth_)
            error(s, "cannot return from a 'finally' block");
        else if (!currentRet_)
        {
            error(s, "'return' outside of a function");
        }
        else if (*currentRet_ == Type::Void && n.value)
        {
            error(s, "this function does not return a value");
        }
        else if (*currentRet_ != Type::Void && !n.value)
        {
            error(s, "this function must return a value of type " + quote(*currentRet_));
        }
        else if (value && *value != Type::Error && !assignable(*currentRet_, *value))
        {
            error(*n.value, "cannot return " + quote(*value) + " from a function returning " + quote(*currentRet_));
        }
    }

    void check(Block &n, const Stmt &) { checkBlock(n); }

    void check(ImportDecl &, const Stmt &) {}

    void check(EnumDecl &, const Stmt &) {}

    void check(ClassDecl &n, const Stmt &s)
    {
        if (!accepted_.count(&n))
            return;
        if (n.isInterface)
            return;
        Type self = objectType(prefix_ + n.name);
        currentClass_ = self.name;
        const ClassInfo &info = classes_.at(self.name);
        for (FuncDecl &ctor : n.constructors)
        {
            bool callsSuper =
                !ctor.body.stmts.empty() && std::holds_alternative<ExprStmt>(ctor.body.stmts[0]->node) &&
                std::holds_alternative<SuperCall>(std::get<ExprStmt>(ctor.body.stmts[0]->node).expr->node);
            bool baseHasConstructor = !info.base.empty() && classes_.at(info.base).hasConstructor;
            if (baseHasConstructor && !callsSuper)
                error(s, "the constructor of '" + n.name + "' must start with super(...)");
            allowedSuper_ = callsSuper ? std::get<ExprStmt>(ctor.body.stmts[0]->node).expr.get() : nullptr;
            inConstructor_ = true;
            checkFunction(ctor, s, &self);
            inConstructor_ = false;
            allowedSuper_ = nullptr;
            std::unordered_set<std::string> assigned;
            collectAssigned(ctor.body, assigned);
            for (const Param *field : fieldsNeedingValue(self.name, true))
                if (!assigned.count("this." + field->name))
                    error(s, "the constructor of '" + n.name + "' must set the field '" + field->name + "', " +
                                 typeName(field->type) + " cannot be null");
        }
        for (StaticField &item : n.staticFields)
        {
            Param &field = item.field;
            if (item.init)
            {
                Type init = valueOf(*item.init, &field.type);
                if (init != Type::Error && !assignable(field.type, init))
                    error(*item.init, "cannot assign " + quote(init) + " to '" + field.name + "' of type " +
                                          quote(field.type));
            }
            else if (startsNull(field.type))
                error(s, "the static field '" + field.name + "' must be given a value: " + typeName(field.type) +
                             " cannot be null");
        }
        for (FuncDecl &method : n.methods)
            checkFunction(method, s, method.isStatic ? nullptr : &self);
        currentClass_.clear();
    }

    void check(FuncDecl &n, const Stmt &s) { checkFunction(n, s, nullptr); }

    void checkFunction(FuncDecl &n, const Stmt &s, const Type *self)
    {
        if (n.isExtern || n.isAbstract)
            return;
        currentRet_ = n.ret;
        auto savedNarrowed = std::move(narrowed_);
        narrowed_.clear();
        inFunction_ = true;
        scopes_.emplace_back();
        if (self)
            scopes_.back()["this"] = {*self, true, ""};
        for (const Param &p : n.params)
            declareVar(p.name, p.type, s);
        for (StmtPtr &stmt : n.body.stmts)
            checkStmt(*stmt);
        scopes_.pop_back();
        narrowed_ = std::move(savedNarrowed);
        inFunction_ = false;
        currentRet_.reset();
        if (n.ret != Type::Void && !returns(n.body))
            error(s, "function '" + n.name + "' might not return a value");
    }

    Type checkExpr(Expr &e, const Type *expected = nullptr)
    {
        expected_.reset();
        if (expected)
            expected_ = *expected;
        Type type = std::visit([&](auto &node) { return infer(node, e); }, e.node);
        e.type = type;
        return type;
    }

    // Like checkExpr, but the expression must produce a value.
    Type valueOf(Expr &e, const Type *expected = nullptr)
    {
        Type type = checkExpr(e, expected);
        if (type == Type::Void)
        {
            error(e, "expression has no value");
            return Type::Error;
        }
        return type;
    }

    Type infer(IntLit &, const Expr &) { return Type::Int; }
    Type infer(FloatLit &, const Expr &) { return Type::Float; }
    Type infer(StringLit &, const Expr &) { return Type::String; }

    // An object is printed through its own `public func toString() -> string`: the expression becomes a call of it.
    void objectToText(ExprPtr &slot)
    {
        MethodRef found = findMethod(slot->type.name, "toString");
        bool usable = found.info && found.info->methodParams.at("toString").empty() &&
                      found.info->methodReturns.at("toString") == Type::String &&
                      found.info->methodAccess.at("toString") == Access::Public;
        if (!usable)
        {
            error(*slot,
                  "cannot print a value of type " + quote(slot->type) + ": add 'public func toString() -> string'");
            return;
        }
        bool nullable = slot->type.nullable;
        auto call = std::make_unique<Expr>();
        call->line = slot->line;
        call->col = slot->col;
        call->type = nullable ? Type::String.withNullable(true) : Type::String;
        Call node;
        node.callee = "toString";
        node.method = true;
        node.optional = nullable;
        node.args.push_back(std::move(slot));
        call->node = std::move(node);
        slot = std::move(call);
        if (nullable)
        {
            auto fallback = std::make_unique<Expr>();
            fallback->line = slot->line;
            fallback->col = slot->col;
            fallback->type = Type::String;
            fallback->node = StringLit{"null"};
            auto both = std::make_unique<Expr>();
            both->line = slot->line;
            both->col = slot->col;
            both->type = Type::String;
            both->node = Binary{TokenKind::QuestionQuestion, std::move(slot), std::move(fallback)};
            slot = std::move(both);
        }
    }

    Type infer(Template &n, const Expr &)
    {
        for (ExprPtr &part : n.parts)
        {
            Type type = valueOf(*part);
            if (hasMembers(type))
            {
                objectToText(part);
                continue;
            }
            if (type != Type::Error && !printable(type))
                error(*part, "cannot turn a value of type " + quote(type) + " into text");
        }
        return Type::String;
    }

    Type infer(NullLit &, const Expr &) { return Type::Null; }

    bool allowed(Access access, const std::string &owner) const
    {
        if (access == Access::Protected)
            return !currentClass_.empty() && isSubtype(currentClass_, owner);
        return access == Access::Public || currentClass_ == owner;
    }

    Type infer(Member &n, const Expr &e)
    {
        if (auto *id = std::get_if<Ident>(&n.base->node); id && !find(id->name) && visibleEnums_.count(id->name))
        {
            const std::string &enumName = visibleEnums_.at(id->name);
            const std::vector<std::string> &names = enums_.at(enumName);
            auto at = std::find(names.begin(), names.end(), n.name);
            if (at == names.end())
            {
                error(e, "enum '" + id->name + "' has no value '" + n.name + "'");
                return Type::Error;
            }
            n.enumValue = static_cast<int>(at - names.begin());
            return Type::enumType(enumName);
        }
        if (auto *id = std::get_if<Ident>(&n.base->node); id && !find(id->name) && visibleClasses_.count(id->name))
            return inferStaticField(n, e, visibleClasses_.at(id->name));
        Type base = valueOf(*n.base);
        if (base == Type::Error)
            return Type::Error;
        if (!hasMembers(base))
        {
            error(e, "cannot read the field '" + n.name + "' of a value of type " + quote(base));
            return Type::Error;
        }
        if (base.nullable && !n.optional)
        {
            error(e, mayBeNull(base, "read the field '" + n.name + "'"));
            return Type::Error;
        }
        if (!base.nullable && n.optional)
        {
            error(e, "'?.' is not needed here: " + quote(base) + " is never null, write '.'");
            return Type::Error;
        }
        FieldRef found = findField(base.name, n.name);
        if (found.field)
        {
            if (!allowed(found.field->access, found.owner))
                error(e, "the field '" + n.name + "' of '" + shortName(found.owner) + "' is " +
                             accessName(found.field->access));
            return n.optional ? found.field->type.withNullable(true) : found.field->type;
        }
        error(e, findMethod(base.name, n.name).info
                     ? "'" + n.name + "' is a method, call it as " + n.name + "(...)"
                     : kindName(base.name) + " '" + shortName(base.name) + "' has no field '" + n.name + "'");
        return Type::Error;
    }

    Type inferStaticField(Member &n, const Expr &e, const std::string &className)
    {
        for (std::string owner = className; !owner.empty(); owner = classes_.at(owner).base)
            for (const Param &field : classes_.at(owner).staticFields)
                if (field.name == n.name)
                {
                    if (!allowed(field.access, owner))
                        error(e, "the static field '" + n.name + "' of '" + shortName(owner) + "' is " +
                                     accessName(field.access));
                    n.staticSymbol = owner + "." + n.name;
                    return field.type;
                }
        error(e, "class '" + shortName(className) + "' has no static field '" + n.name + "'");
        return Type::Error;
    }

    // Class.name(args): a plain call of a function that belongs to the class, so sema turns it into one.
    Type inferStaticCall(Call &n, const Expr &e, const std::string &className)
    {
        MethodRef found = findMethod(className, n.callee);
        if (!found.info || !found.info->staticMethods.count(n.callee))
        {
            for (size_t i = 1; i < n.args.size(); ++i)
                valueOf(*n.args[i]);
            error(e, found.info ? "'" + n.callee + "' is not static, call it on an object"
                                : "class '" + shortName(className) + "' has no static method '" + n.callee + "'");
            return Type::Error;
        }
        n.args.erase(n.args.begin());
        n.method = false;
        n.symbol = found.owner + "." + n.callee;
        const ClassInfo &info = *found.info;
        const std::vector<Type> &params = info.methodParams.at(n.callee);
        if (!allowed(info.methodAccess.at(n.callee), found.owner))
            error(e, "the method '" + n.callee + "' of '" + shortName(found.owner) + "' is " +
                         accessName(info.methodAccess.at(n.callee)));
        std::vector<Type> argTypes;
        for (size_t i = 0; i < n.args.size(); ++i)
            argTypes.push_back(valueOf(*n.args[i], i < params.size() ? &params[i] : nullptr));
        if (argTypes.size() != params.size())
            error(e, "method '" + n.callee + "' expects " + std::to_string(params.size()) + " argument(s) but got " +
                         std::to_string(argTypes.size()));
        else
            for (size_t i = 0; i < argTypes.size(); ++i)
                if (argTypes[i] != Type::Error && !assignable(params[i], argTypes[i]))
                    error(*n.args[i], "argument " + std::to_string(i + 1) + " of '" + n.callee + "' must be " +
                                          quote(params[i]) + " but is " + quote(argTypes[i]));
        return info.methodReturns.at(n.callee);
    }

    Type infer(ClassLit &n, const Expr &e)
    {
        auto visible = visibleClasses_.find(n.name);
        if (visible == visibleClasses_.end())
        {
            for (FieldInit &init : n.fields)
                valueOf(*init.value);
            error(e, "unknown type '" + n.name + "'");
            return Type::Error;
        }
        n.name = visible->second;
        auto it = classes_.find(n.name);
        if (it->second.isInterface)
        {
            for (FieldInit &init : n.fields)
                valueOf(*init.value);
            error(e, "'" + shortName(n.name) + "' is an interface and cannot be created");
            return Type::Error;
        }
        if (it->second.isAbstract)
        {
            for (FieldInit &init : n.fields)
                valueOf(*init.value);
            error(e, "'" + shortName(n.name) + "' is abstract and cannot be created");
            return Type::Error;
        }
        if (it->second.hasConstructor)
        {
            for (FieldInit &init : n.fields)
                valueOf(*init.value);
            error(e, "class '" + shortName(n.name) + "' has a constructor, create it with new " + shortName(n.name) +
                         "(...)");
            return objectType(n.name);
        }
        std::unordered_set<std::string> seen;
        for (FieldInit &init : n.fields)
        {
            FieldRef found = findField(n.name, init.name);
            const Param *field = found.field;
            Type value = valueOf(*init.value, field ? &field->type : nullptr);
            if (!field)
                error(init, kindName(n.name) + " '" + shortName(n.name) + "' has no field '" + init.name + "'");
            else if (!allowed(field->access, found.owner))
                error(init, "the field '" + init.name + "' of '" + shortName(found.owner) + "' is " +
                                accessName(field->access));
            else if (!seen.insert(init.name).second)
                error(init, "field '" + init.name + "' is given twice");
            else if (value != Type::Error && !assignable(field->type, value))
                error(*init.value, "cannot assign " + quote(value) + " to the field '" + init.name + "' of type " +
                                       quote(field->type));
        }
        for (const Param *field : fieldsNeedingValue(n.name, false))
            if (!seen.count(field->name))
                error(e, "the field '" + field->name + "' needs a value: " + typeName(field->type) +
                             " cannot be null, or declare it as " + typeName(field->type) + "?");
        return objectType(n.name);
    }

    Type infer(New &n, const Expr &e)
    {
        auto visible = visibleClasses_.find(n.name);
        if (visible == visibleClasses_.end())
        {
            for (ExprPtr &arg : n.args)
                valueOf(*arg);
            error(e, "unknown type '" + n.name + "'");
            return Type::Error;
        }
        n.name = visible->second;
        const ClassInfo &info = classes_.at(n.name);
        if (info.isInterface)
        {
            for (ExprPtr &arg : n.args)
                valueOf(*arg);
            error(e, "'" + shortName(n.name) + "' is an interface and cannot be created");
            return Type::Error;
        }
        if (info.isAbstract)
        {
            for (ExprPtr &arg : n.args)
                valueOf(*arg);
            error(e, "'" + shortName(n.name) + "' is abstract and cannot be created");
            return Type::Error;
        }
        Type result = objectType(n.name);
        if (!info.hasConstructor)
        {
            for (ExprPtr &arg : n.args)
                valueOf(*arg);
            error(e, kindName(n.name) + " '" + shortName(n.name) + "' has no constructor, create it as " + shortName(n.name) +
                         " { ... }");
            return result;
        }
        int picked = pickConstructor(n.name, n.args, e);
        if (picked < 0)
            return result;
        n.ctor = picked;
        Access access = info.constructors[picked].access;
        if (!allowed(access, n.name))
            error(e, "the constructor of '" + shortName(n.name) + "' is " + accessName(access) +
                         ", declare it as public constructor");
        return result;
    }

    // Checks the arguments of `new C(...)` or `super(...)` and returns the index of the constructor they select, or -1
    // after reporting why none does.
    int pickConstructor(const std::string &className, std::vector<ExprPtr> &args, const Expr &e)
    {
        const std::vector<ClassInfo::Constructor> &all = classes_.at(className).constructors;
        std::vector<int> sameCount;
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].params.size() == args.size())
                sameCount.push_back(static_cast<int>(i));
        std::vector<Type> argTypes;
        for (size_t i = 0; i < args.size(); ++i)
            argTypes.push_back(valueOf(*args[i], sameCount.size() == 1 ? &all[sameCount[0]].params[i] : nullptr));
        std::string name = shortName(className);
        if (sameCount.empty())
        {
            error(e, all.size() == 1 ? "the constructor of '" + name + "' expects " +
                                           std::to_string(all[0].params.size()) + " argument(s) but got " +
                                           std::to_string(args.size())
                                     : "no constructor of '" + name + "' takes " + std::to_string(args.size()) +
                                           " argument(s)");
            return -1;
        }
        if (std::find(argTypes.begin(), argTypes.end(), Type::Error) != argTypes.end())
            return -1;
        std::vector<int> fits, exact;
        for (int candidate : sameCount)
        {
            bool fit = true;
            for (size_t i = 0; i < args.size(); ++i)
                fit = fit && assignable(all[candidate].params[i], argTypes[i]);
            if (fit)
                fits.push_back(candidate);
            if (fit && all[candidate].params == argTypes)
                exact.push_back(candidate);
        }
        if (exact.size() == 1)
            return exact[0];
        if (fits.size() == 1)
            return fits[0];
        if (fits.empty())
        {
            if (sameCount.size() != 1)
            {
                std::string given;
                for (const Type &t : argTypes)
                    given += (given.empty() ? "" : ", ") + typeName(t);
                error(e, "no constructor of '" + name + "' accepts (" + given + ")");
                return -1;
            }
            for (size_t i = 0; i < args.size(); ++i)
                if (!assignable(all[sameCount[0]].params[i], argTypes[i]))
                    error(*args[i], "argument " + std::to_string(i + 1) + " of the constructor must be " +
                                        quote(all[sameCount[0]].params[i]) + " but is " + quote(argTypes[i]));
            return -1;
        }
        error(e, "the arguments fit several constructors of '" + name + "', convert one of them to choose");
        return -1;
    }

    Type infer(SuperCall &n, const Expr &e)
    {
        std::string baseName = currentClass_.empty() ? "" : classes_.at(currentClass_).base;
        const ClassInfo *base = baseName.empty() ? nullptr : &classes_.at(baseName);
        if (&e != allowedSuper_ || !base->hasConstructor)
        {
            for (ExprPtr &arg : n.args)
                valueOf(*arg);
            error(e, &e != allowedSuper_ ? "super(...) can only be the first statement of a constructor"
                                         : "'" + shortName(baseName) + "' has no constructor to call");
            return Type::Void;
        }
        int picked = pickConstructor(baseName, n.args, e);
        if (picked >= 0)
        {
            n.ctor = picked;
            if (!allowed(base->constructors[picked].access, baseName))
                error(e, "the constructor of '" + shortName(baseName) + "' is private");
        }
        return Type::Void;
    }

    Type infer(CharLit &, const Expr &) { return Type::Char; }
    Type infer(BoolLit &, const Expr &) { return Type::Bool; }

    Type infer(Ident &n, const Expr &e)
    {
        const Type *type = variable(n.name, e);
        if (const Symbol *symbol = type ? findSymbol(n.name) : nullptr)
            n.symbol = symbol->symbol;
        if (!type)
            return Type::Error;
        return type->nullable && narrowed_.count(n.name) ? type->withNullable(false) : *type;
    }

    Type infer(Unary &n, const Expr &e)
    {
        Type operand = valueOf(*n.operand);
        if (operand == Type::Error)
            return Type::Error;
        bool ok = n.op == TokenKind::Minus ? isNumeric(operand) : operand == Type::Bool;
        if (!ok)
        {
            error(e, "operator " + quote(n.op) + " cannot be applied to " + quote(operand));
            return Type::Error;
        }
        return operand;
    }

    Type infer(Binary &n, const Expr &e)
    {
        Type l = valueOf(*n.lhs);
        auto atRight = narrowed_;
        if (n.op == TokenKind::AndAnd || n.op == TokenKind::OrOr)
            assume(*n.lhs, n.op == TokenKind::AndAnd);
        Type r = valueOf(*n.rhs, n.op == TokenKind::QuestionQuestion && l.nullable ? &l : nullptr);
        narrowed_ = atRight;
        if (l == Type::Error || r == Type::Error)
            return Type::Error;
        if (n.op == TokenKind::QuestionQuestion)
        {
            Type base = l.withNullable(false);
            auto *id = std::get_if<Ident>(&n.lhs->node);
            if (!l.nullable && !(id && narrowed_.count(id->name)))
                error(e, "'\?\?' is not needed here: " + quote(l) + " is never null");
            else if (!l.nullable)
                return l;
            else if (assignable(base, r))
                return base;
            else if (assignable(l, r))
                return l;
            else
                error(e, "the right side of '\?\?' must be " + quote(base) + " but is " + quote(r));
            return Type::Error;
        }
        if (n.op == TokenKind::Eq || n.op == TokenKind::NotEq)
        {
            bool leftNull = l.kind == TypeKind::Null, rightNull = r.kind == TypeKind::Null;
            if (leftNull || rightNull)
            {
                const Type &other = leftNull ? r : l;
                const Expr &otherExpr = leftNull ? *n.rhs : *n.lhs;
                auto *id = std::get_if<Ident>(&otherExpr.node);
                bool narrowedHere = id && narrowed_.count(id->name);
                if (!other.nullable && other.kind != TypeKind::Null && !narrowedHere)
                {
                    error(e, "this value can never be null, it is " + quote(other));
                    return Type::Error;
                }
                return Type::Bool;
            }
            if (l.nullable || r.nullable)
            {
                error(e, "a nullable value can only be compared with null; check it first or use '\?\?'");
                return Type::Error;
            }
        }
        bool numeric = isNumeric(l) && isNumeric(r);
        switch (n.op)
        {
        case TokenKind::Plus:
        case TokenKind::Minus:
        case TokenKind::Star:
        case TokenKind::Slash:
            if (numeric)
                return arithmetic(l, r);
            if (n.op == TokenKind::Plus && l == Type::String && r == Type::String)
                return Type::String;
            break;
        case TokenKind::Percent:
            if (l == Type::Int && r == Type::Int)
                return Type::Int;
            break;
        case TokenKind::Lt:
        case TokenKind::Gt:
        case TokenKind::Le:
        case TokenKind::Ge:
            if (numeric || (l == Type::String && r == Type::String))
                return Type::Bool;
            break;
        case TokenKind::Eq:
        case TokenKind::NotEq:
            if (l.kind == TypeKind::Struct && r.kind == TypeKind::Struct && l == r && !l.nullable)
            {
                std::string bad = incomparableField(l);
                if (!bad.empty())
                {
                    error(e, "cannot compare values of " + quote(l) + ": " + bad);
                    return Type::Error;
                }
                return Type::Bool;
            }
            if (l.kind == TypeKind::Struct && r.kind == TypeKind::Struct && (l.nullable || r.nullable))
                break;
            if (numeric || (l == r && isScalar(l)) || (isObjectish(l) && isObjectish(r)))
                return Type::Bool;
            break;
        case TokenKind::AndAnd:
        case TokenKind::OrOr:
            if (l == Type::Bool && r == Type::Bool)
                return Type::Bool;
            break;
        default:
            break;
        }
        error(e, "operator " + quote(n.op) + " cannot be applied to " + quote(l) + " and " + quote(r));
        return Type::Error;
    }

    static std::string targetName(const Expr &target)
    {
        auto *id = std::get_if<Ident>(&target.node);
        return id ? "'" + id->name + "'" : "an element";
    }

    // The variable a chain like a.b.c of struct fields starts at, or null when it starts elsewhere.
    static const Expr *structRoot(const Expr &e)
    {
        if (std::holds_alternative<Ident>(e.node))
            return &e;
        auto *member = std::get_if<Member>(&e.node);
        return member && member->base->type.kind == TypeKind::Struct ? structRoot(*member->base) : nullptr;
    }

    // String elements are read-only: string literals live in constant memory.
    bool writable(const Expr &target)
    {
        if (auto *id = std::get_if<Ident>(&target.node); id && isConstant(id->name))
        {
            error(target, "cannot assign to the constant '" + id->name + "'");
            return false;
        }
        if (auto *member = std::get_if<Member>(&target.node); member && member->enumValue >= 0)
        {
            error(target, "cannot assign to an enum value");
            return false;
        }
        if (auto *member = std::get_if<Member>(&target.node); member && finalStatics_.count(member->staticSymbol))
        {
            error(target, "the static field '" + member->name + "' is final");
            return false;
        }
        if (auto *member = std::get_if<Member>(&target.node); member && hasMembers(member->base->type))
        {
            FieldRef found = findField(member->base->type.name, member->name);
            auto *self = std::get_if<Ident>(&member->base->node);
            if (found.field && found.field->isFinal && !(inConstructor_ && self && self->name == "this"))
            {
                error(target, "the field '" + member->name + "' is final and can only be set in a constructor");
                return false;
            }
            if (member->base->type.kind == TypeKind::Struct)
                if (const Expr *root = structRoot(*member->base); root && isConstant(std::get<Ident>(root->node).name) &&
                                                                  std::get<Ident>(root->node).name != "this")
                {
                    error(target, "cannot change a field of the constant '" + std::get<Ident>(root->node).name + "'");
                    return false;
                }
        }
        auto *index = std::get_if<Index>(&target.node);
        if (index && index->base->type == Type::String)
        {
            error(target, "cannot modify a character of a string, strings are read-only");
            return false;
        }
        return true;
    }

    Type infer(Index &n, const Expr &e)
    {
        Type base = valueOf(*n.base);
        Type index = valueOf(*n.index);
        if (index != Type::Error && index != Type::Int)
            error(*n.index, "index must be 'int' but is " + quote(index));
        if (base == Type::Error)
            return Type::Error;
        if (base.nullable)
        {
            error(e, mayBeNull(base, "index a value"));
            return Type::Error;
        }
        if (base == Type::String)
            return Type::Char;
        if (base.kind == TypeKind::Array || base.kind == TypeKind::List)
            return *base.elem;
        error(e, "cannot index a value of type " + quote(base));
        return Type::Error;
    }

    Type infer(ArrayLit &n, const Expr &e)
    {
        std::optional<Type> expected = expected_;
        bool fixed = expected && expected->kind == TypeKind::Array;
        std::optional<Type> elem;
        if (fixed || (expected && expected->kind == TypeKind::List))
            elem = *expected->elem;
        if (fixed && static_cast<long long>(n.elems.size()) != expected->length)
            error(e, "an array of length " + std::to_string(expected->length) +
                         " needs exactly that many elements, got " + std::to_string(n.elems.size()));
        for (ExprPtr &x : n.elems)
        {
            Type t = valueOf(*x, elem ? &*elem : nullptr);
            if (t == Type::Error)
                continue;
            if (!elem && t == Type::Null)
            {
                error(*x, "cannot tell the element type of 'null' here; write it as a typed declaration");
                continue;
            }
            if (!elem)
                elem = t;
            else if (!assignable(*elem, t))
                error(*x, "element must be " + quote(*elem) + " but is " + quote(t));
        }
        if (fixed)
            return expected->withNullable(false);
        if (!elem)
        {
            error(e, "cannot tell the element type of an empty list here; write it as a typed declaration, "
                     "like int[] xs = [];");
            return Type::Error;
        }
        return Type::list(*elem);
    }

    Type infer(Assign &n, const Expr &e)
    {
        Type target = checkExpr(*n.target);
        auto *name = std::get_if<Ident>(&n.target->node);
        if (name && find(name->name))
            n.target->type = target = *find(name->name); // a narrowed variable may be assigned null again
        Type value = valueOf(*n.value, n.op == TokenKind::Assign ? &target : nullptr);
        if (target == Type::Error || value == Type::Error || !writable(*n.target))
            return Type::Error;
        if (name && n.op == TokenKind::Assign)
        {
            narrowed_.erase(name->name);
            if (value.kind != TypeKind::Null && !value.nullable)
                narrow(name->name);
        }
        if (n.op == TokenKind::Assign)
        {
            if (!assignable(target, value))
                error(e,
                      "cannot assign " + quote(value) + " to " + targetName(*n.target) + " of type " + quote(target));
        }
        else if (n.op == TokenKind::PlusAssign && target == Type::String && value == Type::String)
        {
        }
        else if (!isNumeric(target) || !isNumeric(value) || !assignable(target, arithmetic(target, value)))
        {
            error(e, "operator " + quote(n.op) + " cannot be applied to " + quote(target) + " and " + quote(value));
        }
        return target;
    }

    Type infer(IncDec &n, const Expr &e)
    {
        Type target = checkExpr(*n.target);
        if (target == Type::Error || !writable(*n.target))
            return Type::Error;
        if (!isNumeric(target))
        {
            error(e, "operator " + quote(n.op) + " cannot be applied to " + quote(target));
            return Type::Error;
        }
        return target;
    }

    // Built-ins whose signature depends on the argument types.
    Type inferGeneric(Call &n, const Expr &e, std::vector<Type> &args)
    {
        static const std::unordered_map<std::string, size_t> arity = {
            {"toString", 1}, {"len", 1}, {"push", 2}, {"pop", 1}};
        if (n.callee == "print" || n.callee == "toString")
        {
            for (size_t i = 0; i < args.size(); ++i)
            {
                if (hasMembers(args[i]))
                {
                    objectToText(n.args[i]);
                    args[i] = Type::String;
                }
                else if (args[i] != Type::Error && !printable(args[i]))
                {
                    error(*n.args[i], "cannot print a value of type " + quote(args[i]));
                }
            }
        }
        else if (!args.empty() && args[0].nullable)
        {
            error(*n.args[0], mayBeNull(args[0], "use '" + n.callee + "' on a value"));
            return Type::Error;
        }
        auto required = arity.find(n.callee);
        if (required != arity.end() && args.size() != required->second)
        {
            size_t receiver = n.method ? 1 : 0;
            error(e, "'" + n.callee + "' expects " + std::to_string(required->second - receiver) +
                         " argument(s) but got " + std::to_string(args.size() - receiver));
            return Type::Error;
        }
        if (std::find(args.begin(), args.end(), Type::Error) != args.end())
            return n.callee == "pop" || n.callee == "len" ? Type::Error : funcs_.at(n.callee).ret;
        if (n.callee == "len" && args[0] != Type::String && isScalar(args[0]))
        {
            error(e, "'len' expects a string, an array or a list but got " + quote(args[0]));
            return Type::Error;
        }
        if ((n.callee == "push" || n.callee == "pop") && args[0].kind != TypeKind::List)
        {
            error(*n.args[0], "'" + n.callee + "' needs a list (like int[]) but got " + quote(args[0]));
            return Type::Error;
        }
        if (n.callee == "push" && !assignable(*args[0].elem, args[1]))
            error(*n.args[1], "cannot push " + quote(args[1]) + " into " + quote(args[0]));
        return n.callee == "pop" ? *args[0].elem : funcs_.at(n.callee).ret;
    }

    // value.method(args) on an object: args[0] is the receiver, already checked.
    Type inferMethodCall(Call &n, const Expr &e, const std::string &lookupFrom)
    {
        MethodRef found = findMethod(lookupFrom, n.callee);
        std::vector<Type> argTypes;
        for (size_t i = 1; i < n.args.size(); ++i)
        {
            const std::vector<Type> *params = found.info ? &found.info->methodParams.at(n.callee) : nullptr;
            argTypes.push_back(valueOf(*n.args[i], params && i - 1 < params->size() ? &(*params)[i - 1] : nullptr));
        }
        if (!found.info)
        {
            error(e, kindName(lookupFrom) + " '" + shortName(lookupFrom) + "' has no method '" + n.callee + "'");
            return Type::Error;
        }
        const ClassInfo &info = *found.info;
        auto params = info.methodParams.find(n.callee);
        if (info.staticMethods.count(n.callee))
            error(e, "'" + n.callee + "' is static, call it as " + shortName(found.owner) + "." + n.callee + "(...)");
        if (n.isSuper)
            n.symbol = found.owner;
        if (n.isSuper && info.abstractMethods.count(n.callee))
            error(e, "'" + n.callee + "' is abstract in '" + shortName(found.owner) + "' and has no code to call");
        if (!allowed(info.methodAccess.at(n.callee), found.owner))
            error(e, "the method '" + n.callee + "' of '" + shortName(found.owner) + "' is " +
                         accessName(info.methodAccess.at(n.callee)));
        if (argTypes.size() != params->second.size())
        {
            error(e, "method '" + n.callee + "' expects " + std::to_string(params->second.size()) +
                         " argument(s) but got " + std::to_string(argTypes.size()));
            return info.methodReturns.at(n.callee);
        }
        for (size_t i = 0; i < argTypes.size(); ++i)
            if (argTypes[i] != Type::Error && !assignable(params->second[i], argTypes[i]))
                error(*n.args[i + 1], "argument " + std::to_string(i + 1) + " of '" + n.callee + "' must be " +
                                          quote(params->second[i]) + " but is " + quote(argTypes[i]));
        return info.methodReturns.at(n.callee);
    }

    Type infer(Call &n, const Expr &e)
    {
        Type result = inferCall(n, e);
        if (!n.method && !builtins_.count(n.callee))
            dropNarrowedGlobals(); // the function may have assigned any global
        return result;
    }

    Type inferCall(Call &n, const Expr &e)
    {
        static const std::unordered_set<std::string> methods = {"len", "push", "pop"};
        std::optional<Type> receiver;
        if (n.method)
        {
            if (n.isSuper && (currentClass_.empty() || classes_.at(currentClass_).base.empty()))
            {
                for (size_t i = 1; i < n.args.size(); ++i)
                    checkExpr(*n.args[i]);
                error(e, "super can only be used in a method of a class that extends another class");
                return Type::Error;
            }
            if (auto *id = std::get_if<Ident>(&n.args[0]->node);
                id && !n.isSuper && !find(id->name) && visibleClasses_.count(id->name))
                return inferStaticCall(n, e, visibleClasses_.at(id->name));
            receiver = valueOf(*n.args[0]);
            if (hasMembers(*receiver))
            {
                if (receiver->nullable && !n.optional)
                {
                    for (size_t i = 1; i < n.args.size(); ++i)
                        checkExpr(*n.args[i]);
                    error(e, mayBeNull(*receiver, "call '" + n.callee + "'"));
                    return Type::Error;
                }
                if (!receiver->nullable && n.optional)
                {
                    error(e, "'?.' is not needed here: " + quote(*receiver) + " is never null, write '.'");
                    return Type::Error;
                }
                Type result = inferMethodCall(n, e, n.isSuper ? classes_.at(currentClass_).base : receiver->name);
                return n.optional && result != Type::Void && result != Type::Error ? result.withNullable(true) : result;
            }
            if (n.optional)
            {
                bool textOrList = receiver->kind == TypeKind::String || receiver->kind == TypeKind::Array ||
                                  receiver->kind == TypeKind::List;
                if (n.callee == "len" && receiver->nullable && textOrList && n.args.size() == 1)
                    return Type::Int.withNullable(true);
                error(e, "'?.' works on objects, and on len() of a nullable string or list");
                return Type::Error;
            }
        }
        if (n.method != (methods.count(n.callee) > 0))
        {
            for (size_t i = receiver ? 1 : 0; i < n.args.size(); ++i)
                checkExpr(*n.args[i]);
            error(e, n.method ? "'" + n.callee + "' is not a method"
                              : "'" + n.callee + "' is a method: write value." + n.callee + "(...)");
            return Type::Error;
        }
        auto visible = visibleFuncs_.find(n.callee);
        auto it = visible == visibleFuncs_.end() ? funcs_.end() : funcs_.find(visible->second);
        if (it == funcs_.end())
        {
            for (ExprPtr &arg : n.args)
                checkExpr(*arg);
            error(e, find(n.callee) ? "'" + n.callee + "' is a variable, not a function"
                                    : "undeclared function '" + n.callee + "'");
            return Type::Error;
        }

        const FuncSig &sig = it->second;
        if (!builtins_.count(n.callee))
            n.symbol = visible->second;
        std::vector<Type> argTypes;
        for (size_t i = 0; i < n.args.size(); ++i)
        {
            const Type *expected = nullptr;
            if (!sig.anyArgs && i < sig.params.size())
                expected = &sig.params[i];
            else if (n.callee == "push" && i == 1 && argTypes[0].kind == TypeKind::List)
                expected = argTypes[0].elem.get();
            argTypes.push_back(i == 0 && receiver ? *receiver : valueOf(*n.args[i], expected));
        }

        if (sig.anyArgs)
            return inferGeneric(n, e, argTypes);
        if (n.args.size() != sig.params.size())
        {
            error(e, "function '" + n.callee + "' expects " + std::to_string(sig.params.size()) +
                         " argument(s) but got " + std::to_string(n.args.size()));
            return sig.ret;
        }
        for (size_t i = 0; i < argTypes.size(); ++i)
            if (argTypes[i] != Type::Error && !assignable(sig.params[i], argTypes[i]))
                error(*n.args[i], "argument " + std::to_string(i + 1) + " of '" + n.callee + "' must be " +
                                      quote(sig.params[i]) + " but is " + quote(argTypes[i]));
        return sig.ret;
    }
};

} // namespace

std::vector<Diagnostic> analyze(Project &project)
{
    return Analyzer(project).run();
}
