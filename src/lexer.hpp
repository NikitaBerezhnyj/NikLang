#pragma once
#include <string>
#include <string_view>
#include <vector>

// clang-format off
#define TOKEN_KINDS(X)                                                              \
    X(Identifier) X(IntLiteral) X(FloatLiteral) X(StringLiteral) X(CharLiteral)     \
    X(KwFunc) X(KwIf) X(KwElif) X(KwElse) X(KwWhile) X(KwFor) X(KwReturn) X(KwBreak) X(KwContinue) X(KwImport) X(KwExport) X(KwExtern) X(KwVar) X(KwPublic) X(KwPrivate) X(KwProtected) X(KwNew) X(KwConstructor) X(KwExtends) X(KwImplements) X(KwInterface) X(KwOverride) X(KwFinal) X(KwStatic) X(KwStruct) X(KwAbstract) X(KwSuper) X(KwIn) X(KwEnum) X(KwSwitch) X(KwCase) X(KwDefault) X(KwConst) X(KwClass) X(KwNull) X(KwTry) X(KwCatch) X(KwFinally) X(KwThrow)           \
    X(KwTrue) X(KwFalse)                                                            \
    X(TypeInt) X(TypeFloat) X(TypeBool) X(TypeString) X(TypeChar) X(TypeVoid)       \
    X(LParen) X(RParen) X(LBrace) X(RBrace) X(LBracket) X(RBracket)                 \
    X(Question) X(QuestionDot) X(QuestionQuestion) X(Comma) X(Semicolon) X(Dot) X(Colon) X(Arrow) X(FatArrow)                                  \
    X(Plus) X(Minus) X(Star) X(Slash) X(Percent)                                    \
    X(Assign) X(PlusAssign) X(MinusAssign) X(StarAssign) X(SlashAssign)             \
    X(PlusPlus) X(MinusMinus)                                                       \
    X(Eq) X(NotEq) X(Lt) X(Gt) X(Le) X(Ge) X(AndAnd) X(OrOr) X(Bang)                \
    X(TemplateStart) X(TemplateText) X(TemplateExprStart) X(TemplateExprEnd) X(TemplateEnd) \
    X(Eof) X(Error)
// clang-format on

enum class TokenKind
{
#define X(name) name,
    TOKEN_KINDS(X)
#undef X
};

const char *kindName(TokenKind kind);
std::string_view operatorText(TokenKind kind);

struct Token
{
    TokenKind kind;
    std::string text; // for string/char literals: the decoded value; for Error: the message
    int line;
    int col;
};

std::vector<Token> tokenize(const std::string &source);
