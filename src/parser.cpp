#include "parser.hpp"

#include "utf8.hpp"

#include <stdexcept>

namespace
{

struct Abort
{
};

struct InfixInfo
{
    int lbp; // left binding power: how strongly the operator pulls the left operand
    bool rightAssoc;
};

constexpr int UnaryBp = 9;

std::optional<InfixInfo> infixInfo(TokenKind kind)
{
    switch (kind)
    {
    case TokenKind::Assign:
    case TokenKind::PlusAssign:
    case TokenKind::MinusAssign:
    case TokenKind::StarAssign:
    case TokenKind::SlashAssign:
        return InfixInfo{1, true};
    case TokenKind::QuestionQuestion:
        return InfixInfo{2, true};
    case TokenKind::OrOr:
        return InfixInfo{3, false};
    case TokenKind::AndAnd:
        return InfixInfo{4, false};
    case TokenKind::Eq:
    case TokenKind::NotEq:
        return InfixInfo{5, false};
    case TokenKind::Lt:
    case TokenKind::Gt:
    case TokenKind::Le:
    case TokenKind::Ge:
        return InfixInfo{6, false};
    case TokenKind::Plus:
    case TokenKind::Minus:
        return InfixInfo{7, false};
    case TokenKind::Star:
    case TokenKind::Slash:
    case TokenKind::Percent:
        return InfixInfo{8, false};
    default:
        return std::nullopt;
    }
}

bool isAssignOp(TokenKind kind)
{
    return infixInfo(kind) && infixInfo(kind)->lbp == 1;
}

bool isAssignable(const Expr &expr)
{
    return std::holds_alternative<Ident>(expr.node) || std::holds_alternative<Index>(expr.node) ||
           std::holds_alternative<Member>(expr.node);
}

bool isTypeToken(TokenKind kind)
{
    return kind == TokenKind::TypeInt || kind == TokenKind::TypeFloat || kind == TokenKind::TypeBool ||
           kind == TokenKind::TypeString || kind == TokenKind::TypeChar;
}

std::string describe(const Token &token)
{
    if (token.kind == TokenKind::Eof)
        return "end of file";
    return "'" + token.text + "'";
}

template <class T> ExprPtr makeExpr(int line, int col, T node)
{
    return std::make_unique<Expr>(Expr{std::move(node), line, col});
}
template <class T> ExprPtr makeExpr(const Token &at, T node)
{
    return makeExpr(at.line, at.col, std::move(node));
}
template <class T> StmtPtr makeStmt(const Token &at, T node)
{
    return std::make_unique<Stmt>(Stmt{std::move(node), at.line, at.col});
}

class Parser
{
  public:
    explicit Parser(const std::vector<Token> &tokens) : toks_(tokens) {}

    ParseResult run()
    {
        Program program;
        while (!check(TokenKind::Eof))
        {
            size_t start = pos_;
            try
            {
                program.items.push_back(parseItem());
            }
            catch (Abort &)
            {
                synchronize();
                if (pos_ == start)
                    advance();
            }
        }
        return {std::move(program), std::move(errors_)};
    }

  private:
    const std::vector<Token> &toks_;
    size_t pos_ = 0;
    int forEachCount_ = 0;
    std::vector<Diagnostic> errors_;

    const Token &peek() const { return toks_[pos_]; }
    bool check(TokenKind kind) const { return peek().kind == kind; }

    const Token &advance()
    {
        const Token &token = toks_[pos_];
        if (token.kind != TokenKind::Eof)
            ++pos_;
        return token;
    }

    bool match(TokenKind kind)
    {
        if (!check(kind))
            return false;
        advance();
        return true;
    }

    [[noreturn]] void fail(const Token &at, std::string message)
    {
        errors_.push_back({at.line, at.col, std::move(message), ""});
        throw Abort{};
    }

    const Token &expect(TokenKind kind, const std::string &what)
    {
        if (!check(kind))
            fail(peek(), "expected " + what + " but found " + describe(peek()));
        return advance();
    }

