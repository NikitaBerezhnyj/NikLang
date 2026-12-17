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
    bool hasConstructor = false;
    std::vector<Type> constructorParams;
    Access constructorAccess = Access::Private;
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
    return to == from || (to == Type::Float && from == Type::Int) ||
           (to.kind == TypeKind::Class && from.kind == TypeKind::Null);
}

// Objects and null have no text form; arrays of them do not either.
bool printable(const Type &t)
{
    if (t.elem && t.elem->kind == TypeKind::Enum)
        return false;
    if (t.kind == TypeKind::Class || t.kind == TypeKind::Null)
        return false;
    return t.elem ? printable(*t.elem) : true;
}

bool isObjectish(const Type &t)
{
    return t.kind == TypeKind::Class || t.kind == TypeKind::Null;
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
    std::optional<Type> currentRet_;     // set while checking a function body
    const Expr *allowedSuper_ = nullptr; // the super(...) call that opens the constructor being checked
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

    void declareVar(const std::string &name, Type type, const Stmt &at, bool isConst = false)
    {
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
            type = Type::enumType(en->second);
            return true;
        }
        auto visible = visibleClasses_.find(type.name);
        if (visible == visibleClasses_.end())
        {
            error(at, "unknown type '" + type.name + "'");
            return false;
        }
        type.name = visible->second;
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
        return basicAssignable(to, from) ||
               (to.kind == TypeKind::Class && from.kind == TypeKind::Class && isSubtype(from.name, to.name));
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
                if (implemented == sup)
                    return true;
            name = it->second.base;
        }
        return false;
    }

    struct FieldRef
    {
        const Param *field = nullptr;
        std::string owner;
    };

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
        for (const std::string &name : import.names)
        {
            auto found = offered.find(name);
            if (found == offered.end())
            {
                error(at, "'" + import.from + "' does not export '" + name + "'");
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
        accepted_.insert(&cls);
        if (cls.exported)
            exports_[module_][cls.name] = {Export::Kind::Class, prefix_ + cls.name};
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
        for (auto it = info.interfaces.begin(); it != info.interfaces.end();)
        {
            if (classes_.at(*it).isInterface)
                ++it;
            else
            {
                error(at, "'" + shortName(*it) + "' is a class, write 'extends' instead of 'implements'");
                it = info.interfaces.erase(it);
            }
        }
        cls.interfaces = info.interfaces;
        if (cls.isInterface)
        {
            if (!cls.constructors.empty())
                error(at, "an interface cannot have a constructor");
            return;
        }
        const ClassInfo *base = info.base.empty() ? nullptr : &classes_.at(info.base);
        for (const Param &field : info.fields)
            if (base && findField(info.base, field.name).field)
                error(at, "field '" + field.name + "' is already declared in '" + shortName(info.base) + "'");
        if (base && base->hasConstructor && cls.constructors.empty())
            error(at, "class '" + cls.name + "' needs a constructor that calls super(...), because '" +
                          shortName(info.base) + "' has one");
        for (const FuncDecl &method : cls.methods)
        {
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
            if (!method.isOverride)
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
        for (const std::string &name : info.interfaces)
        {
            const ClassInfo &iface = classes_.at(name);
            for (const std::string &method : iface.methodOrder)
            {
                MethodRef impl = findMethod(self, method);
                if (!impl.info)
                    error(at,
                          "class '" + cls.name + "' does not implement '" + method + "' of '" + shortName(name) + "'");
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
            info.methodOrder.push_back(method.name);
            info.methodReturns.insert({method.name, ok ? method.ret : Type::Error});
        }
        if (cls.constructors.size() > 1)
            error(at, "class '" + cls.name + "' has more than one constructor");
        if (!cls.constructors.empty())
        {
            FuncDecl &ctor = cls.constructors[0];
            info.hasConstructor = true;
            info.constructorAccess = ctor.access;
            for (Param &p : ctor.params)
            {
                resolveType(p.type, at);
                info.constructorParams.push_back(p.type);
            }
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
            declareVar(n.name, n.type, s, n.isConst);
            return;
        }
        resolveType(n.type, s);
        if (n.init)
        {
            Type init = valueOf(*n.init, &n.type);
            if (init != Type::Error && !assignable(n.type, init))
                error(*n.init, "cannot assign " + quote(init) + " to '" + n.name + "' of type " + quote(n.type));
        }
        declareVar(n.name, n.type, s, n.isConst);
    }

    void check(ExprStmt &n, const Stmt &) { checkExpr(*n.expr); }

    void check(If &n, const Stmt &)
    {
        for (IfBranch &branch : n.branches)
        {
            checkCondition(*branch.cond);
            checkBlock(branch.body);
        }
        if (n.otherwise)
            checkBlock(*n.otherwise);
    }

    void check(Switch &n, const Stmt &)
    {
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
            for (ExprPtr &pattern : arm.patterns)
            {
                Type type = valueOf(*pattern, &subject);
                if (type == Type::Error || subject == Type::Error || !usable)
                    continue;
                if (type != subject)
                {
                    error(*pattern,
                          "this pattern is " + quote(type) + " but the value switched on is " + quote(subject));
                    continue;
                }
                std::string key = patternKey(*pattern);
                if (!key.empty() && !covered.insert(key).second)
                    error(*pattern, "this pattern is already handled by an earlier arm");
            }
            checkBlock(arm.body);
        }
        n.exhaustive = hasElse;
        if (subject.kind == TypeKind::Enum && !hasElse)
        {
            std::string missing;
            const std::vector<std::string> &names = enums_.at(subject.name);
            for (size_t i = 0; i < names.size(); ++i)
                if (!covered.count("enum:" + std::to_string(i)))
                    missing += (missing.empty() ? "" : ", ") + names[i];
            if (missing.empty())
                n.exhaustive = true;
            else
                error(*n.subject,
                      "this switch does not cover " + missing + ", add the missing names or a 'default' case");
        }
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

    void check(While &n, const Stmt &)
    {
        checkCondition(*n.cond);
        ++loopDepth_;
        checkBlock(n.body);
        --loopDepth_;
    }

    void check(For &n, const Stmt &)
    {
        scopes_.emplace_back();
        if (n.init)
            checkStmt(*n.init);
        if (n.cond)
            checkCondition(*n.cond);
        if (n.step)
            checkExpr(*n.step);
        ++loopDepth_;
        checkBlock(n.body);
        --loopDepth_;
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
    }

    void check(Try &n, const Stmt &s)
    {
        checkBlock(n.body);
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
            checkBlock(clause.body);
            scopes_.pop_back();
        }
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
        Type self = Type::classType(prefix_ + n.name);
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
            checkFunction(ctor, s, &self);
            allowedSuper_ = nullptr;
        }
        for (FuncDecl &method : n.methods)
            checkFunction(method, s, &self);
        currentClass_.clear();
    }

    void check(FuncDecl &n, const Stmt &s) { checkFunction(n, s, nullptr); }

    void checkFunction(FuncDecl &n, const Stmt &s, const Type *self)
    {
        if (n.isExtern)
            return;
        currentRet_ = n.ret;
        scopes_.emplace_back();
        if (self)
            scopes_.back()["this"] = {*self, true, ""};
        for (const Param &p : n.params)
            declareVar(p.name, p.type, s);
        for (StmtPtr &stmt : n.body.stmts)
            checkStmt(*stmt);
        scopes_.pop_back();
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
        auto call = std::make_unique<Expr>();
        call->line = slot->line;
        call->col = slot->col;
        call->type = Type::String;
        Call node;
        node.callee = "toString";
        node.method = true;
        node.args.push_back(std::move(slot));
        call->node = std::move(node);
        slot = std::move(call);
    }

    Type infer(Template &n, const Expr &)
    {
        for (ExprPtr &part : n.parts)
        {
            Type type = valueOf(*part);
            if (type.kind == TypeKind::Class)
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
        Type base = valueOf(*n.base);
        if (base == Type::Error)
            return Type::Error;
        if (base.kind != TypeKind::Class)
        {
            error(e, "cannot read the field '" + n.name + "' of a value of type " + quote(base));
            return Type::Error;
        }
        FieldRef found = findField(base.name, n.name);
        if (found.field)
        {
            if (!allowed(found.field->access, found.owner))
                error(e, "the field '" + n.name + "' of '" + shortName(found.owner) + "' is " +
                             accessName(found.field->access));
            return found.field->type;
        }
        error(e, findMethod(base.name, n.name).info
                     ? "'" + n.name + "' is a method, call it as " + n.name + "(...)"
                     : "class '" + shortName(base.name) + "' has no field '" + n.name + "'");
        return Type::Error;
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
        if (it->second.hasConstructor)
        {
            for (FieldInit &init : n.fields)
                valueOf(*init.value);
            error(e, "class '" + shortName(n.name) + "' has a constructor, create it with new " + shortName(n.name) +
                         "(...)");
            return Type::classType(n.name);
        }
        std::unordered_set<std::string> seen;
        for (FieldInit &init : n.fields)
        {
            FieldRef found = findField(n.name, init.name);
            const Param *field = found.field;
            Type value = valueOf(*init.value, field ? &field->type : nullptr);
            if (!field)
                error(init, "class '" + shortName(n.name) + "' has no field '" + init.name + "'");
            else if (!allowed(field->access, found.owner))
                error(init, "the field '" + init.name + "' of '" + shortName(found.owner) + "' is " +
                                accessName(field->access));
            else if (!seen.insert(init.name).second)
                error(init, "field '" + init.name + "' is given twice");
            else if (value != Type::Error && !assignable(field->type, value))
                error(*init.value, "cannot assign " + quote(value) + " to the field '" + init.name + "' of type " +
                                       quote(field->type));
        }
        return Type::classType(n.name);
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
        std::vector<Type> argTypes;
        for (size_t i = 0; i < n.args.size(); ++i)
            argTypes.push_back(valueOf(*n.args[i], info.hasConstructor && i < info.constructorParams.size()
                                                       ? &info.constructorParams[i]
                                                       : nullptr));
        Type result = Type::classType(n.name);
        if (!info.hasConstructor)
        {
            error(e, "class '" + shortName(n.name) + "' has no constructor, create it as " + shortName(n.name) +
                         " { ... }");
            return result;
        }
        if (!allowed(info.constructorAccess, n.name))
            error(e, "the constructor of '" + shortName(n.name) + "' is " + accessName(info.constructorAccess) +
                         ", declare it as public constructor");
        if (argTypes.size() != info.constructorParams.size())
        {
            error(e, "the constructor of '" + shortName(n.name) + "' expects " +
                         std::to_string(info.constructorParams.size()) + " argument(s) but got " +
                         std::to_string(argTypes.size()));
            return result;
        }
        for (size_t i = 0; i < argTypes.size(); ++i)
            if (argTypes[i] != Type::Error && !assignable(info.constructorParams[i], argTypes[i]))
                error(*n.args[i], "argument " + std::to_string(i + 1) + " of the constructor must be " +
                                      quote(info.constructorParams[i]) + " but is " + quote(argTypes[i]));
        return result;
    }

    Type infer(SuperCall &n, const Expr &e)
    {
        std::string baseName = currentClass_.empty() ? "" : classes_.at(currentClass_).base;
        const ClassInfo *base = baseName.empty() ? nullptr : &classes_.at(baseName);
        for (size_t i = 0; i < n.args.size(); ++i)
            valueOf(*n.args[i], base && i < base->constructorParams.size() ? &base->constructorParams[i] : nullptr);
        if (&e != allowedSuper_)
            error(e, "super(...) can only be the first statement of a constructor");
        else if (!base->hasConstructor)
            error(e, "'" + shortName(baseName) + "' has no constructor to call");
        else if (n.args.size() != base->constructorParams.size())
            error(e, "the constructor of '" + shortName(baseName) + "' expects " +
                         std::to_string(base->constructorParams.size()) + " argument(s) but got " +
                         std::to_string(n.args.size()));
        else
        {
            for (size_t i = 0; i < n.args.size(); ++i)
                if (n.args[i]->type != Type::Error && !assignable(base->constructorParams[i], n.args[i]->type))
                    error(*n.args[i], "argument " + std::to_string(i + 1) + " of the constructor must be " +
                                          quote(base->constructorParams[i]) + " but is " + quote(n.args[i]->type));
            if (!allowed(base->constructorAccess, baseName))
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
        return type ? *type : Type::Error;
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
        Type r = valueOf(*n.rhs);
        if (l == Type::Error || r == Type::Error)
            return Type::Error;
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
            return *expected;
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
        Type value = valueOf(*n.value, n.op == TokenKind::Assign ? &target : nullptr);
        if (target == Type::Error || value == Type::Error || !writable(*n.target))
            return Type::Error;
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
            for (size_t i = 0; i < args.size(); ++i)
                if (args[i].kind == TypeKind::Class)
                {
                    objectToText(n.args[i]);
                    args[i] = Type::String;
                }
                else if (args[i] != Type::Error && !printable(args[i]))
                    error(*n.args[i], "cannot print a value of type " + quote(args[i]));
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
            error(e, "class '" + shortName(lookupFrom) + "' has no method '" + n.callee + "'");
            return Type::Error;
        }
        const ClassInfo &info = *found.info;
        auto params = info.methodParams.find(n.callee);
        if (n.isSuper)
            n.symbol = found.owner;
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
            receiver = valueOf(*n.args[0]);
            if (receiver->kind == TypeKind::Class)
                return inferMethodCall(n, e, n.isSuper ? classes_.at(currentClass_).base : receiver->name);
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
