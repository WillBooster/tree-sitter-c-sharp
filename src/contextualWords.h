#ifndef TREE_SITTER_C_SHARP_CONTEXTUAL_WORDS_H_
#define TREE_SITTER_C_SHARP_CONTEXTUAL_WORDS_H_

// Contextual keywords are ordinary identifiers unless the tokens after them call for the keyword. Deciding that here,
// without knowing the parser state, keeps the two readings out of the grammar.

typedef char Word[sizeof("descending")];

static bool keyword_context_follows(TSLexer *lexer, enum TokenType token, bool async);
static bool precedes_name(TSLexer *lexer);
static bool precedes_modified_declaration(TSLexer *lexer, bool async);
static bool precedes_query_source(TSLexer *lexer);
static bool precedes_scoped_type(TSLexer *lexer);
static bool precedes_parameter(TSLexer *lexer);
static bool precedes_arrow(TSLexer *lexer);
static bool precedes_union_name(TSLexer *lexer);
static bool precedes_record_name(TSLexer *lexer);
static bool precedes_word(TSLexer *lexer, const char *first, const char *second);
static bool names_variable(TSLexer *lexer, bool combinator, bool direction);
static bool precedes_operand(TSLexer *lexer);
static bool await_continues_identifier(TSLexer *lexer);
static bool continues_expression(TSLexer *lexer);
static bool starts_pattern(TSLexer *lexer);
static bool is_word(const char *word, size_t length, const Word *words, size_t count);
static size_t read_keyword(TSLexer *lexer, Word word);
static bool can_start_keyword(int32_t first, bool designation);
static size_t read_word(TSLexer *lexer, Word word);
static bool follow_parentheses(TSLexer *lexer);
static bool precedes_designations(TSLexer *lexer, bool adjacent);
static bool reach_token(TSLexer *lexer);

#define IS_WORD(word, length, words) is_word(word, length, words, sizeof words / sizeof *words)

// The words that follow an operand or a name rather than being a name themselves.
static const Word OPERATOR_WORDS[] = {
    "is", "as", "in", "switch", "and", "or", "when", "ascending", "by", "descending", "equals", "group", "into", "join",
    "let", "on", "orderby", "select", "where", "with", "from",
};

static ScanResult scan_contextual_word(TSLexer *lexer, const bool *valid_symbols) {
    bool designation = valid_symbols[DESIGNATION_WORD];
    if (!can_start_keyword(lexer->lookahead, designation)) return NOT_STARTED;
    Word word;
    size_t length = read_keyword(lexer, word);
    if (!length) return MISMATCHED;

    static const struct {
        Word text;
        uint8_t token;
    } keywords[] = {
        {"await", AWAIT_IDENTIFIER},     {"async", CONTEXTUAL_MODIFIER},    {"closed", CONTEXTUAL_MODIFIER},
        {"file", CONTEXTUAL_MODIFIER},   {"partial", CONTEXTUAL_MODIFIER},  {"required", CONTEXTUAL_MODIFIER},
        {"safe", CONTEXTUAL_MODIFIER},   {"from", FROM_KEYWORD},            {"global", GLOBAL_KEYWORD},
        {"nameof", NAMEOF_KEYWORD},      {"record", RECORD_KEYWORD},        {"scoped", SCOPED_KEYWORD},
        {"union", UNION_KEYWORD},        {"var", VAR_KEYWORD},              {"with", WITH_KEYWORD},
        {"yield", YIELD_KEYWORD},
    };
    for (size_t i = 0; i < sizeof keywords / sizeof *keywords; i++) {
        if (word[0] != keywords[i].text[0] || !buf_equals(word, length, keywords[i].text)) continue;
        enum TokenType token = keywords[i].token;
        if (!valid_symbols[token]) break;
        lexer->mark_end(lexer);
        lexer->result_symbol = token;
        return keyword_context_follows(lexer, token, word[0] == 'a') ? MATCHED : MISMATCHED;
    }
    static const Word designations[] = {"and", "ascending", "by", "descending", "equals", "group", "into", "join", "let",
                                        "on", "or", "orderby", "select", "when", "where"};
    if (!designation || !IS_WORD(word, length, designations)) return MISMATCHED;
    lexer->mark_end(lexer);
    lexer->result_symbol = DESIGNATION_WORD;
    static const Word combinators[] = {"and", "or", "when"};
    static const Word directions[] = {"ascending", "descending"};
    return names_variable(lexer, IS_WORD(word, length, combinators), IS_WORD(word, length, directions)) ? MATCHED
                                                                                                        : MISMATCHED;
}

static bool can_start_keyword(int32_t first, bool designation) {
    if (first < 'a' || first > 'z') return false;
    return is_ascii_in(first, "acfgnprsuvwy") || (designation && is_ascii_in(first, "bdeijlo"));
}

