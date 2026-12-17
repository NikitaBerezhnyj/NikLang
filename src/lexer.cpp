#include "lexer.hpp"

#include "utf8.hpp"

#include <cctype>
#include <string_view>
#include <unordered_map>
#include <utility>

const char *kindName(TokenKind kind)
{
    static const char *const names[] = {
#define X(name) #name,
        TOKEN_KINDS(X)
#undef X
    };
    return names[static_cast<int>(kind)];
}

namespace
{

const std::unordered_map<std::string_view, TokenKind> keywords = {
    {"func", TokenKind::KwFunc},
    {"if", TokenKind::KwIf},
    {"elif", TokenKind::KwElif},
    {"else", TokenKind::KwElse},
    {"while", TokenKind::KwWhile},
    {"for", TokenKind::KwFor},
    {"break", TokenKind::KwBreak},
    {"continue", TokenKind::KwContinue},
    {"return", TokenKind::KwReturn},
    {"try", TokenKind::KwTry},
    {"const", TokenKind::KwConst},
    {"enum", TokenKind::KwEnum},
    {"switch", TokenKind::KwSwitch},
    {"case", TokenKind::KwCase},
    {"default", TokenKind::KwDefault},
    {"in", TokenKind::KwIn},
    {"extends", TokenKind::KwExtends},
    {"implements", TokenKind::KwImplements},
    {"interface", TokenKind::KwInterface},
    {"override", TokenKind::KwOverride},
    {"final", TokenKind::KwFinal},
    {"static", TokenKind::KwStatic},
    {"struct", TokenKind::KwStruct},
    {"abstract", TokenKind::KwAbstract},
    {"super", TokenKind::KwSuper},
    {"new", TokenKind::KwNew},
    {"constructor", TokenKind::KwConstructor},
    {"public", TokenKind::KwPublic},
    {"private", TokenKind::KwPrivate},
    {"protected", TokenKind::KwProtected},
    {"var", TokenKind::KwVar},
    {"import", TokenKind::KwImport},
    {"export", TokenKind::KwExport},
    {"extern", TokenKind::KwExtern},
    {"class", TokenKind::KwClass},
    {"null", TokenKind::KwNull},
    {"catch", TokenKind::KwCatch},
    {"finally", TokenKind::KwFinally},
    {"throw", TokenKind::KwThrow},
    {"true", TokenKind::KwTrue},
    {"false", TokenKind::KwFalse},
    {"int", TokenKind::TypeInt},
    {"float", TokenKind::TypeFloat},
    {"bool", TokenKind::TypeBool},
    {"string", TokenKind::TypeString},
    {"char", TokenKind::TypeChar},
    {"void", TokenKind::TypeVoid},
};

// Two-character operators come first so that longest match wins.
const std::pair<std::string_view, TokenKind> operators[] = {
    {"??", TokenKind::QuestionQuestion},
    {"?.", TokenKind::QuestionDot},
    {"?", TokenKind::Question},
    {"==", TokenKind::Eq},
    {"!=", TokenKind::NotEq},
    {"<=", TokenKind::Le},
    {">=", TokenKind::Ge},
    {"&&", TokenKind::AndAnd},
    {"||", TokenKind::OrOr},
    {"+=", TokenKind::PlusAssign},
    {"-=", TokenKind::MinusAssign},
    {"*=", TokenKind::StarAssign},
    {"/=", TokenKind::SlashAssign},
    {"++", TokenKind::PlusPlus},
    {"--", TokenKind::MinusMinus},
    {"->", TokenKind::Arrow},
    {"=>", TokenKind::FatArrow},
    {"(", TokenKind::LParen},
    {")", TokenKind::RParen},
    {"{", TokenKind::LBrace},
    {"}", TokenKind::RBrace},
    {"[", TokenKind::LBracket},
    {"]", TokenKind::RBracket},
    {",", TokenKind::Comma},
    {";", TokenKind::Semicolon},
    {".", TokenKind::Dot},
    {":", TokenKind::Colon},
    {"+", TokenKind::Plus},
    {"-", TokenKind::Minus},
    {"*", TokenKind::Star},
    {"/", TokenKind::Slash},
    {"%", TokenKind::Percent},
    {"=", TokenKind::Assign},
    {"<", TokenKind::Lt},
    {">", TokenKind::Gt},
    {"!", TokenKind::Bang},
};

class Lexer
{
  public:
    explicit Lexer(const std::string &source) : src_(source)
    {
        if (src_.compare(0, 3, "\xEF\xBB\xBF") == 0)
            pos_ = 3;
    }