    // After an error, skip to a place where a new statement plausibly starts.
    void synchronize()
    {
        while (!check(TokenKind::Eof))
        {
            if (pos_ > 0 && toks_[pos_ - 1].kind == TokenKind::Semicolon)
                return;
            switch (peek().kind)
            {
            case TokenKind::KwFunc:
            case TokenKind::KwIf:
            case TokenKind::KwWhile:
            case TokenKind::KwSwitch:
            case TokenKind::KwFor:
            case TokenKind::KwReturn:
            case TokenKind::KwBreak:
            case TokenKind::KwContinue:
            case TokenKind::KwTry:
            case TokenKind::KwThrow:
            case TokenKind::KwConst:
            case TokenKind::KwClass:
            case TokenKind::KwInterface:
            case TokenKind::KwStruct:
            case TokenKind::KwAbstract:
            case TokenKind::KwFinal:
            case TokenKind::KwEnum:
            case TokenKind::KwImport:
            case TokenKind::KwExport:
            case TokenKind::KwExtern:
            case TokenKind::RBrace:
                return;
            default:
                if (isTypeToken(peek().kind))
                    return;
                advance();
            }
        }
    }

    // int, int[3] (fixed array), int[] (list). In int[2][] the leftmost bracket is the outermost:
    // an array of two lists of int.
    Type parseType()
    {
        Type type = parseBaseType();
        type.nullable = match(TokenKind::Question);
        std::vector<std::pair<long long, bool>> dimensions; // length (0 means a list) and whether it is followed by ?
        while (match(TokenKind::LBracket))
        {
            if (match(TokenKind::RBracket))
            {
                dimensions.push_back({0, match(TokenKind::Question)});
                continue;
            }
            const Token &length = expect(TokenKind::IntLiteral, "an array length or ']'");
            long long value = 0;
            try
            {
                value = std::stoll(length.text);
            }
            catch (const std::out_of_range &)
            {
            }
            if (value <= 0)
                fail(length, "array length must be a positive number");
            expect(TokenKind::RBracket, "']'");
            dimensions.push_back({value, match(TokenKind::Question)});
        }
        for (size_t i = dimensions.size(); i-- > 0;)
        {
            type =
                dimensions[i].first ? Type::array(std::move(type), dimensions[i].first) : Type::list(std::move(type));
            type.nullable = dimensions[i].second;
        }
        return type;
    }

    Type parseBaseType()
    {
        const Token &token = peek();
        switch (token.kind)
        {
        case TokenKind::TypeInt:
            advance();
            return Type::Int;
        case TokenKind::TypeFloat:
            advance();
            return Type::Float;
        case TokenKind::TypeBool:
            advance();
            return Type::Bool;
        case TokenKind::TypeString:
            advance();
            return Type::String;
        case TokenKind::TypeChar:
            advance();
            return Type::Char;
        case TokenKind::Identifier:
            advance();
            return Type::classType(token.text);
        default:
            fail(token, "expected a type but found " + describe(token));
        }
    }

    // A statement starting with a type: `int x`, `Point p`, `Point[] ps`, `Point[3] ps`. A bare identifier
    // starts an expression unless another identifier follows its brackets.
    bool startsDeclaration() const
    {
        if (isTypeToken(peek().kind) || check(TokenKind::KwVar))
            return true;
        if (!check(TokenKind::Identifier))
            return false;
        size_t i = pos_ + 1;
        if (toks_[i].kind == TokenKind::Question)
            ++i;
        while (toks_[i].kind == TokenKind::LBracket)
        {
            ++i;
            if (toks_[i].kind == TokenKind::IntLiteral)
                ++i;
            if (toks_[i].kind != TokenKind::RBracket)
                return false;
            ++i;
            if (toks_[i].kind == TokenKind::Question)
                ++i;
        }
        return toks_[i].kind == TokenKind::Identifier;
    }

    StmtPtr parseFunc()
    {
        const Token &keyword = advance();
        return makeStmt(keyword, parseFuncRest());
    }

    StmtPtr parseImport()
    {
        const Token &keyword = advance();
        ImportDecl node;
        expect(TokenKind::LBrace, "'{'");
        do
        {
            node.names.push_back(expect(TokenKind::Identifier, "a name to import").text);
            if (check(TokenKind::Identifier) && peek().text == "as")
            {
                advance();
                node.locals.push_back(expect(TokenKind::Identifier, "a name after 'as'").text);
            }
            else
                node.locals.push_back(node.names.back());
        } while (match(TokenKind::Comma));
        expect(TokenKind::RBrace, "'}'");
        if (!check(TokenKind::Identifier) || peek().text != "from")
            fail(peek(), "expected 'from' but found " + describe(peek()));
        advance();
        node.from = expect(TokenKind::StringLiteral, "a file or library path").text;
        expect(TokenKind::Semicolon, "';'");
        return makeStmt(keyword, std::move(node));
    }