static size_t read_keyword(TSLexer *lexer, Word word) {
    size_t length = 0;
    while (lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        if (length == sizeof(Word) - 1) return 0;
        word[length++] = (char)lexer->lookahead;
        advance(lexer);
    }
    return is_id_continue(lexer->lookahead) || lexer->lookahead == '\\' ? 0 : length;
}

static bool keyword_context_follows(TSLexer *lexer, enum TokenType token, bool async) {
    if (token == AWAIT_IDENTIFIER) return await_continues_identifier(lexer);
    bool adjacent = lexer->lookahead == '(';
    if (!reach_token(lexer) || at_eof(lexer)) return false;
    switch (token) {
        case CONTEXTUAL_MODIFIER: return precedes_modified_declaration(lexer, async);
        case FROM_KEYWORD: return precedes_query_source(lexer);
        case GLOBAL_KEYWORD: return precedes_word(lexer, "using", "using");
        case YIELD_KEYWORD: return precedes_word(lexer, "return", "break");
        case NAMEOF_KEYWORD: return lexer->lookahead == '(';
        case WITH_KEYWORD: return lexer->lookahead == '{';
        case SCOPED_KEYWORD: return precedes_scoped_type(lexer);
        case UNION_KEYWORD: return precedes_union_name(lexer);
        case RECORD_KEYWORD: return precedes_record_name(lexer);
        default: return lexer->lookahead == '(' ? precedes_designations(lexer, adjacent) : precedes_name(lexer);
    }
}

// Whether a name follows, rather than an operator word such as `is`.
static bool precedes_name(TSLexer *lexer) {
    if (is_ascii_in(lexer->lookahead, "@\\")) {
        advance(lexer);
        advance_identifier(lexer);
        return true;
    }
    if (!is_id_start(lexer->lookahead)) return false;
    static const Word operators[] = {"is", "as", "in", "switch"};
    Word word;
    size_t length = read_word(lexer, word);
    return !IS_WORD(word, length, operators);
}

// Whether the parenthesized list that the lexer is at deconstructs a value, as opposed to the parameters or arguments of a
// method named `var`. In a pattern, only the space before the list tells its names from arguments.
// code-gauge-allow functionCognitiveComplexity -- One pass checks the names and the nesting.
static bool precedes_designations(TSLexer *lexer, bool adjacent) {
    unsigned depth = 0;
    bool list = false;
    bool name = false;
    do {
        int32_t c = lexer->lookahead;
        if (is_id_start(c) || is_ascii_in(c, "@\\")) {
            if (name) return false;
            advance(lexer);
            advance_identifier(lexer);
            name = true;
        } else {
            if (!is_ascii_in(c, "(),") || (name && c == '(')) return false;
            advance(lexer);
            depth += (c == '(') - (c == ')');
            list |= c == ',';
            name = c == ')';
        }
        if (!reach_token(lexer)) return false;
    } while (depth && !at_eof(lexer));
    if (!list) return false;
    if (!adjacent) return true;
    if (lexer->lookahead == '=') {
        advance(lexer);
        return !is_ascii_in(lexer->lookahead, "=>");
    }
    return precedes_word(lexer, "in", "in");
}

// Whether `async`, `partial`, or the like modifies what follows: a declaration, whose type may be a tuple, or, for
// `async`, a lambda.
static bool precedes_modified_declaration(TSLexer *lexer, bool async) {
    bool tuple = lexer->lookahead == '(';
    if (tuple) {
        if (!follow_parentheses(lexer)) return false;
        if (lexer->lookahead == '=') return async && precedes_arrow(lexer);
        if (is_ascii_in(lexer->lookahead, "[?")) return true;
    }
    if (is_ascii_in(lexer->lookahead, "@\\")) return true;
    if (!is_id_start(lexer->lookahead)) return false;
    Word word;
    size_t length = read_word(lexer, word);
    bool operator_word = IS_WORD(word, length, OPERATOR_WORDS);
    if (!reach_token(lexer)) return !operator_word;
    if (lexer->lookahead == '=' && !tuple) return precedes_arrow(lexer);
    // A variable name follows a type named `async` or the like.
    return !operator_word && (tuple || !is_ascii_in(lexer->lookahead, ";,)"));
}