    std::vector<Token> run()
    {
        for (;;)
        {
            skipTrivia();
            if (pos_ >= src_.size())
                break;
            scanToken();
        }
        if (!interpolationDepth_.empty())
            emit(TokenKind::Error, "unterminated template interpolation", line_, col_);
        emit(TokenKind::Eof, "", line_, col_);
        return std::move(out_);
    }

  private:
    const std::string &src_;
    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;
    std::vector<Token> out_;
    // One entry per open ${ }: how many plain { } are open inside it, so the matching } is recognised.
    std::vector<int> interpolationDepth_;

    char peek(size_t offset = 0) const { return pos_ + offset < src_.size() ? src_[pos_ + offset] : '\0'; }

    char advance()
    {
        char c = src_[pos_++];
        if (c == '\n')
        {
            ++line_;
            col_ = 1;
        }
        else if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
        {
            ++col_;
        }
        return c;
    }

    void emit(TokenKind kind, std::string text, int line, int col)
    {
        out_.push_back({kind, std::move(text), line, col});
    }

    static bool isIdentStart(char c)
    {
        return std::isalpha(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
    }
    static bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)); }

    void skipTrivia()
    {
        for (;;)
        {
            char c = peek();
            if (std::isspace(static_cast<unsigned char>(c)))
            {
                advance();
            }
            else if (c == '/' && peek(1) == '/')
            {
                while (pos_ < src_.size() && peek() != '\n')
                    advance();
            }
            else if (c == '/' && peek(1) == '*')
            {
                int line = line_, col = col_;
                advance();
                advance();
                while (pos_ < src_.size() && !(peek() == '*' && peek(1) == '/'))
                    advance();
                if (pos_ >= src_.size())
                {
                    emit(TokenKind::Error, "unterminated block comment", line, col);
                    return;
                }
                advance();
                advance();
            }
            else
            {
                return;
            }
        }
    }

    void scanToken()
    {
        char c = peek();
        if (c == '`')
        {
            int line = line_, col = col_;
            advance();
            emit(TokenKind::TemplateStart, "`", line, col);
            scanTemplateText();
            return;
        }
        if (!interpolationDepth_.empty() && (c == '{' || c == '}'))
        {
            if (c == '{')
            {
                ++interpolationDepth_.back();
            }
            else if (interpolationDepth_.back() == 0)
            {
                int line = line_, col = col_;
                advance();
                interpolationDepth_.pop_back();
                emit(TokenKind::TemplateExprEnd, "}", line, col);
                scanTemplateText();
                return;
            }
            else
            {
                --interpolationDepth_.back();
            }
        }
        if (isIdentStart(c))
        {
            scanWord();
        }
        else if (isDigit(c))
        {
            scanNumber();
        }
        else if (c == '"')
        {
            scanQuoted('"', TokenKind::StringLiteral);
        }
        else if (c == '\'')
        {
            scanQuoted('\'', TokenKind::CharLiteral);
        }
        else
        {
            scanOperator();
        }
    }

    void scanWord()
    {
        int line = line_, col = col_;
        size_t start = pos_;
        while (isIdentStart(peek()) || isDigit(peek()))
            advance();
        std::string_view word(src_.data() + start, pos_ - start);
        auto it = keywords.find(word);
        emit(it != keywords.end() ? it->second : TokenKind::Identifier, std::string(word), line, col);
    }

    void scanNumber()
    {
        int line = line_, col = col_;
        size_t start = pos_;
        while (isDigit(peek()))
            advance();
        bool isFloat = peek() == '.' && isDigit(peek(1));
        if (isFloat)
        {
            advance();
            while (isDigit(peek()))
                advance();
        }
        emit(isFloat ? TokenKind::FloatLiteral : TokenKind::IntLiteral, src_.substr(start, pos_ - start), line, col);
    }

    // Reads template text up to the closing backtick or the next ${, then emits that delimiter.
    void scanTemplateText()
    {
        int line = line_, col = col_;
        std::string text;
        std::string error;
        for (;;)
        {
            if (pos_ >= src_.size())
            {
                emit(TokenKind::Error, "unterminated template literal", line, col);
                interpolationDepth_.clear();
                return;
            }
            char c = peek();
            if (c == '`' || (c == '$' && peek(1) == '{'))
                break;
            advance();
            if (c != '\\')
            {
                text += c;
                continue;
            }
            switch (char e = advance())
            {
            case 'n':
                text += '\n';
                break;
            case 't':
                text += '\t';
                break;
            case 'r':
                text += '\r';
                break;
            case '0':
                text += '\0';
                break;
            case '\\':
            case '`':
            case '$':
                text += e;
                break;
            default:
                error = std::string("unknown escape '\\") + e + "'";
            }
        }
        if (!error.empty())
            emit(TokenKind::Error, error, line, col);
        else if (!text.empty())
            emit(TokenKind::TemplateText, text, line, col);

        int endLine = line_, endCol = col_;
        if (peek() == '`')
        {
            advance();
            emit(TokenKind::TemplateEnd, "`", endLine, endCol);
        }
        else
        {
            advance();
            advance();
            emit(TokenKind::TemplateExprStart, "${", endLine, endCol);
            interpolationDepth_.push_back(0);
        }
    }

    void scanQuoted(char quote, TokenKind kind)
    {
        int line = line_, col = col_;
        advance();
        std::string value;
        std::string error;
        while (peek() != quote)
        {
            if (pos_ >= src_.size() || peek() == '\n')
            {
                emit(TokenKind::Error, "unterminated literal", line, col);
                return;
            }
            char c = advance();
            if (c != '\\')
            {
                value += c;
                continue;
            }
            switch (char e = advance())
            {
            case 'n':
                value += '\n';
                break;
            case 't':
                value += '\t';
                break;
            case 'r':
                value += '\r';
                break;
            case '0':
                value += '\0';
                break;
            case '\\':
            case '"':
            case '\'':
                value += e;
                break;
            default:
                error = std::string("unknown escape '\\") + e + "'";
            }
        }
        advance();
        if (error.empty() && kind == TokenKind::CharLiteral && utf8Length(value) != 1)
        {
            error = "char literal must contain exactly one character";
        }
        if (error.empty())
        {
            emit(kind, std::move(value), line, col);
        }
        else
        {
            emit(TokenKind::Error, std::move(error), line, col);
        }
    }

    void scanOperator()
    {
        int line = line_, col = col_;
        for (const auto &[text, kind] : operators)
        {
            if (src_.compare(pos_, text.size(), text) == 0)
            {
                for (size_t i = 0; i < text.size(); ++i)
                    advance();
                emit(kind, std::string(text), line, col);
                return;
            }
        }
        emit(TokenKind::Error, std::string("unexpected character '") + advance() + "'", line, col);
    }
};

} // namespace

std::vector<Token> tokenize(const std::string &source)
{
    return Lexer(source).run();
}

std::string_view operatorText(TokenKind kind)
{
    for (const auto &[text, k] : operators)
        if (k == kind)
            return text;
    return "?";
}
