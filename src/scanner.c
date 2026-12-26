// code-gauge-allow-file fileNcss -- Scanner dispatch and literal lifecycles share token state.
#include "tree_sitter/alloc.h"
#include "tree_sitter/array.h"
#include "tree_sitter/parser.h"

#include "characters.h"

enum TokenType {
    CONDITIONAL_ACCESS_QUESTION,
    PATTERN_TYPE_END,
    INTERPOLATION_QUOTE,
    INTERPOLATION_END_QUOTE,
    INTERPOLATION_BRACE,
    INTERPOLATION_BRACE_REST,
    INTERPOLATION_STRING_CONTENT,
    DIRECTIVE_NEWLINE,
    END_OF_INPUT,
    PREPROC_ARG,
    FILE_DIRECTIVE_SDK,
    FILE_DIRECTIVE_PACKAGE,
    FILE_DIRECTIVE_PROPERTY,
    FILE_DIRECTIVE_PROJECT,
    FILE_DIRECTIVE_REF,
    FILE_DIRECTIVE_INCLUDE,
    FILE_DIRECTIVE_EXCLUDE,
    FILE_DIRECTIVE_KIND,
    FILE_DIRECTIVE_LITERAL_CONTEXT,
    FILE_DIRECTIVE_NEWLINE,
    PRAGMA_BOUNDARY,
    PRAGMA_TEXT,
    PREPROC_INACTIVE,
    COMMENT,
    INTERPOLATION_START,
    RAW_STRING_LITERAL,
    LAMBDA_PAREN_OPEN,
    NULLABLE_QUESTION,
    TERNARY_QUESTION,
    TYPE_LIST_OPEN,
    AS_TYPE_END,
    LESS_THAN,
    TYPE_LIST_OR_LESS_THAN,
    NULLABLE_OR_TERNARY_QUESTION,
    AWAIT_IDENTIFIER,
    DESIGNATION_WORD,
    ARROW,
    EQUAL,
    NOT_EQUAL,
    DOUBLE_COLON,
    LOGICAL_AND,
    LOGICAL_OR,
    COALESCE,
    GREATER_EQUAL,
    INCREMENT,
    DECREMENT,
    POINTER_ARROW,
    ASSIGNMENT_OPERATOR,
    CONTEXTUAL_MODIFIER,
    FROM_KEYWORD,
    GLOBAL_KEYWORD,
    NAMEOF_KEYWORD,
    UNION_KEYWORD,
    YIELD_KEYWORD,
    SCOPED_KEYWORD,
    VAR_KEYWORD,
    WITH_KEYWORD,
    RECORD_KEYWORD,
    CREATION_NULLABLE_QUESTION,
};

typedef enum {
    REGULAR,
    VERBATIM,
    RAW,
} StringType;

typedef struct {
    uint8_t dollar_count;
    uint8_t quote_count;
    StringType string_type;
} Interpolation;

static inline bool is_verbatim(const Interpolation *interpolation) { return interpolation->string_type == VERBATIM; }

static inline bool is_raw(const Interpolation *interpolation) { return interpolation->string_type == RAW; }

typedef struct {
    bool next_file_directive;
    Array(Interpolation) interpolation_stack;
    uint32_t probe_ends[128];
} Scanner;

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static unsigned consume_run(TSLexer *lexer, int32_t c);
static bool finish_operator(TSLexer *lexer, const bool *valid_symbols, enum TokenType token);
static bool skip_block_comment(TSLexer *lexer);
static void advance_to_line_end(TSLexer *lexer);
static bool skip_trivia(TSLexer *lexer, bool directives);
static bool skip_inactive_section(TSLexer *lexer);

// Returns whether it stopped after a `/` that starts no comment, which the lexer is then past.
static bool skip_ws_and_comments(TSLexer *lexer) { return skip_trivia(lexer, false); }

// Skips directives as well, along with the entire inactive body after a branch that the written parser does not select.
static bool skip_trivia_and_directives(TSLexer *lexer) { return skip_trivia(lexer, true); }

static bool skip_trivia(TSLexer *lexer, bool directives) {
    bool line_start = false;
    for (;;) {
        int32_t c = lexer->lookahead;
        if (is_whitespace(c)) {
            line_start |= is_line_terminator(c);
            advance(lexer);
            continue;
        }
        if (directives && line_start && c == '#') {
            advance(lexer);
            if (!skip_inactive_section(lexer)) advance_to_line_end(lexer);
            continue;
        }
        if (c != '/') return false;
        line_start = false;
        advance(lexer);
        if (lexer->lookahead == '/') advance_to_line_end(lexer);
        else if (lexer->lookahead == '*') skip_block_comment(lexer);
        else return true;
    }
}

static bool scan_slash(TSLexer *lexer, const bool *valid_symbols) {
    advance(lexer);
    if (lexer->lookahead == '=') return finish_operator(lexer, valid_symbols, ASSIGNMENT_OPERATOR);
    if (lexer->lookahead != '*' || !valid_symbols[COMMENT]) return false;
    advance(lexer);
    const uint8_t stops = TSCommentStopLF | TSCommentStopCR | TSCommentStopNEL | TSCommentStopLS | TSCommentStopPS;
    lexer->scan_block_comment(lexer, stops);
    lexer->mark_end(lexer);
    lexer->result_symbol = COMMENT;
    return true;
}

static bool skip_block_comment(TSLexer *lexer) {
    advance(lexer);
    return lexer->scan_block_comment(lexer, 0) != TSBlockCommentUnterminated;
}

static void advance_to_line_end(TSLexer *lexer) {
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) advance(lexer);
}