// Whether `x in` or `T x in` follows, for a type `T` of bounded length.
// code-gauge-allow functionCognitiveComplexity -- Only the position of `in` among the tokens matters.
static bool precedes_query_source(TSLexer *lexer) {
    bool operand = false;
    for (unsigned tokens = 0; tokens < 256; tokens++) {
        if (!reach_token(lexer) || at_eof(lexer)) return false;
        if (is_id_start(lexer->lookahead)) {
            Word word;
            size_t length = read_word(lexer, word);
            if (buf_equals(word, length, "in")) return tokens == 1 || (tokens > 1 && !operand);
            if (tokens == 0) operand = IS_WORD(word, length, OPERATOR_WORDS);
        } else {
            if (!is_ascii_in(lexer->lookahead, tokens ? "@\\.,<>?[]():*" : "@\\(")) return false;
            advance(lexer);
        }
    }
    return false;
}

static bool precedes_scoped_type(TSLexer *lexer) {
    if (lexer->lookahead != '@') {
        if (!is_id_start(lexer->lookahead)) return false;
        Word word;
        size_t length = read_word(lexer, word);
        static const Word modifiers[] = {"ref", "out", "this", "readonly", "params"};
        if (IS_WORD(word, length, modifiers)) return true;
        if (buf_equals(word, length, "in")) return precedes_parameter(lexer);
        if (IS_WORD(word, length, OPERATOR_WORDS)) return false;
    } else {
        advance(lexer);
        advance_identifier(lexer);
    }
    if (!reach_token(lexer)) return false;
    return is_ascii_in(lexer->lookahead, "<.:?[*") || precedes_name(lexer);
}

// Whether a parameter follows, as in `scoped in T x` or `(scoped in x) =>`, rather than the collection of `foreach` or
// `from`. What ends the parameter decides, as its name may be a query word.
// code-gauge-allow functionCognitiveComplexity -- The bracket depth and the last token decide each step.
static bool precedes_parameter(TSLexer *lexer) {
    static const Word operators[] = {"new", "await", "from"};
    unsigned depth = 0;
    bool type = false;
    bool tuple = false;
    for (unsigned tokens = 0; tokens < 256 && reach_token(lexer) && !at_eof(lexer); tokens++) {
        int32_t c = lexer->lookahead;
        if (is_id_start(c)) {
            Word word;
            size_t length = read_word(lexer, word);
            if (!depth && type) return reach_token(lexer) && is_ascii_in(lexer->lookahead, ",)=");
            if (!depth && IS_WORD(word, length, operators)) return false;
            type |= !depth;
            continue;
        }
        advance(lexer);
        if (!is_ascii_in(c, "@.,<>?[]:*()") || (c == '?' && lexer->lookahead == '?')) return false;
        if (tokens == 1 && c == ',') return true;
        if (!depth && c == ')') return tokens == 1 && precedes_arrow(lexer);
        tuple |= c == ',' && depth == 1;
        depth += (c == '(') - (c == ')');
        // A parenthesized type without a comma is a cast.
        if (!depth && c != '@') type = is_ascii_in(c, ">?]*") || (c == ')' && tuple);
    }
    return false;
}

static bool precedes_arrow(TSLexer *lexer) {
    if (!reach_token(lexer) || lexer->lookahead != '=') return false;
    advance(lexer);
    return lexer->lookahead == '>';
}

static bool precedes_union_name(TSLexer *lexer) {
    if (!precedes_name(lexer)) return false;
    advance_identifier(lexer);
    return reach_token(lexer) && is_ascii_in(lexer->lookahead, "(<");
}

// After `record` and a name, an initializer declares a field or local, and an expression body a method, of a type named
// `record`.
static bool precedes_record_name(TSLexer *lexer) {
    if (!precedes_name(lexer)) return false;
    advance_identifier(lexer);
    if (!reach_token(lexer)) return true;
    if (lexer->lookahead != '(') return is_ascii_in(lexer->lookahead, "<:;{") || is_id_start(lexer->lookahead);
    return !follow_parentheses(lexer) || lexer->lookahead != '=';
}

static bool precedes_word(TSLexer *lexer, const char *first, const char *second) {
    Word word;
    size_t length = read_word(lexer, word);
    return buf_equals(word, length, first) || buf_equals(word, length, second);
}

// Whether the word that the lexer has just read names a variable, as what follows ends the declaration of one. No
// operand of the word as a keyword starts so, but a comma can follow the direction of an ordering.
static bool names_variable(TSLexer *lexer, bool combinator, bool direction) {
    if (!reach_token(lexer) || at_eof(lexer)) return true;
    if (lexer->lookahead == ',') return !direction;
    if (is_ascii_in(lexer->lookahead, ")]};:?=&|^")) return true;
    static const Word followers[] = {"when", "and", "or"};
    Word word;
    size_t length = read_word(lexer, word);
    if (buf_equals(word, length, "in")) return true;
    // `T select when x` guards a pattern, but `select when.X` selects a member of a variable named `when`. Where both are
    // possible, as before `(` or `+`, the guard is the more common one.
    if (combinator || !IS_WORD(word, length, followers) || !reach_token(lexer) || at_eof(lexer)) return false;
    if (is_ascii_in(lexer->lookahead, ".,;)]}=?/%|^")) return false;
    length = read_word(lexer, word);
    return !IS_WORD(word, length, OPERATOR_WORDS) || !precedes_operand(lexer);
}