    StmtPtr parseExtern()
    {
        const Token &keyword = advance();
        expect(TokenKind::KwFunc, "'func'");
        return makeStmt(keyword, parseFuncRest(true));
    }

    StmtPtr parseExport()
    {
        advance();
        StmtPtr item;
        if (check(TokenKind::KwFunc))
            item = parseFunc();
        else if (check(TokenKind::KwClass) || check(TokenKind::KwInterface) || check(TokenKind::KwStruct) ||
                 check(TokenKind::KwAbstract) || check(TokenKind::KwFinal))
            item = parseClass();
        else if (check(TokenKind::KwEnum))
            item = parseEnum();
        else if (check(TokenKind::KwExtern))
            item = parseExtern();
        else if (check(TokenKind::KwConst))
            item = parseStatement();
        else
            fail(peek(),
                 "expected 'func', 'class', 'interface', 'enum', 'const' or 'extern' after 'export' but found " +
                     describe(peek()));
        std::visit(
            [](auto &node)
            {
                if constexpr (requires { node.exported; })
                    node.exported = true;
            },
            item->node);
        return item;
    }

    StmtPtr parseItem()
    {
        switch (peek().kind)
        {
        case TokenKind::KwFunc:
            return parseFunc();
        case TokenKind::KwClass:
        case TokenKind::KwInterface:
        case TokenKind::KwStruct:
        case TokenKind::KwAbstract:
        case TokenKind::KwFinal:
            return parseClass();
        case TokenKind::KwEnum:
            return parseEnum();
        case TokenKind::KwImport:
            return parseImport();
        case TokenKind::KwExtern:
            return parseExtern();
        case TokenKind::KwExport:
            return parseExport();
        default:
            return parseStatement();
        }
    }

    StmtPtr parseSwitch()
    {
        const Token &keyword = advance();
        expect(TokenKind::LParen, "'('");
        Switch node;
        node.subject = parseExpression();
        expect(TokenKind::RParen, "')'");
        expect(TokenKind::LBrace, "'{'");
        while (!check(TokenKind::RBrace) && !check(TokenKind::Eof))
        {
            SwitchArm arm;
            if (match(TokenKind::KwDefault))
                arm.isElse = true;
            else
            {
                expect(TokenKind::KwCase, "'case' or 'default'");
                do
                {
                    arm.patterns.push_back(parseExpression());
                } while (match(TokenKind::Comma));
            }
            expect(TokenKind::Colon, "':'");
            arm.body = parseBlock();
            bool afterElse = !node.arms.empty() && node.arms.back().isElse;
            node.arms.push_back(std::move(arm));
            if (afterElse)
                fail(peek(), "'default' must be the last case of a switch");
        }
        expect(TokenKind::RBrace, "'}'");
        return makeStmt(keyword, std::move(node));
    }

    StmtPtr parseEnum()
    {
        const Token &keyword = advance();
        EnumDecl node;
        node.name = expect(TokenKind::Identifier, "an enum name").text;
        expect(TokenKind::LBrace, "'{'");
        while (!check(TokenKind::RBrace) && !check(TokenKind::Eof))
        {
            node.members.push_back(expect(TokenKind::Identifier, "a name").text);
            if (!match(TokenKind::Comma))
                break;
        }
        expect(TokenKind::RBrace, "'}'");
        return makeStmt(keyword, std::move(node));
    }