static size_t consume_identifier_into(TSLexer *lexer, char *buf, size_t max) {
    size_t n = 0;
    while (is_id_continue(lexer->lookahead)) {
        if (n < max) buf[n] = lexer->lookahead <= 0x7F ? (char)lexer->lookahead : '?';
        n++;
        advance(lexer);
    }
    return n;
}

void *tree_sitter_c_sharp_external_scanner_create() {
    Scanner *scanner = ts_calloc(1, sizeof(Scanner));
    array_init(&scanner->interpolation_stack);
    return scanner;
}

void tree_sitter_c_sharp_external_scanner_destroy(void *payload) {
    Scanner *scanner = (Scanner *)payload;
    array_delete(&scanner->interpolation_stack);
    ts_free(scanner);
}

unsigned tree_sitter_c_sharp_external_scanner_serialize(void *payload, char *buffer) {
    Scanner *scanner = (Scanner *)payload;
    if (!scanner->next_file_directive && !scanner->interpolation_stack.size) return 0;
    if (scanner->interpolation_stack.size > UINT8_MAX) return 0;
    unsigned size = 0;
    buffer[size++] = (char)scanner->next_file_directive;
    buffer[size++] = (char)scanner->interpolation_stack.size;
    for (unsigned i = 0; i < scanner->interpolation_stack.size; i++) {
        Interpolation item = scanner->interpolation_stack.contents[i];
        buffer[size++] = (char)item.dollar_count;
        buffer[size++] = (char)item.quote_count;
        buffer[size++] = (char)item.string_type;
    }
    return size;
}

void tree_sitter_c_sharp_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    Scanner *scanner = (Scanner *)payload;
    scanner->next_file_directive = false;
    array_clear(&scanner->interpolation_stack);
    if (length < 2) return;
    unsigned count = (unsigned char)buffer[1];
    if (2 + count * 3 != length) return;
    scanner->next_file_directive = buffer[0] != 0;
    array_reserve(&scanner->interpolation_stack, count);
    scanner->interpolation_stack.size = count;
    for (unsigned i = 0; i < count; i++) {
        const char *item = buffer + 2 + i * 3;
        scanner->interpolation_stack.contents[i] = (Interpolation){
            .dollar_count = (unsigned char)item[0],
            .quote_count = (unsigned char)item[1],
            .string_type = (unsigned char)item[2],
        };
    }
}

// Distinguishes a lookahead that is untouched, so that other tokens may still be scanned, from one that is consumed in
// vain, after which the scan must fail so that the internal lexer starts over.
typedef enum {
    NOT_STARTED,
    MATCHED,
    MISMATCHED,
} ScanResult;

static bool consume_lambda_element(TSLexer *lexer, bool *saw_hard_modifier);

// Whole-word buffering avoids rewinding on the `ref` vs `readonly` prefix conflict (`TSLexer` has no rewind), and
// requiring a hard modifier rejects `(scoped x) =>` where `scoped` is a legal type name.
// code-gauge-allow functionCognitiveComplexity -- Parameter-list commas and balanced-group closing share the speculative cursor until `=>` is confirmed.
// code-gauge-allow functionNcss -- Parameter-list commas and balanced-group closing share the speculative cursor until `=>` is confirmed.
static ScanResult scan_lambda_paren_open(TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    if (lexer->lookahead != '(') return NOT_STARTED;
    advance(lexer);
    lexer->mark_end(lexer);

    #define BAIL return MISMATCHED
    bool saw_hard_modifier = false;
    bool expecting_element = true;

    for (;;) {
        if (skip_ws_and_comments(lexer)) BAIL;
        int32_t c = lexer->lookahead;
        if (at_eof(lexer)) BAIL;

        if (c == ')') {
            advance(lexer);
            if (skip_ws_and_comments(lexer) || !saw_hard_modifier || lexer->lookahead != '=') BAIL;
            advance(lexer);
            if (lexer->lookahead != '>') BAIL;
            lexer->result_symbol = LAMBDA_PAREN_OPEN;
            return MATCHED;
        }

        if (!expecting_element) {
            if (c != ',') BAIL;
            advance(lexer);
            expecting_element = true;
            continue;
        }

        if (!consume_lambda_element(lexer, &saw_hard_modifier)) BAIL;
        expecting_element = false;
    }
}
#undef BAIL

static bool consume_lambda_element(TSLexer *lexer, bool *saw_hard_modifier) {
    for (;;) {
        if (skip_ws_and_comments(lexer) || !is_id_start(lexer->lookahead)) return false;
        char buf[9];
        size_t n = consume_identifier_into(lexer, buf, sizeof(buf));
        if (buf_equals(buf, n, "ref") || buf_equals(buf, n, "out") ||
            buf_equals(buf, n, "in") || buf_equals(buf, n, "readonly")) {
            *saw_hard_modifier = true;
        } else if (!buf_equals(buf, n, "scoped")) {
            return true;
        }
    }
}

static bool scan_file_directive_prefix(TSLexer *lexer) {
    if (lexer->lookahead != '#') return false;
    advance(lexer);
    if (lexer->lookahead != ':') return false;
    advance(lexer);
    return true;
}

static bool scan_preproc_arg(TSLexer *lexer, enum TokenType symbol) {
    advance_to_line_end(lexer);
    lexer->mark_end(lexer);
    lexer->result_symbol = symbol;
    return true;
}

static bool scan_file_directive_kind(TSLexer *lexer);
static bool scan_pragma_boundary(TSLexer *lexer);
static bool scan_pragma_text(TSLexer *lexer);
static bool scan_preproc_inactive(TSLexer *lexer);
static bool scan_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols);

static void advance_identifier(TSLexer *lexer);
static int32_t advance_skipping_literal(TSLexer *lexer);

#include "contextualWords.h"
#include "interpolation.h"