// Whether an operand follows a word, so that the word is an operator, as in `by when into g`, rather than a variable, as
// in `T group when group.X`.
static bool precedes_operand(TSLexer *lexer) {
    if (!reach_token(lexer) || at_eof(lexer)) return false;
    int32_t c = lexer->lookahead;
    if (!is_id_start(c)) return is_ascii_in(c, "\"'$@") || (c >= '0' && c <= '9');
    static const Word operators[] = {"is", "as", "and", "or"};
    Word word;
    size_t length = read_word(lexer, word);
    return !IS_WORD(word, length, operators);
}

// Reads an identifier, truncated to a length that no keyword has.
static size_t read_word(TSLexer *lexer, Word word) { return consume_identifier_into(lexer, word, sizeof(Word)); }

static bool is_word(const char *word, size_t length, const Word *words, size_t count) {
    if (length >= sizeof(Word)) return false;
    for (size_t i = 0; i < count; i++) {
        if (buf_equals(word, length, words[i])) return true;
    }
    return false;
}

// Moves behind the bounded, balanced parenthesized group that the lexer is at and the trivia after it.
static bool follow_parentheses(TSLexer *lexer) {
    unsigned depth = 0;
    for (unsigned budget = 4096; budget > 0 && !at_eof(lexer); budget--) {
        int32_t c = advance_skipping_literal(lexer);
        if (c == '(') depth++;
        if (c == ')' && --depth == 0) return reach_token(lexer);
    }
    return false;
}

// `await` is the await operator inside async functions and an identifier elsewhere, but the parser does not track async
// context. Like Roslyn outside async functions, this takes `await` as an identifier when the next token continues an
// identifier expression or pattern rather than starting an operand. Of the tokens that can do both, `+`, `-`, `*`, `&`,
// `^`, and `[` make an identifier because awaiting such a unary or collection operand is rare, while `(` keeps the
// operator because `await (task)` is common in async functions; `..` and a `!` followed by an operand keep it as well,
// as the identifier reading is no more common there.
static bool await_continues_identifier(TSLexer *lexer) {
    if (!reach_token(lexer)) return true;
    if (lexer->lookahead == '!') {
        advance(lexer);
        return continues_expression(lexer);
    }
    return is_ascii_in(lexer->lookahead, "+-[") || continues_expression(lexer);
}

// Whether the next token can follow a complete expression or pattern but cannot start an operand.
static bool continues_expression(TSLexer *lexer) {
    if (!reach_token(lexer) || at_eof(lexer)) return true;
    int32_t c = lexer->lookahead;
    if (c == '.') {
        advance(lexer);
        return lexer->lookahead != '.' && (lexer->lookahead < '0' || lexer->lookahead > '9');
    }
    if (is_ascii_in(c, ")]},;:?=<>|&^*%")) return true;
    if (c == '!') {
        advance(lexer);
        return lexer->lookahead == '=';
    }
    Word word;
    size_t length = read_word(lexer, word);
    if (lexer->lookahead == '\\') return false;
    if (buf_equals(word, length, "with")) return reach_token(lexer) && lexer->lookahead == '{';
    if (buf_equals(word, length, "is") || buf_equals(word, length, "as") || buf_equals(word, length, "switch"))
        return true;
    // These pattern words are also variable names that an async function can await, as in `await or;`.
    if (buf_equals(word, length, "and") || buf_equals(word, length, "or") || buf_equals(word, length, "when"))
        return starts_pattern(lexer);
    return false;
}

// Excludes pattern starts that can also continue an awaited variable, such as `(` in `await or(x)` or the keyword in
// `await or is T`, so a pattern like `x is await or (1)` keeps the operator.
static bool starts_pattern(TSLexer *lexer) {
    if (!reach_token(lexer) || at_eof(lexer)) return false;
    int32_t c = lexer->lookahead;
    if (c == '.') {
        advance(lexer);
        return lexer->lookahead >= '0' && lexer->lookahead <= '9';
    }
    if (!is_id_start(c)) return (c >= '0' && c <= '9') || is_ascii_in(c, "@\\\"'${");
    Word word;
    size_t length = read_word(lexer, word);
    return lexer->lookahead == '\\' || !IS_WORD(word, length, OPERATOR_WORDS);
}

// Moves to the next token that the parser sees. Returns false after consuming a `/` that is a division operator or an
// unterminated comment.
static bool reach_token(TSLexer *lexer) { return !skip_trivia_and_directives(lexer); }

#endif