    StmtPtr parseClass()
    {
        ClassDecl node;
        while (check(TokenKind::KwAbstract) || check(TokenKind::KwFinal))
            (advance().kind == TokenKind::KwAbstract ? node.isAbstract : node.isFinal) = true;
        if (!check(TokenKind::KwClass) && !check(TokenKind::KwInterface) && !check(TokenKind::KwStruct))
            fail(peek(), "expected 'class' but found " + describe(peek()));
        const Token &keyword = advance();
        node.isInterface = keyword.kind == TokenKind::KwInterface;
        node.isStruct = keyword.kind == TokenKind::KwStruct;
        if (node.isStruct && (node.isAbstract || node.isFinal))
            fail(keyword, "a struct cannot be abstract or final");
        if (node.isInterface && (node.isAbstract || node.isFinal))
            fail(keyword, "an interface cannot be abstract or final");
        if (node.isAbstract && node.isFinal)
            fail(keyword, "a class cannot be both abstract and final");
        node.name = expect(TokenKind::Identifier, node.isInterface  ? "an interface name"
                                                  : node.isStruct ? "a struct name"
                                                                  : "a class name")
                        .text;
        if (node.isStruct && check(TokenKind::KwExtends))
            fail(peek(), "a struct cannot extend another type");
        if (node.isInterface && match(TokenKind::KwExtends))
        {
            do
            {
                node.interfaces.push_back(expect(TokenKind::Identifier, "an interface name").text);
            } while (match(TokenKind::Comma));
        }
        if (!node.isInterface && match(TokenKind::KwExtends))
            node.base = expect(TokenKind::Identifier, "a base class name").text;
        if (!node.isInterface && match(TokenKind::KwImplements))
        {
            do
            {
                node.interfaces.push_back(expect(TokenKind::Identifier, "an interface name").text);
            } while (match(TokenKind::Comma));
        }
        expect(TokenKind::LBrace, "'{'");
        while (!check(TokenKind::RBrace) && !check(TokenKind::Eof))
        {
            if (node.isInterface)
            {
                expect(TokenKind::KwFunc, "'func'");
                FuncDecl method;
                method.name = expect(TokenKind::Identifier, "a method name").text;
                method.access = Access::Public;
                method.isAbstract = true;
                parseSignatureAndBody(method);
                node.methods.push_back(std::move(method));
                continue;
            }
            Access access = Access::Private;
            if (match(TokenKind::KwPublic))
                access = Access::Public;
            else if (match(TokenKind::KwProtected))
                access = Access::Protected;
            else
                match(TokenKind::KwPrivate);
            bool isOverride = false, isFinal = false, isAbstract = false, isStatic = false;
            for (;;)
            {
                if (match(TokenKind::KwStatic))
                    isStatic = true;
                else if (match(TokenKind::KwOverride))
                    isOverride = true;
                else if (match(TokenKind::KwFinal))
                    isFinal = true;
                else if (match(TokenKind::KwAbstract))
                    isAbstract = true;
                else
                    break;
            }
            if (match(TokenKind::KwFunc))
            {
                if (isFinal && isAbstract)
                    fail(peek(), "a method cannot be both abstract and final");
                if (isStatic && (isOverride || isFinal || isAbstract))
                    fail(peek(), "a static method cannot be override, final or abstract");
                node.methods.push_back(parseFuncRest(false, isAbstract));
                node.methods.back().isStatic = isStatic;
                node.methods.back().access = access;
                node.methods.back().isOverride = isOverride;
                node.methods.back().isFinal = isFinal;
                continue;
            }
            if (isOverride || isAbstract)
                fail(peek(), "'override' and 'abstract' must be followed by 'func'");
            if (match(TokenKind::KwConstructor))
            {
                if (isFinal || isStatic)
                    fail(peek(), "a constructor cannot be final or static");
                FuncDecl ctor;
                ctor.name = "constructor";
                ctor.access = access;
                parseSignatureAndBody(ctor, true);
                node.constructors.push_back(std::move(ctor));
                continue;
            }
            Type type = parseType();
            Param field{type, expect(TokenKind::Identifier, "a field name").text, access, isFinal};
            if (isStatic)
            {
                ExprPtr init = match(TokenKind::Assign) ? parseExpression() : nullptr;
                node.staticFields.push_back({std::move(field), std::move(init)});
            }
            else
                node.fields.push_back(std::move(field));
            expect(TokenKind::Semicolon, "';'");
        }
        expect(TokenKind::RBrace, "'}'");
        return makeStmt(keyword, std::move(node));
    }

    FuncDecl parseFuncRest(bool isExtern = false, bool isAbstract = false)
    {
        FuncDecl func;
        func.isExtern = isExtern;
        func.isAbstract = isAbstract;
        func.name = expect(TokenKind::Identifier, "a function name").text;
        parseSignatureAndBody(func);
        return func;
    }

    void parseSignatureAndBody(FuncDecl &func, bool isConstructor = false)
    {
        func.ret = Type::Void;
        expect(TokenKind::LParen, "'('");
        if (!check(TokenKind::RParen))
        {
            do
            {
                Type type = parseType();
                func.params.push_back({type, expect(TokenKind::Identifier, "a parameter name").text});
            } while (match(TokenKind::Comma));
        }
        expect(TokenKind::RParen, "')'");
        if (!isConstructor && match(TokenKind::Arrow))
            func.ret = match(TokenKind::TypeVoid) ? Type::Void : parseType();
        if (func.isExtern || func.isAbstract)
            expect(TokenKind::Semicolon, "';'");
        else
            func.body = parseBlock();
    }