static ScanResult scan_code(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols);
static ScanResult scan_message(TSLexer *lexer);
static bool scan_directive_end(Scanner *scanner, TSLexer *lexer, bool file_directive);
static bool scan_less_than(TSLexer *lexer, const bool *valid_symbols);
static bool scan_operator(TSLexer *lexer, const bool *valid_symbols);
static bool scan_greater_than(TSLexer *lexer, const bool *valid_symbols);
static bool scan_double_colon(TSLexer *lexer, const bool *valid_symbols);
static bool scan_raw_string(TSLexer *lexer, unsigned quotes);
static void skip_raw_string(TSLexer *lexer, unsigned quotes);
static bool scan_recovery(Scanner *scanner, TSLexer *lexer, bool next_file_directive);

// code-gauge-allow functionCognitiveComplexity -- A flat dispatch on the valid symbols.
// code-gauge-allow functionNcss -- A flat dispatch on the valid symbols.
bool tree_sitter_c_sharp_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    Scanner *scanner = (Scanner *)payload;

    bool next_file_directive = scanner->next_file_directive;
    scanner->next_file_directive = false;
    if (valid_symbols[PREPROC_ARG] && valid_symbols[RAW_STRING_LITERAL]) {
        return scan_recovery(scanner, lexer, next_file_directive);
    }

    if (valid_symbols[PRAGMA_BOUNDARY]) return scan_pragma_boundary(lexer);
    if (valid_symbols[PRAGMA_TEXT]) {
        while (is_directive_horizontal(lexer->lookahead)) skip(lexer);
        if (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) return scan_pragma_text(lexer);
    }

    // In a directive or literal, FILE_DIRECTIVE_LITERAL_CONTEXT is valid.
    if (valid_symbols[PREPROC_INACTIVE] && !valid_symbols[FILE_DIRECTIVE_LITERAL_CONTEXT] && !valid_symbols[PREPROC_ARG] &&
        !valid_symbols[FILE_DIRECTIVE_NEWLINE] && !valid_symbols[INTERPOLATION_STRING_CONTENT]) {
        ScanResult code = scan_code(scanner, lexer, valid_symbols);
        if (code != NOT_STARTED) return code == MATCHED;
    }

    if (valid_symbols[LAMBDA_PAREN_OPEN]) {
        ScanResult lambda = scan_lambda_paren_open(lexer);
        if (lambda != NOT_STARTED) return lambda == MATCHED;
    }

    if (valid_symbols[PREPROC_ARG]) {
        ScanResult message = scan_message(lexer);
        if (message != NOT_STARTED) return message == MATCHED;
    }
    if (valid_symbols[DIRECTIVE_NEWLINE] || valid_symbols[FILE_DIRECTIVE_NEWLINE]) {
        return scan_directive_end(scanner, lexer, valid_symbols[FILE_DIRECTIVE_NEWLINE]);
    }

    if (valid_symbols[RAW_STRING_LITERAL] || valid_symbols[INTERPOLATION_START]) {
        while (is_whitespace(lexer->lookahead)) skip(lexer);
        if (lexer->lookahead == '"') {
            unsigned quotes = consume_run(lexer, '"');
            return quotes >= 3 && valid_symbols[RAW_STRING_LITERAL] && scan_raw_string(lexer, quotes);
        }
        return is_ascii_in(lexer->lookahead, "$@") && valid_symbols[INTERPOLATION_START] &&
            scan_interpolation_start(scanner, lexer);
    }

    return scan_interpolation(scanner, lexer, valid_symbols);
}

// code-gauge-allow functionCognitiveComplexity -- A flat dispatch on the next character.
static ScanResult scan_code(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    // A directive ends at the line break that skipped whitespace would hide, and starts no other one.
    bool directive = valid_symbols[DIRECTIVE_NEWLINE];
    while (is_directive_horizontal(lexer->lookahead) || (!directive && is_line_terminator(lexer->lookahead))) skip(lexer);
    if (!directive && lexer->lookahead == '#') {
        advance(lexer);
        if (lexer->lookahead != ':') return scan_preproc_inactive(lexer) ? MATCHED : MISMATCHED;
        advance(lexer);
        return valid_symbols[FILE_DIRECTIVE_KIND] && scan_file_directive_kind(lexer) ? MATCHED : MISMATCHED;
    }
    if (!directive) {
        ScanResult word = scan_contextual_word(lexer, valid_symbols);
        if (word != NOT_STARTED) return word;
    }
    int32_t c = lexer->lookahead;
    if (!is_ascii_in(c, "/?<=!:&|+-*%^>")) return NOT_STARTED;
    bool matched = c == '/' ? scan_slash(lexer, valid_symbols)
        : c == '?'          ? scan_question(scanner, lexer, valid_symbols)
        : c == '<'          ? scan_less_than(lexer, valid_symbols)
                            : scan_operator(lexer, valid_symbols);
    return matched ? MATCHED : MISMATCHED;
}

// Reads the text after `#error`, `#region`, or the like.
static ScanResult scan_message(TSLexer *lexer) {
    while (is_directive_horizontal(lexer->lookahead)) skip(lexer);
    if (at_eof(lexer) || is_line_terminator(lexer->lookahead)) return NOT_STARTED;
    if (lexer->lookahead == '/') {
        advance(lexer);
        // The compiler reads only a leading `//` as a comment; `/*` and any later `//` belong to the message.
        if (lexer->lookahead == '/') return MISMATCHED;
    }
    return scan_preproc_arg(lexer, PREPROC_ARG) ? MATCHED : MISMATCHED;
}