    Block parseBlock()
    {
        expect(TokenKind::LBrace, "'{'");
        Block block;
        while (!check(TokenKind::RBrace) && !check(TokenKind::Eof))
        {
            size_t start = pos_;
            try
            {
                block.stmts.push_back(parseStatement());
            }
            catch (Abort &)
            {
                synchronize();
                if (pos_ == start && !check(TokenKind::RBrace))
                    advance();
            }
        }
        expect(TokenKind::RBrace, "'}'");
        return block;
    }

    StmtPtr parseStatement()
    {
        const Token &token = peek();
        if (token.kind == TokenKind::KwConst)
        {
            advance();
            StmtPtr decl = parseVarDecl();
            auto &var = std::get<VarDecl>(decl->node);
            var.isConst = true;
            if (!var.init)
                fail(peek(), "a constant needs a value");
            expect(TokenKind::Semicolon, "';'");
            return decl;
        }
        if (startsDeclaration())
        {
            StmtPtr decl = parseVarDecl();
            expect(TokenKind::Semicolon, "';'");
            return decl;
        }
        switch (token.kind)
        {
        case TokenKind::KwIf:
            return parseIf();
        case TokenKind::KwWhile:
            return parseWhile();
        case TokenKind::KwSwitch:
            return parseSwitch();
        case TokenKind::KwFor:
            return parseFor();
        case TokenKind::KwReturn:
            return parseReturn();
        case TokenKind::KwThrow:
        {
            advance();
            Throw node{parseExpression()};
            expect(TokenKind::Semicolon, "';'");
            return makeStmt(token, std::move(node));
        }
        case TokenKind::KwTry:
            return parseTry();
        case TokenKind::KwBreak:
        case TokenKind::KwContinue:
        {
            advance();
            expect(TokenKind::Semicolon, "';'");
            return token.kind == TokenKind::KwBreak ? makeStmt(token, Break{}) : makeStmt(token, Continue{});
        }
        case TokenKind::LBrace:
            return makeStmt(token, parseBlock());
        case TokenKind::KwFunc:
            fail(token, "functions can only be declared at the top level");
        case TokenKind::KwClass:
        case TokenKind::KwInterface:
            fail(token, "classes and interfaces can only be declared at the top level");
        case TokenKind::KwEnum:
            fail(token, "enums can only be declared at the top level");
        case TokenKind::KwImport:
        case TokenKind::KwExport:
        case TokenKind::KwExtern:
            fail(token, "'" + token.text + "' can only be used at the top level");
        default:
        {
            ExprPtr expr = parseExpression();
            expect(TokenKind::Semicolon, "';'");
            return makeStmt(token, ExprStmt{std::move(expr)});
        }
        }
    }

    StmtPtr parseVarDecl()
    {
        const Token &start = peek();
        bool isAuto = match(TokenKind::KwVar);
        Type type = isAuto ? Type::Error : parseType();
        std::string name = expect(TokenKind::Identifier, "a variable name").text;
        ExprPtr init = match(TokenKind::Assign) ? parseExpression() : nullptr;
        if (isAuto && !init)
            fail(peek(), "'var' needs a value to take its type from");
        VarDecl node{type, std::move(name), std::move(init)};
        node.isAuto = isAuto;
        return makeStmt(start, std::move(node));
    }

    IfBranch parseBranch()
    {
        expect(TokenKind::LParen, "'('");
        ExprPtr cond = parseExpression();
        expect(TokenKind::RParen, "')'");
        return {std::move(cond), parseBlock()};
    }

    StmtPtr parseIf()
    {
        const Token &keyword = advance();
        If node;
        node.branches.push_back(parseBranch());
        while (match(TokenKind::KwElif))
            node.branches.push_back(parseBranch());
        if (match(TokenKind::KwElse))
            node.otherwise = parseBlock();
        return makeStmt(keyword, std::move(node));
    }

    StmtPtr parseWhile()
    {
        const Token &keyword = advance();
        expect(TokenKind::LParen, "'('");
        ExprPtr cond = parseExpression();
        expect(TokenKind::RParen, "')'");
        return makeStmt(keyword, While{std::move(cond), parseBlock()});
    }

    // True when the header reads `T name in ...`: an `in` before the first ';' or ')'.
    bool startsForEach() const
    {
        for (size_t i = pos_; toks_[i].kind != TokenKind::Semicolon && toks_[i].kind != TokenKind::RParen &&
                              toks_[i].kind != TokenKind::LBrace && toks_[i].kind != TokenKind::Eof;
             ++i)
            if (toks_[i].kind == TokenKind::KwIn)
                return true;
        return false;
    }