// Reads the line break that ends a directive, or the end of the input, which no regex token can match.
static bool scan_directive_end(Scanner *scanner, TSLexer *lexer, bool file_directive) {
    while (is_directive_horizontal(lexer->lookahead)) skip(lexer);
    if (!is_line_terminator(lexer->lookahead)) {
        lexer->result_symbol = END_OF_INPUT;
        return at_eof(lexer);
    }
    bool cr = lexer->lookahead == '\r';
    advance(lexer);
    bool crlf = cr && lexer->lookahead == '\n';
    if (crlf) advance(lexer);
    lexer->mark_end(lexer);
    if (!file_directive && !crlf) {
        while (is_line_terminator(lexer->lookahead)) advance(lexer);
        lexer->mark_end(lexer);
    }
    while (is_whitespace(lexer->lookahead)) advance(lexer);
    scanner->next_file_directive = scan_file_directive_prefix(lexer);
    lexer->result_symbol = file_directive ? FILE_DIRECTIVE_NEWLINE : DIRECTIVE_NEWLINE;
    return true;
}

// Reads an operator of at least two characters. C# always takes the longest operator.
static bool scan_operator(TSLexer *lexer, const bool *valid_symbols) {
    static const struct {
        char text[2];
        enum TokenType token;
    } operators[] = {
        {"==", EQUAL},     {"!=", NOT_EQUAL}, {"=>", ARROW},     {"->", POINTER_ARROW},
        {"&&", LOGICAL_AND}, {"||", LOGICAL_OR}, {"++", INCREMENT}, {"--", DECREMENT},
    };
    int32_t first = lexer->lookahead;
    advance(lexer);
    if (first == '>') return scan_greater_than(lexer, valid_symbols);
    if (first == ':') return scan_double_colon(lexer, valid_symbols);
    for (size_t i = 0; i < sizeof operators / sizeof *operators; i++) {
        if (first == operators[i].text[0] && lexer->lookahead == operators[i].text[1]) {
            return finish_operator(lexer, valid_symbols, operators[i].token);
        }
    }
    return lexer->lookahead == '=' && finish_operator(lexer, valid_symbols, ASSIGNMENT_OPERATOR);
}

// A `>` may also close type arguments, before which no assignment or comparison starts.
static bool scan_greater_than(TSLexer *lexer, const bool *valid_symbols) {
    unsigned length = 1 + consume_run(lexer, '>');
    if (lexer->lookahead != '=' || length > 3) return false;
    return finish_operator(lexer, valid_symbols, length == 1 ? GREATER_EQUAL : ASSIGNMENT_OPERATOR) &&
        lexer->lookahead != '>';
}

// An interpolation format may start with a second `:`, and a `::` always precedes a name.
static bool scan_double_colon(TSLexer *lexer, const bool *valid_symbols) {
    if (lexer->lookahead != ':' || !finish_operator(lexer, valid_symbols, DOUBLE_COLON)) return false;
    while (is_whitespace(lexer->lookahead)) advance(lexer);
    return is_id_start(lexer->lookahead) || is_ascii_in(lexer->lookahead, "@\\");
}

// Ends an operator, of which only a last `=` or a repeated character may still be ahead.
static bool finish_operator(TSLexer *lexer, const bool *valid_symbols, enum TokenType token) {
    if (token != COALESCE) advance(lexer);
    lexer->mark_end(lexer);
    lexer->result_symbol = token;
    return valid_symbols[token];
}

// Reads the rest of a raw string after its opening quotes. An unterminated one extends to the end of the input.
static bool scan_raw_string(TSLexer *lexer, unsigned quotes) {
    skip_raw_string(lexer, quotes);
    lexer->mark_end(lexer);
    if (lexer->lookahead == 'u' || lexer->lookahead == 'U') {
        advance(lexer);
        if (lexer->lookahead == '8') {
            advance(lexer);
            lexer->mark_end(lexer);
        }
    }
    lexer->result_symbol = RAW_STRING_LITERAL;
    return true;
}

#include "pragmaDirectives.h"

// code-gauge-allow functionCognitiveComplexity -- Directive-kind recognition and fallback share the source line and marked token end.
static bool scan_file_directive_kind(TSLexer *lexer) {
    char kind[9] = {0};
    unsigned length = 0;
    while (!at_eof(lexer) && !is_directive_horizontal(lexer->lookahead) && !is_line_terminator(lexer->lookahead)) {
        int32_t c = lexer->lookahead;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (length < sizeof(kind) - 1) kind[length] = c > 0 && c < 128 ? c : '?';
        if (length < sizeof(kind)) length++;
        advance(lexer);
    }
    const char *kinds[] = {"sdk", "package", "property", "project", "ref", "include", "exclude"};
    lexer->result_symbol = FILE_DIRECTIVE_KIND;
    if (length < sizeof(kind)) {
        for (unsigned i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
            if (!strcmp(kind, kinds[i])) {
                lexer->result_symbol = FILE_DIRECTIVE_SDK + i;
                break;
            }
        }
    }
    lexer->mark_end(lexer);
    return true;
}

static bool scan_interpolation_recovery(Scanner *scanner, TSLexer *lexer) {
    Interpolation *interpolation = array_back(&scanner->interpolation_stack);
    unsigned quotes = 0;
    while (lexer->lookahead == '"' && quotes < interpolation->quote_count) {
        advance(lexer);
        quotes++;
    }
    if (!quotes || quotes != interpolation->quote_count || lexer->lookahead == '"') return false;
    array_pop(&scanner->interpolation_stack);
    lexer->result_symbol = INTERPOLATION_END_QUOTE;
    return true;
}