    // for (T x in xs) body  becomes  { var .xs = xs; for (int .i = 0; .i < .xs.len(); .i++) { T x = .xs[.i]; body } }
    // so that `continue` still reaches the step and nothing below the parser needs to know about it.
    StmtPtr parseForEach(const Token &keyword)
    {
        bool isAuto = match(TokenKind::KwVar);
        Type type = isAuto ? Type::Error : parseType();
        std::string name = expect(TokenKind::Identifier, "a variable name").text;
        expect(TokenKind::KwIn, "'in'");
        ExprPtr collection = parseExpression();
        expect(TokenKind::RParen, "')'");

        std::string id = std::to_string(forEachCount_++);
        std::string items = ".items" + id, index = ".index" + id;
        auto ident = [&](const std::string &n) { return makeExpr(keyword, Ident{n, ""}); };

        VarDecl list{Type::Error, items, std::move(collection)};
        list.isAuto = true;
        Call length{"len", {}, true, false, ""};
        length.args.push_back(ident(items));

        For loop;
        loop.init = makeStmt(keyword, VarDecl{Type::Int, index, makeExpr(keyword, IntLit{0})});
        loop.cond = makeExpr(keyword, Binary{TokenKind::Lt, ident(index), makeExpr(keyword, std::move(length))});
        loop.step = makeExpr(keyword, IncDec{TokenKind::PlusPlus, ident(index)});
        VarDecl element{type, name, makeExpr(keyword, Index{ident(items), ident(index)})};
        element.isAuto = isAuto;
        loop.body.stmts.push_back(makeStmt(keyword, std::move(element)));
        Block body = parseBlock();
        for (StmtPtr &stmt : body.stmts)
            loop.body.stmts.push_back(std::move(stmt));

        Block outer;
        outer.stmts.push_back(makeStmt(keyword, std::move(list)));
        outer.stmts.push_back(makeStmt(keyword, std::move(loop)));
        return makeStmt(keyword, std::move(outer));
    }

    StmtPtr parseFor()
    {
        const Token &keyword = advance();
        expect(TokenKind::LParen, "'('");
        if (startsForEach())
            return parseForEach(keyword);
        For node;
        if (!check(TokenKind::Semicolon))
        {
            if (startsDeclaration())
            {
                node.init = parseVarDecl();
            }
            else
            {
                const Token &start = peek();
                node.init = makeStmt(start, ExprStmt{parseExpression()});
            }
        }
        expect(TokenKind::Semicolon, "';'");
        if (!check(TokenKind::Semicolon))
            node.cond = parseExpression();
        expect(TokenKind::Semicolon, "';'");
        if (!check(TokenKind::RParen))
            node.step = parseExpression();
        expect(TokenKind::RParen, "')'");
        node.body = parseBlock();
        return makeStmt(keyword, std::move(node));
    }

    StmtPtr parseTry()
    {
        const Token &keyword = advance();
        Try node{parseBlock(), {}, {}};
        while (match(TokenKind::KwCatch))
        {
            expect(TokenKind::LParen, "'('");
            Type type = parseType();
            std::string name = expect(TokenKind::Identifier, "a variable name").text;
            expect(TokenKind::RParen, "')'");
            node.handlers.push_back(CatchClause{type, name, parseBlock()});
        }
        if (match(TokenKind::KwFinally))
            node.finallyBody = parseBlock();
        if (node.handlers.empty() && !node.finallyBody)
            fail(peek(), "'try' needs a 'catch' or a 'finally' block");
        return makeStmt(keyword, std::move(node));
    }

    StmtPtr parseReturn()
    {
        const Token &keyword = advance();
        Return node;
        if (!check(TokenKind::Semicolon))
            node.value = parseExpression();
        expect(TokenKind::Semicolon, "';'");
        return makeStmt(keyword, std::move(node));
    }

    // Pratt loop: keep absorbing operators whose binding power is at least minBp.
    ExprPtr parseExpression(int minBp = 0)
    {
        ExprPtr lhs = parsePrefix();
        for (;;)
        {
            const Token &op = peek();
            auto info = infixInfo(op.kind);
            if (!info || info->lbp < minBp)
                break;
            advance();
            ExprPtr rhs = parseExpression(info->rightAssoc ? info->lbp : info->lbp + 1);
            if (isAssignOp(op.kind))
            {
                if (!isAssignable(*lhs))
                    fail(op, "left side of '" + op.text + "' must be a variable or an element");
                lhs = makeExpr(op, Assign{op.kind, std::move(lhs), std::move(rhs)});
            }
            else
            {
                lhs = makeExpr(op, Binary{op.kind, std::move(lhs), std::move(rhs)});
            }
        }
        return lhs;
    }