static bool scan_recovery(Scanner *scanner, TSLexer *lexer, bool next_file_directive) {
    bool line_start = next_file_directive;
    while (is_whitespace(lexer->lookahead)) {
        if (is_line_terminator(lexer->lookahead)) line_start = true;
        skip(lexer);
    }
    if (scanner->interpolation_stack.size && lexer->lookahead == '"') {
        return scan_interpolation_recovery(scanner, lexer);
    }
    if (lexer->lookahead != '#') return false;
    advance(lexer);
    if (lexer->lookahead != ':') return scan_preproc_inactive(lexer);
    advance(lexer);
    if (line_start) return scan_file_directive_kind(lexer);
    // Takes the rest of the line, where a `/*` opens no comment. Another reading can discard this token at each `#:` of
    // the line, so the limit keeps the time linear.
    for (unsigned budget = 1024; budget > 0 && !at_eof(lexer) && !is_line_terminator(lexer->lookahead); budget--) {
        advance(lexer);
    }
    lexer->mark_end(lexer);
    lexer->result_symbol = PREPROC_ARG;
    return true;
}

#include "preprocInactive.h"

// Skips the rest of a verbatim string after its `@"`: it spans lines and escapes a quote by doubling it.
static void skip_verbatim_string(TSLexer *lexer) {
    while (!at_eof(lexer)) {
        int32_t c = lexer->lookahead;
        advance(lexer);
        if (c == '"' && lexer->lookahead != '"') return;
        if (c == '"') advance(lexer);
    }
}

// Skips the rest of a raw string after its opening run of `quotes` quotes, through a run of as many.
static void skip_raw_string(TSLexer *lexer, unsigned quotes) {
    quotes += consume_run(lexer, '"');
    for (unsigned run = 0; !at_eof(lexer) && run < quotes;) {
        run = lexer->lookahead == '"' ? run + 1 : 0;
        advance(lexer);
    }
}

// Skips the rest of a regular string or character literal closed by `quote` on the same line.
static void skip_quoted_literal(TSLexer *lexer, int32_t quote) {
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead) && lexer->lookahead != quote) {
        if (lexer->lookahead == '\\') advance(lexer);
        advance(lexer);
    }
    advance(lexer);
}

// Advances past a character, skipping a whole comment or string or character literal, whose punctuation does not count.
// Returns the character, or 0 after a comment.
static int32_t advance_skipping_literal(TSLexer *lexer) {
    int32_t c = lexer->lookahead;
    advance(lexer);
    if (c == '/' && (lexer->lookahead == '/' || lexer->lookahead == '*')) {
        if (lexer->lookahead == '/') advance_to_line_end(lexer);
        else skip_block_comment(lexer);
        return 0;
    }
    if (c == '@' && lexer->lookahead == '"') {
        advance(lexer);
        skip_verbatim_string(lexer);
        return '"';
    }
    if (c == '"' && lexer->lookahead == '"') {
        advance(lexer);
        // `""` is an empty string, and a third quote opens a raw string.
        if (lexer->lookahead == '"') skip_raw_string(lexer, 2);
        return c;
    }
    if (c == '"' || c == '\'') skip_quoted_literal(lexer, c);
    return c;
}

typedef enum {
    TERNARY,
    NULLABLE,
    // Only the parse context tells a declaration (`T? x = y;`, `T? when = y;`) from a ternary operand (`c ? x = y : z`,
    // `c ? when : z`) or a pattern (`x is T? and not null`).
    NULLABLE_OR_TERNARY,
} QuestionReading;

static QuestionReading name_ends_type(TSLexer *lexer) {
    static const Word operators[] = {"is", "as", "switch", "with"};
    if (lexer->lookahead == '{' || lexer->lookahead == '@') return NULLABLE;
    if (is_ascii_in(lexer->lookahead, "(<#.")) return NULLABLE_OR_TERNARY;
    if (is_id_start(lexer->lookahead)) {
        Word word;
        size_t length = consume_identifier_into(lexer, word, sizeof word);
        return is_word(word, length, operators, sizeof operators / sizeof *operators) ? TERNARY : NULLABLE;
    }
    if (is_ascii_in(lexer->lookahead, ";,)")) return NULLABLE;
    if (lexer->lookahead != '=') return TERNARY;
    advance(lexer);
    return lexer->lookahead == '=' ? TERNARY : NULLABLE_OR_TERNARY;
}

static bool is_predefined_type(const char *word, size_t length) {
    static const Word types[] = {
        "bool", "byte", "char", "decimal", "double", "float", "int", "long", "object", "sbyte", "short", "string",
        "uint", "ulong", "ushort", "void",
    };
    return is_word(word, length, types, sizeof types / sizeof *types);
}

// Reads a `?` after a type, followed by an identifier: the identifier names a declaration or a local function, or is a
// keyword that continues a pattern or an expression after a type.
static QuestionReading identifier_follows_type(TSLexer *lexer, bool verbatim) {
    static const Word expression_starts[] = {
        "new", "typeof", "default", "null", "true", "false", "base", "sizeof", "checked", "unchecked",
        "throw", "stackalloc", "delegate", "ref", "static",
    };
    static const Word type_followers[] = {"in", "is", "as", "switch"};
    // Contextual keywords may also name a declaration (`DateTime? from = null;`) or be an operand (`c ? when : d`), and
    // `this` and `operator` follow the type of an indexer or operator.
    static const Word contextual[] = {"this", "operator", "await", "async", "from", "not", "nameof", "and", "or", "when", "where", "with"};
    Word word;
    size_t length = consume_identifier_into(lexer, word, sizeof word);
    // A verbatim identifier (`@await`) is never a keyword.
    bool keyword = !verbatim && length < sizeof word;
    if (keyword && is_word(word, length, contextual, sizeof contextual / sizeof *contextual)) return NULLABLE_OR_TERNARY;
    if (keyword && (is_predefined_type(word, length) ||
                    is_word(word, length, expression_starts, sizeof expression_starts / sizeof *expression_starts))) {
        return TERNARY;
    }
    if (keyword && is_word(word, length, type_followers, sizeof type_followers / sizeof *type_followers)) return NULLABLE;
    return skip_ws_and_comments(lexer) ? TERNARY : name_ends_type(lexer);
}