    ExprPtr parsePrefix()
    {
        const Token &token = peek();
        if (token.kind == TokenKind::Minus || token.kind == TokenKind::Bang)
        {
            advance();
            return makeExpr(token, Unary{token.kind, parseExpression(UnaryBp)});
        }
        return parsePostfix();
    }

    ExprPtr parsePostfix()
    {
        ExprPtr expr = parsePrimary();
        for (;;)
        {
            const Token &token = peek();
            if (token.kind == TokenKind::LParen)
            {
                auto *callee = std::get_if<Ident>(&expr->node);
                if (!callee)
                    fail(token, "only a function name can be called");
                advance();
                Call call{callee->name, {}, false, false, ""};
                if (!check(TokenKind::RParen))
                {
                    do
                    {
                        call.args.push_back(parseExpression());
                    } while (match(TokenKind::Comma));
                }
                expect(TokenKind::RParen, "')'");
                expr = makeExpr(expr->line, expr->col, std::move(call));
            }
            else if (token.kind == TokenKind::Dot || token.kind == TokenKind::QuestionDot)
            {
                advance();
                bool optional = token.kind == TokenKind::QuestionDot;
                const Token &name = expect(TokenKind::Identifier, "a field or method name");
                int line = expr->line, col = expr->col;
                if (!match(TokenKind::LParen))
                {
                    Member member{std::move(expr), name.text};
                    member.optional = optional;
                    expr = makeExpr(line, col, std::move(member));
                    continue;
                }
                Call call{name.text, {}, true, false, ""};
                call.optional = optional;
                call.args.push_back(std::move(expr));
                if (!check(TokenKind::RParen))
                {
                    do
                    {
                        call.args.push_back(parseExpression());
                    } while (match(TokenKind::Comma));
                }
                expect(TokenKind::RParen, "')'");
                expr = makeExpr(line, col, std::move(call));
            }
            else if (token.kind == TokenKind::LBracket)
            {
                advance();
                ExprPtr index = parseExpression();
                expect(TokenKind::RBracket, "']'");
                int line = expr->line, col = expr->col;
                expr = makeExpr(line, col, Index{std::move(expr), std::move(index)});
            }
            else if (token.kind == TokenKind::PlusPlus || token.kind == TokenKind::MinusMinus)
            {
                if (!isAssignable(*expr))
                    fail(token, "operand of '" + token.text + "' must be a variable or an element");
                advance();
                int line = expr->line, col = expr->col;
                expr = makeExpr(line, col, IncDec{token.kind, std::move(expr)});
            }
            else
            {
                return expr;
            }
        }
    }

    // Name { } or Name { field: ...: only these shapes, so a block after an expression is never mistaken for one.
    bool startsClassLiteral() const
    {
        if (toks_[pos_ + 1].kind != TokenKind::LBrace)
            return false;
        return toks_[pos_ + 2].kind == TokenKind::RBrace ||
               (toks_[pos_ + 2].kind == TokenKind::Identifier && toks_[pos_ + 3].kind == TokenKind::Colon);
    }

    ExprPtr parseClassLiteral()
    {
        const Token &name = advance();
        advance();
        ClassLit node{name.text, {}};
        if (!check(TokenKind::RBrace))
        {
            do
            {
                const Token &field = expect(TokenKind::Identifier, "a field name");
                expect(TokenKind::Colon, "':'");
                node.fields.push_back({field.text, parseExpression(), field.line, field.col});
            } while (match(TokenKind::Comma));
        }
        expect(TokenKind::RBrace, "'}'");
        return makeExpr(name, std::move(node));
    }

    ExprPtr parseTemplate()
    {
        const Token &start = advance();
        Template node;
        while (!check(TokenKind::TemplateEnd))
        {
            const Token &token = peek();
            if (match(TokenKind::TemplateText))
            {
                node.parts.push_back(makeExpr(token, StringLit{token.text}));
            }
            else if (match(TokenKind::TemplateExprStart))
            {
                node.parts.push_back(parseExpression());
                expect(TokenKind::TemplateExprEnd, "'}'");
            }
            else
            {
                fail(token, "unexpected " + describe(token) + " in a template literal");
            }
        }
        advance();
        return makeExpr(start, std::move(node));
    }