// Consumes the rest of an identifier, including Unicode escapes (`\u0061`), which appear nowhere else outside literals.
static void advance_identifier(TSLexer *lexer) {
    while (is_id_continue(lexer->lookahead) || lexer->lookahead == '\\') advance(lexer);
}

static bool select_question(TSLexer *lexer, const bool *valid_symbols, QuestionReading reading);

static QuestionReading read_question_operand(TSLexer *lexer);
static bool scan_bracket_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols, bool adjacent);
static bool probe_expression(TSLexer *lexer, unsigned dollars, unsigned nesting);
static bool consume_access_dot(TSLexer *lexer);

static bool scan_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead == '?') {
        advance(lexer);
        return finish_operator(lexer, valid_symbols, lexer->lookahead == '=' ? ASSIGNMENT_OPERATOR : COALESCE);
    }
    bool adjacent = lexer->lookahead == '[';
    if (!adjacent && skip_trivia_and_directives(lexer)) return select_question(lexer, valid_symbols, NULLABLE);
    if (lexer->lookahead == '[') return scan_bracket_question(scanner, lexer, valid_symbols, adjacent);
    if (valid_symbols[CONDITIONAL_ACCESS_QUESTION] && consume_access_dot(lexer)) {
        lexer->result_symbol = CONDITIONAL_ACCESS_QUESTION;
        return true;
    }
    QuestionReading reading = TERNARY;
    if (valid_symbols[CREATION_NULLABLE_QUESTION] || (valid_symbols[NULLABLE_QUESTION] && valid_symbols[TERNARY_QUESTION])) {
        reading = lexer->lookahead == '(' && valid_symbols[LAMBDA_PAREN_OPEN] && !valid_symbols[PATTERN_TYPE_END]
                      ? NULLABLE_OR_TERNARY
                      : read_question_operand(lexer);
    }
    return select_question(lexer, valid_symbols, reading);
}

static bool consume_access_dot(TSLexer *lexer) {
    if (lexer->lookahead != '.') return false;
    advance(lexer);
    return !is_ascii_in(lexer->lookahead, ".0123456789");
}

static bool starts_rank(TSLexer *lexer) {
    return !skip_trivia_and_directives(lexer) && is_ascii_in(lexer->lookahead, "],");
}

// code-gauge-allow functionCognitiveComplexity -- Both bracket readings share the same lookahead budget.
static bool scan_bracket_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols, bool adjacent) {
    if (valid_symbols[CREATION_NULLABLE_QUESTION]) return select_question(lexer, valid_symbols, NULLABLE);
    advance(lexer);
    bool rank = starts_rank(lexer);
    bool ambiguous = valid_symbols[TERNARY_QUESTION];
    if (rank) {
        // In an is-pattern even adjacent empty brackets can start a collection arm.
        if (!ambiguous || lexer->lookahead != ']' || !valid_symbols[PATTERN_TYPE_END] || !valid_symbols[NULLABLE_QUESTION]) {
            return select_question(lexer, valid_symbols, adjacent ? NULLABLE : NULLABLE_OR_TERNARY);
        }
        lexer->result_symbol = NULLABLE_QUESTION;
    } else {
        if (!valid_symbols[CONDITIONAL_ACCESS_QUESTION]) {
            // `new T?[n]` creates an array of nullable elements.
            return select_question(lexer, valid_symbols, adjacent ? NULLABLE_OR_TERNARY : TERNARY);
        }
        lexer->result_symbol = CONDITIONAL_ACCESS_QUESTION;
        if (adjacent || !ambiguous) return true;
    }
    // Per slot, the sum of probe lengths is at most the input size plus this overlap per read.
    const uint64_t overlap = 48 * 1024;
    TSLexerPosition pos;
    lexer->get_position(lexer, &pos);
    for (unsigned i = 0; i < sizeof scanner->probe_ends / sizeof *scanner->probe_ends; i++) {
        if (scanner->probe_ends[i] > pos.bytes + overlap) continue;
        bool accepted = probe_expression(lexer, 0, 0);
        lexer->get_position(lexer, &pos);
        scanner->probe_ends[i] = pos.bytes;
        return accepted;
    }
    return false;
}

enum { QUERY_DELIMITER = 0x110000, PROBE_LITERAL };

typedef struct {
    unsigned pending;
    int32_t clause;
    bool pattern;
    bool overlapping;
    bool nested_bracket;
    bool attribute_prefix;
    bool after_operand;
} ArmProbe;

static bool probe_suffix(TSLexer *lexer, int32_t c, ArmProbe *arm, bool attribute_name, bool arrow);
static bool nested_arm_token(TSLexer *lexer, int32_t *c, ArmProbe *arm);
static bool nested_rank(TSLexer *lexer, int32_t *c, ArmProbe *arm, bool adjacent);
static bool finish_question(TSLexer *lexer, int32_t c, const ArmProbe *arm);
static bool finish_hole(TSLexer *lexer, unsigned dollars, int32_t c);
static int32_t group_suffix(TSLexer *lexer, int32_t c, bool initial);
static int32_t probe_next(TSLexer *lexer, unsigned nesting, unsigned depth, ArmProbe *arm);
static bool probe_string(TSLexer *lexer, unsigned nesting, bool verbatim);
static bool probe_text(TSLexer *lexer, unsigned quotes, unsigned dollars, bool escaped);