    ExprPtr parseSwitchExpr()
    {
        const Token &keyword = advance();
        expect(TokenKind::LParen, "'('");
        SwitchExpr node;
        node.subject = parseExpression();
        expect(TokenKind::RParen, "')'");
        expect(TokenKind::LBrace, "'{'");
        while (!check(TokenKind::RBrace) && !check(TokenKind::Eof))
        {
            SwitchValueArm arm;
            if (match(TokenKind::KwDefault))
                arm.isElse = true;
            else
            {
                expect(TokenKind::KwCase, "'case' or 'default'");
                do
                {
                    arm.patterns.push_back(parseExpression());
                } while (match(TokenKind::Comma));
            }
            expect(TokenKind::Colon, "':'");
            arm.value = parseExpression();
            bool afterElse = !node.arms.empty() && node.arms.back().isElse;
            node.arms.push_back(std::move(arm));
            if (afterElse)
                fail(peek(), "'default' must be the last case of a switch");
            if (!match(TokenKind::Comma))
                break;
        }
        expect(TokenKind::RBrace, "'}'");
        return makeExpr(keyword, std::move(node));
    }

    ExprPtr parsePrimary()
    {
        const Token &token = peek();
        switch (token.kind)
        {
        case TokenKind::KwSwitch:
            return parseSwitchExpr();
        case TokenKind::IntLiteral:
            advance();
            try
            {
                return makeExpr(token, IntLit{std::stoll(token.text)});
            }
            catch (const std::out_of_range &)
            {
                fail(token, "integer literal is too large");
            }
        case TokenKind::FloatLiteral:
            advance();
            return makeExpr(token, FloatLit{std::stod(token.text)});
        case TokenKind::StringLiteral:
            advance();
            return makeExpr(token, StringLit{token.text});
        case TokenKind::TemplateStart:
            return parseTemplate();
        case TokenKind::LBracket:
        {
            advance();
            ArrayLit literal;
            if (!check(TokenKind::RBracket))
            {
                do
                {
                    literal.elems.push_back(parseExpression());
                } while (match(TokenKind::Comma));
            }
            expect(TokenKind::RBracket, "']'");
            return makeExpr(token, std::move(literal));
        }
        case TokenKind::CharLiteral:
            advance();
            {
                size_t size;
                return makeExpr(token, CharLit{decodeUtf8(token.text, 0, size)});
            }
        case TokenKind::KwTrue:
        case TokenKind::KwFalse:
            advance();
            return makeExpr(token, BoolLit{token.kind == TokenKind::KwTrue});
        case TokenKind::KwNull:
            advance();
            return makeExpr(token, NullLit{});
        case TokenKind::KwSuper:
        {
            advance();
            if (match(TokenKind::Dot))
            {
                const Token &name = expect(TokenKind::Identifier, "a method name");
                Call call{name.text, {}, true, true, ""};
                call.args.push_back(makeExpr(token, Ident{"this", ""}));
                expect(TokenKind::LParen, "'('");
                if (!check(TokenKind::RParen))
                {
                    do
                    {
                        call.args.push_back(parseExpression());
                    } while (match(TokenKind::Comma));
                }
                expect(TokenKind::RParen, "')'");
                return makeExpr(token, std::move(call));
            }
            SuperCall node;
            expect(TokenKind::LParen, "'(' or '.' after 'super'");
            if (!check(TokenKind::RParen))
            {
                do
                {
                    node.args.push_back(parseExpression());
                } while (match(TokenKind::Comma));
            }
            expect(TokenKind::RParen, "')'");
            return makeExpr(token, std::move(node));
        }
        case TokenKind::KwNew:
        {
            advance();
            New node{expect(TokenKind::Identifier, "a class name").text, {}};
            expect(TokenKind::LParen, "'('");
            if (!check(TokenKind::RParen))
            {
                do
                {
                    node.args.push_back(parseExpression());
                } while (match(TokenKind::Comma));
            }
            expect(TokenKind::RParen, "')'");
            return makeExpr(token, std::move(node));
        }
        case TokenKind::Identifier:
            if (startsClassLiteral())
                return parseClassLiteral();
            advance();
            return makeExpr(token, Ident{token.text, ""});
        case TokenKind::LParen:
        {
            advance();
            ExprPtr inner = parseExpression();
            expect(TokenKind::RParen, "')'");
            return inner;
        }
        default:
            fail(token, "expected an expression but found " + describe(token));
        }
    }
};

} // namespace

ParseResult parse(const std::vector<Token> &tokens)
{
    return Parser(tokens).run();
}