// code-gauge-allow functionCognitiveComplexity -- The arm and hole terminators share the same delimiter walk.
static bool probe_expression(TSLexer *lexer, unsigned dollars, unsigned nesting) {
    unsigned depth = dollars ? 0 : 1;
    bool attribute_name = is_id_start(lexer->lookahead) || is_ascii_in(lexer->lookahead, "@\\");
    ArmProbe arm = {.attribute_prefix = true};
    const char *stops = dollars ? ":)]}" : ":;),]}?";
    int32_t c;
    while ((c = probe_next(lexer, nesting, depth, &arm)) >= 0) {
        if (!depth && is_ascii_in(c, stops) && !nested_arm_token(lexer, &c, &arm)) break;
        depth += is_ascii_in(c, "[({") - is_ascii_in(c, "])}");
        // An unfinished hole can otherwise invert the quotes and hide every later question.
        if (dollars && c == '}' && lexer->lookahead == '"') return false;
        if (depth || dollars || arm.clause == '=') continue;
        bool arrow = c == '=' && lexer->lookahead == '>';
        if (arrow && arm.attribute_prefix && !arm.clause) break;
        if (probe_suffix(lexer, c, &arm, attribute_name, arrow)) return true;
    }
    if (dollars) return finish_hole(lexer, dollars, c);
    return finish_question(lexer, c, &arm);
}

static bool probe_suffix(TSLexer *lexer, int32_t c, ArmProbe *arm, bool attribute_name, bool arrow) {
    if (arm->clause == QUERY_DELIMITER) {
        if (!attribute_name || (arm->after_operand && !is_ascii_in(c, ".<>]*)="))) return true;
        arm->after_operand = !is_ascii_in(c, ".<@");
        if (arm->attribute_prefix && arrow) arm->clause = '=';
        arm->attribute_prefix = c == ')';
        return false;
    }
    if (arrow || (arm->after_operand && c == QUERY_DELIMITER)) arm->clause = c;
    arm->after_operand = arm->clause || is_ascii_in(c, "]}\"'0123456789") || c == PROBE_LITERAL;
    if (!arm->attribute_prefix) return false;
    // A closing parenthesis elsewhere may be a cast on an identifier named select.
    arm->after_operand |= c == ')';
    int32_t suffix = group_suffix(lexer, c, true);
    if (suffix < 0) return true;
    arm->attribute_prefix = is_ascii_in(suffix, c == ']' ? "[(?" : "=?");
    arm->after_operand &= suffix != '/';
    return false;
}

// code-gauge-allow functionCognitiveComplexity -- Nested questions and colons share the pending count and one overlap limit.
// code-gauge-allow functionNcss -- Splitting the transitions would separate consuming a separator from counting it.
static bool nested_arm_token(TSLexer *lexer, int32_t *c, ArmProbe *arm) {
    if (arm->clause) return false;
    bool index = lexer->result_symbol == CONDITIONAL_ACCESS_QUESTION;
    if (*c == ':') {
        if (arm->pending) arm->pending--;
        else if (index && (arm->overlapping || arm->nested_bracket)) {
            // Allow one enclosing separator before recovery so repeated arms do not reduce the entire prefix.
            lexer->result_symbol = TERNARY_QUESTION;
            arm->pending++;
        } else return false;
        return true;
    }
    if (*c != '?' || (index && arm->attribute_prefix)) return false;
    if (lexer->result_symbol == TERNARY_QUESTION && (!arm->nested_bracket || !arm->pending || arm->pattern)) return false;
    bool adjacent = lexer->lookahead == '[';

    bool access = consume_run(lexer, '?') || skip_trivia_and_directives(lexer) || consume_access_dot(lexer);
    arm->overlapping |= index && (access || lexer->lookahead != '[');
    if (access) return true;
    if (lexer->lookahead == '[') {
        if (!index) return nested_rank(lexer, c, arm, adjacent);
        if (arm->nested_bracket && arm->overlapping) return false;
        arm->overlapping |= arm->nested_bracket;
        arm->nested_bracket = true;
        return true;
    }
    arm->pending++;
    return true;
}

static bool nested_rank(TSLexer *lexer, int32_t *c, ArmProbe *arm, bool adjacent) {
    advance(lexer);
    if (!starts_rank(lexer)) {
        if (adjacent) return false;
        *c = '[';
        arm->pending++;
        return true;
    }
    if (lexer->lookahead == ',') return false;
    advance(lexer);
    int32_t suffix = group_suffix(lexer, ']', false);
    if (suffix < 0) return lexer->lookahead != '?';
    if (suffix == ':') {
        arm->pending++;
        return true;
    }
    if (!arm->pattern) return false;
    // In a chain of type operators, a nullable guess can turn each remaining arm into a label.
    if (is_id_start(suffix)) {
        lexer->result_symbol = TERNARY_QUESTION;
        *c = 0;
        return false;
    }
    if (!is_ascii_in(suffix, "&|")) return false;
    // The next pattern checks the same overlap. Only the last pair needs to reach the separator.
    if (arm->overlapping) {
        *c = 0;
        return false;
    }
    arm->overlapping = true;
    return true;
}

static bool finish_question(TSLexer *lexer, int32_t c, const ArmProbe *arm) {
    if (arm->nested_bracket) {
        lexer->result_symbol = TERNARY_QUESTION;
        return c == '?' && arm->pattern;
    }
    if (lexer->result_symbol == TERNARY_QUESTION) return arm->pending || !c || c == '?';
    if (arm->clause == QUERY_DELIMITER && c != '=') return true;
    if (lexer->result_symbol == NULLABLE_QUESTION && ((c == ',' && !arm->clause) || (c == ':' && arm->overlapping))) return false;
    if (is_ascii_in(c, ":=")) lexer->result_symbol = TERNARY_QUESTION;
    return c != '?' || arm->attribute_prefix || arm->clause;
}

static bool finish_hole(TSLexer *lexer, unsigned dollars, int32_t c) {
    if (c != ':' && c != '}') return false;
    while (c == ':' && !at_eof(lexer) && lexer->lookahead != '}') advance(lexer);
    return consume_run(lexer, '}') + (c == '}') >= dollars;
}

// code-gauge-allow functionCognitiveComplexity -- Only top-level tokens need keyword classification.
static int32_t probe_next(TSLexer *lexer, unsigned nesting, unsigned depth, ArmProbe *arm) {
    if (skip_trivia_and_directives(lexer)) return '/';
    if (at_eof(lexer)) return -1;
    if (!nesting && !depth && is_id_start(lexer->lookahead)) {
        static const Word clauses[] = {"from", "join", "on", "equals", "into", "let", "orderby",
                                                  "ascending", "descending", "where", "group", "by", "select"};
        static const Word literals[] = {"true", "false", "null", "this", "base"};
        Word word;
        size_t length = consume_identifier_into(lexer, word, sizeof word);
        if (buf_equals(word, length, "is") || (arm->nested_bracket && buf_equals(word, length, "as"))) arm->pattern = true;
        if (is_word(word, length, clauses, sizeof clauses / sizeof *clauses)) return QUERY_DELIMITER;
        return is_word(word, length, literals, sizeof literals / sizeof *literals) ? PROBE_LITERAL : 0;
    }
    int32_t c = advance_skipping_literal(lexer);
    if (!depth && is_ascii_in(c, "(:+-/%&|^!={}")) arm->pattern = false;
    if (c == '$' || (c == '@' && lexer->lookahead == '$')) {
        return nesting < UINT8_MAX && probe_string(lexer, nesting + 1, c == '@') ? '"' : -1;
    }
    if (!nesting && c == ':' && lexer->lookahead == ':') {
        advance(lexer);
        return '.';
    }
    if (is_id_continue(c)) advance_identifier(lexer);
    return c;
}

static int32_t group_suffix(TSLexer *lexer, int32_t c, bool initial) {
    if (!is_ascii_in(c, "])")) return 0;
    int32_t suffix = skip_trivia_and_directives(lexer) ? '/' : lexer->lookahead;
    if (lexer->result_symbol != NULLABLE_QUESTION) return c == ']' && suffix == '.' ? -1 : suffix;
    if (initial && is_ascii_in(suffix, "+-*/%")) {
        lexer->result_symbol = TERNARY_QUESTION;
        return -1;
    }
    if (is_id_start(suffix)) return name_ends_type(lexer) == NULLABLE ? -1 : suffix;
    return is_ascii_in(suffix, ":+-*/%&|^!=<>") ? suffix : -1;
}

static bool probe_string(TSLexer *lexer, unsigned nesting, bool verbatim) {
    unsigned dollars = !verbatim + consume_run(lexer, '$');
    verbatim |= consume_run(lexer, '@') != 0;
    unsigned quotes = consume_run(lexer, '"');
    if (!quotes) return false;
    if (verbatim) quotes = 2 - quotes % 2;
    while (quotes != 2 && probe_text(lexer, quotes, dollars, quotes == 1 && !verbatim)) {
        if (!probe_expression(lexer, dollars, nesting)) return false;
    }
    return !at_eof(lexer);
}

static bool probe_text(TSLexer *lexer, unsigned quotes, unsigned dollars, bool escaped) {
    while (!at_eof(lexer)) {
        int32_t c = lexer->lookahead;
        if (c != '"' && c != '{') {
            advance(lexer);
            if (escaped && c == '\\') advance(lexer);
            continue;
        }
        unsigned n = consume_run(lexer, c);
        unsigned width = c == '"' ? quotes : dollars;
        bool delimiter = quotes == 1 ? n % 2 : n >= width;
        if (delimiter) return c == '{';
    }
    return false;
}

static unsigned consume_run(TSLexer *lexer, int32_t c) {
    unsigned n = 0;
    while (lexer->lookahead == c) {
        advance(lexer);
        n++;
    }
    return n;
}

static QuestionReading read_question_operand(TSLexer *lexer) {
    int32_t c = lexer->lookahead;
    if (c == '&' || c == '!') {
        advance(lexer);
        return lexer->lookahead == (c == '&' ? '&' : '=') ? NULLABLE : TERNARY;
    }
    if (c == '@') advance(lexer);
    if (c == '@' || is_id_start(c)) return identifier_follows_type(lexer, c == '@');
    return at_eof(lexer) || is_ascii_in(c, ")]},;:=><|?{%") ? NULLABLE : TERNARY;
}

// Emits the `?` of the reading among those the parser accepts here.
static bool select_question(TSLexer *lexer, const bool *valid_symbols, QuestionReading reading) {
    bool both = valid_symbols[NULLABLE_QUESTION] && valid_symbols[TERNARY_QUESTION];
    if (reading == NULLABLE && valid_symbols[CREATION_NULLABLE_QUESTION]) {
        lexer->result_symbol = CREATION_NULLABLE_QUESTION;
    } else if (reading == NULLABLE_OR_TERNARY && both) {
        lexer->result_symbol = NULLABLE_OR_TERNARY_QUESTION;
    } else if (valid_symbols[NULLABLE_QUESTION] && (reading == NULLABLE || !valid_symbols[TERNARY_QUESTION])) {
        lexer->result_symbol = NULLABLE_QUESTION;
    } else if (valid_symbols[TERNARY_QUESTION]) {
        lexer->result_symbol = TERNARY_QUESTION;
    } else {
        return false;
    }
    return true;
}

#include "typeArguments.h"
