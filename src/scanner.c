// code-gauge-allow-file fileNcss -- Scanner dispatch and literal lifecycles share token state.
#include "tree_sitter/alloc.h"
#include "tree_sitter/array.h"
#include "tree_sitter/parser.h"

#include "identifierCharacters.h"

enum TokenType {
    OPT_SEMI,
    INTERPOLATION_REGULAR_START,
    INTERPOLATION_VERBATIM_START,
    INTERPOLATION_RAW_START,
    INTERPOLATION_START_QUOTE,
    INTERPOLATION_END_QUOTE,
    INTERPOLATION_OPEN_BRACE,
    INTERPOLATION_CLOSE_BRACE,
    INTERPOLATION_STRING_CONTENT,
    RAW_STRING_START,
    RAW_STRING_END,
    RAW_STRING_CONTENT,
    LAMBDA_PAREN_OPEN,
    END_OF_INPUT,
    DIRECTIVE_NEWLINE,
    FILE_DIRECTIVE_PREPROC_ARG,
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
    CONDITIONAL_ACCESS_QUESTION,
    NULLABLE_QUESTION,
    TERNARY_QUESTION,
    TYPE_LIST_OPEN,
    PATTERN_TYPE_END,
    AS_TYPE_END,
    LESS_THAN,
    TYPE_LIST_OR_LESS_THAN,
    NULLABLE_OR_TERNARY_QUESTION,
    AWAIT_IDENTIFIER,
    RECORD_KEYWORD,
    RECORD_CONSTRUCTOR,
    MEMBER_RECORD_MODIFIER,
    CREATION_TYPE_START,
    CREATION_NULLABLE_QUESTION,
    COMMENT,
};

typedef enum {
    REGULAR = 1 << 0,
    VERBATIM = 1 << 1,
    RAW = 1 << 2,
} StringType;

typedef struct {
    uint8_t dollar_count;
    uint8_t open_brace_count;
    uint8_t quote_count;
    StringType string_type;
} Interpolation;

static inline bool is_regular(Interpolation *interpolation) { return interpolation->string_type & REGULAR; }

static inline bool is_verbatim(Interpolation *interpolation) { return interpolation->string_type & VERBATIM; }

static inline bool is_raw(Interpolation *interpolation) { return interpolation->string_type & RAW; }

typedef struct {
    uint8_t quote_count;
    bool next_file_directive;
    Array(Interpolation) interpolation_stack;
    uint32_t probe_ends[128];
} Scanner;

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static inline bool is_line_terminator(int32_t c) {
    return c == '\r' || c == '\n' || c == 0x85 || c == 0x2028 || c == 0x2029;
}

// Use a fixed set for end-of-input lookahead: `iswspace` depends on the C library and locale (it rejects NBSP on macOS).
// Line terminators that remain here are handled by the grammar when end-of-input lookahead fails.
static inline bool is_space_but_line_feed(int32_t c) {
    return c == '\t' || c == '\v' || c == '\f' || c == '\r' || c == ' ' || c == 0xA0 || c == 0x3000 || c == 0xFEFF;
}

static unsigned consume_run(TSLexer *lexer, int32_t c);
static bool skip_block_comment(TSLexer *lexer);
static void advance_to_line_end(TSLexer *lexer);

// Returns whether it stopped after a `/` that starts no comment, which the lexer is then past.
static bool skip_ws_and_comments(TSLexer *lexer) {
    for (;;) {
        int32_t c = lexer->lookahead;
        if (is_space_but_line_feed(c) || is_line_terminator(c)) {
            advance(lexer);
            continue;
        }
        if (c != '/') return false;
        advance(lexer);
        if (lexer->lookahead == '/') advance_to_line_end(lexer);
        else if (lexer->lookahead == '*') skip_block_comment(lexer);
        else return true;
    }
}

static bool scan_block_extra(TSLexer *lexer) {
    advance(lexer);
    if (lexer->lookahead != '*') return false;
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
    if (!scanner->quote_count && !scanner->next_file_directive && !scanner->interpolation_stack.size) return 0;
    if (scanner->interpolation_stack.size * 4 + 3 > TREE_SITTER_SERIALIZATION_BUFFER_SIZE) return 0;
    unsigned size = 0;
    buffer[size++] = (char)scanner->quote_count;
    buffer[size++] = (char)scanner->next_file_directive;
    buffer[size++] = (char)scanner->interpolation_stack.size;
    for (unsigned i = 0; i < scanner->interpolation_stack.size; i++) {
        Interpolation item = scanner->interpolation_stack.contents[i];
        buffer[size++] = (char)item.dollar_count;
        buffer[size++] = (char)item.open_brace_count;
        buffer[size++] = (char)item.quote_count;
        buffer[size++] = (char)item.string_type;
    }
    return size;
}

void tree_sitter_c_sharp_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    Scanner *scanner = (Scanner *)payload;
    scanner->quote_count = 0;
    scanner->next_file_directive = false;
    array_clear(&scanner->interpolation_stack);
    if (length < 3) return;
    unsigned count = (unsigned char)buffer[2];
    if (3 + count * 4 != length) return;
    scanner->quote_count = (unsigned char)buffer[0];
    scanner->next_file_directive = buffer[1] != 0;
    array_reserve(&scanner->interpolation_stack, count);
    scanner->interpolation_stack.size = count;
    for (unsigned i = 0; i < count; i++) {
        const char *item = buffer + 3 + i * 4;
        scanner->interpolation_stack.contents[i] = (Interpolation){
            .dollar_count = (unsigned char)item[0],
            .open_brace_count = (unsigned char)item[1],
            .quote_count = (unsigned char)item[2],
            .string_type = (unsigned char)item[3],
        };
    }
}

// Distinguishes untouched lookahead (safe to fall through) from a speculative advance past '(' (must return false so
// tree-sitter rewinds instead of letting later handlers emit spans starting at the pre-'(' cursor).
typedef enum {
    LAMBDA_SCAN_NO_PAREN,
    LAMBDA_SCAN_FAILED_AFTER_PAREN,
    LAMBDA_SCAN_SUCCESS,
} LambdaScanResult;

static bool consume_lambda_element(TSLexer *lexer, bool *saw_hard_modifier);

// Whole-word buffering avoids rewinding on the `ref` vs `readonly` prefix conflict (`TSLexer` has no rewind), and
// requiring a hard modifier rejects `(scoped x) =>` where `scoped` is a legal type name.
// code-gauge-allow functionCognitiveComplexity -- Parameter-list commas and balanced-group closing share the speculative cursor until `=>` is confirmed.
// code-gauge-allow functionNcss -- Parameter-list commas and balanced-group closing share the speculative cursor until `=>` is confirmed.
static LambdaScanResult scan_lambda_paren_open(TSLexer *lexer) {
    while (is_unicode_whitespace(lexer->lookahead)) skip(lexer);
    if (lexer->lookahead != '(') return LAMBDA_SCAN_NO_PAREN;
    advance(lexer);
    lexer->mark_end(lexer);

    #define BAIL return LAMBDA_SCAN_FAILED_AFTER_PAREN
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
            return LAMBDA_SCAN_SUCCESS;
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

static bool scan_preproc_arg(TSLexer *lexer, bool opaque, enum TokenType symbol) {
    lexer->mark_end(lexer);
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
        int32_t c = lexer->lookahead;
        advance(lexer);
        if (!opaque && c == '/') {
            if (lexer->lookahead == '*') break;
            if (at_eof(lexer) || is_line_terminator(lexer->lookahead)) {
                lexer->mark_end(lexer);
                break;
            }
            advance(lexer);
        }
        lexer->mark_end(lexer);
    }
    lexer->result_symbol = symbol;
    return true;
}

static bool is_directive_horizontal(int32_t c);
static bool scan_file_directive_kind(TSLexer *lexer);
static bool scan_pragma_boundary(TSLexer *lexer);
static bool scan_pragma_text(TSLexer *lexer);
static bool scan_preproc_inactive(TSLexer *lexer);
static bool skip_inactive_section(TSLexer *lexer);
static bool scan_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols);

typedef enum {
    QUESTION_NOT_STARTED,
    QUESTION_MATCHED,
    QUESTION_MISMATCHED,
} QuestionScanResult;

static void advance_identifier(TSLexer *lexer);
static int32_t advance_skipping_literal(TSLexer *lexer);

#include "awaitIdentifier.h"
#include "recordKeyword.h"

static bool scan_less_than(TSLexer *lexer, const bool *valid_symbols);
static bool scan_recovery(Scanner *scanner, TSLexer *lexer, bool next_file_directive);

bool tree_sitter_c_sharp_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    Scanner *scanner = (Scanner *)payload;

    uint8_t brace_advanced = 0;
    uint8_t quote_count = 0;
    bool did_advance = false;

    bool next_file_directive = scanner->next_file_directive;
    scanner->next_file_directive = false;
    if (valid_symbols[OPT_SEMI] && valid_symbols[INTERPOLATION_REGULAR_START]) {
        return scan_recovery(scanner, lexer, next_file_directive);
    }

    if (valid_symbols[PRAGMA_BOUNDARY]) return scan_pragma_boundary(lexer);
    if (valid_symbols[PRAGMA_TEXT]) {
        while (is_directive_horizontal(lexer->lookahead)) skip(lexer);
        if (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) return scan_pragma_text(lexer);
    }

    // Outside directives and literals, where FILE_DIRECTIVE_LITERAL_CONTEXT is valid, a `#` starts a directive. Skipping
    // whitespace before a zero-width OPT_SEMI would extend the node that ends with it.
    bool directive_end = valid_symbols[DIRECTIVE_NEWLINE];
    bool code_trivia = valid_symbols[PREPROC_INACTIVE] && !valid_symbols[OPT_SEMI] &&
        !valid_symbols[FILE_DIRECTIVE_LITERAL_CONTEXT] && !valid_symbols[FILE_DIRECTIVE_PREPROC_ARG] &&
        !valid_symbols[FILE_DIRECTIVE_NEWLINE] && !valid_symbols[RAW_STRING_CONTENT] &&
        !valid_symbols[INTERPOLATION_STRING_CONTENT] && (directive_end || !valid_symbols[END_OF_INPUT]);
    if (code_trivia) {
        while (is_directive_horizontal(lexer->lookahead) || (!directive_end && is_line_terminator(lexer->lookahead))) {
            skip(lexer);
        }
        if (!directive_end && lexer->lookahead == '#') {
            advance(lexer);
            if (lexer->lookahead != ':') return scan_preproc_inactive(lexer);
            advance(lexer);
            return valid_symbols[FILE_DIRECTIVE_KIND] && scan_file_directive_kind(lexer);
        }
        if (valid_symbols[COMMENT] && lexer->lookahead == '/') return scan_block_extra(lexer);
    }

    QuestionScanResult word = scan_contextual_word(lexer, valid_symbols);
    if (word != QUESTION_NOT_STARTED) return word == QUESTION_MATCHED;

    if ((valid_symbols[CONDITIONAL_ACCESS_QUESTION] || valid_symbols[NULLABLE_QUESTION] || valid_symbols[TERNARY_QUESTION] ||
         valid_symbols[CREATION_NULLABLE_QUESTION]) &&
        !valid_symbols[OPT_SEMI]) {
        while (is_unicode_whitespace(lexer->lookahead)) skip(lexer);
        if (lexer->lookahead == '?') return scan_question(scanner, lexer, valid_symbols);
    }

    if ((valid_symbols[TYPE_LIST_OPEN] || valid_symbols[LESS_THAN]) && !valid_symbols[OPT_SEMI]) {
        while (is_unicode_whitespace(lexer->lookahead)) skip(lexer);
        if (lexer->lookahead == '<') return scan_less_than(lexer, valid_symbols);
    }

    if (valid_symbols[LAMBDA_PAREN_OPEN]) {
        LambdaScanResult lambda = scan_lambda_paren_open(lexer);
        if (lambda != LAMBDA_SCAN_NO_PAREN) return lambda == LAMBDA_SCAN_SUCCESS;
    }

    if (valid_symbols[FILE_DIRECTIVE_PREPROC_ARG]) {
        while (lexer->lookahead == ' ' || lexer->lookahead == '\t' || lexer->lookahead == '\v' || lexer->lookahead == '\f') skip(lexer);
        while (is_space_but_line_feed(lexer->lookahead) && !is_line_terminator(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead == '#') return scan_file_directive_prefix(lexer) && scan_preproc_arg(lexer, false, FILE_DIRECTIVE_PREPROC_ARG);
    }
    if (valid_symbols[DIRECTIVE_NEWLINE] || valid_symbols[FILE_DIRECTIVE_NEWLINE]) {
        while (is_directive_horizontal(lexer->lookahead)) skip(lexer);
        if (is_line_terminator(lexer->lookahead)) {
            bool cr = lexer->lookahead == '\r';
            advance(lexer);
            bool crlf = cr && lexer->lookahead == '\n';
            if (crlf) advance(lexer);
            lexer->mark_end(lexer);
            if (!valid_symbols[FILE_DIRECTIVE_NEWLINE] && !crlf) {
                while (is_line_terminator(lexer->lookahead)) advance(lexer);
                lexer->mark_end(lexer);
            }
            while (is_directive_horizontal(lexer->lookahead) || is_line_terminator(lexer->lookahead)) advance(lexer);
            scanner->next_file_directive = scan_file_directive_prefix(lexer);
            lexer->result_symbol = valid_symbols[FILE_DIRECTIVE_NEWLINE] ? FILE_DIRECTIVE_NEWLINE : DIRECTIVE_NEWLINE;
            return true;
        }
    }

    // A directive may end the input without a line break, which no regex token can match.
    if (valid_symbols[END_OF_INPUT]) {
        while (is_space_but_line_feed(lexer->lookahead)) skip(lexer);
        lexer->result_symbol = END_OF_INPUT;
        return at_eof(lexer);
    }

    if (valid_symbols[OPT_SEMI]) {
        lexer->result_symbol = OPT_SEMI;
        if (lexer->lookahead == ';') advance(lexer);
        return true;
    }

    if (valid_symbols[RAW_STRING_START]) {
        while (is_unicode_whitespace(lexer->lookahead)) skip(lexer);

        quote_count = consume_run(lexer, '"');
        if (quote_count >= 3) {
            lexer->result_symbol = RAW_STRING_START;
            scanner->quote_count = quote_count;
            return true;
        }
    }

    if (valid_symbols[RAW_STRING_END] && lexer->lookahead == '"') {
        quote_count = consume_run(lexer, '"');
        if (quote_count == scanner->quote_count) {
            lexer->result_symbol = RAW_STRING_END;
            scanner->quote_count = 0;
            return true;
        }

        did_advance = quote_count > 0;
    }

    if (valid_symbols[RAW_STRING_CONTENT]) {
        while (!at_eof(lexer)) {
            if (lexer->lookahead == '"') {
                lexer->mark_end(lexer);
                quote_count = consume_run(lexer, '"');
                if (quote_count == scanner->quote_count) {
                    lexer->result_symbol = RAW_STRING_CONTENT;
                    return true;
                }
            }
            advance(lexer);
            did_advance = true;
        }
        lexer->mark_end(lexer);
        lexer->result_symbol = RAW_STRING_CONTENT;
        return true;
    }

    if (valid_symbols[INTERPOLATION_REGULAR_START] || valid_symbols[INTERPOLATION_VERBATIM_START] ||
        valid_symbols[INTERPOLATION_RAW_START]) {
        while (is_unicode_whitespace(lexer->lookahead)) skip(lexer);

        bool is_verbatim = lexer->lookahead == '@';
        if (is_verbatim) advance(lexer);
        uint8_t dollar_advanced = quote_count ? 0 : consume_run(lexer, '$');

        if (dollar_advanced > 0 && (lexer->lookahead == '"' || lexer->lookahead == '@')) {
            lexer->result_symbol = INTERPOLATION_REGULAR_START;
            Interpolation interpolation = {
                .dollar_count = dollar_advanced,
                .open_brace_count = 0,
                .quote_count = 0,
                .string_type = 0,
            };

            if (is_verbatim || lexer->lookahead == '@') {
                if (lexer->lookahead == '@') {
                    advance(lexer);
                    is_verbatim = true;
                }
                lexer->result_symbol = INTERPOLATION_VERBATIM_START;
                interpolation.string_type = VERBATIM;
            }

            lexer->mark_end(lexer);
            advance(lexer);
            interpolation.string_type |= REGULAR;

            if (lexer->lookahead == '"' && !is_verbatim) {
                advance(lexer);
                if (lexer->lookahead == '"') {
                    lexer->result_symbol = INTERPOLATION_RAW_START;
                    interpolation.string_type = RAW;
                }
            }
            array_push(&scanner->interpolation_stack, interpolation);

            return true;
        }
    }

    if (valid_symbols[INTERPOLATION_START_QUOTE] && scanner->interpolation_stack.size > 0) {
        Interpolation *current_interpolation = array_back(&scanner->interpolation_stack);

        while (lexer->lookahead == '"') {
            advance(lexer);
            current_interpolation->quote_count++;
            if (is_verbatim(current_interpolation) || is_regular(current_interpolation)) break;
        }

        lexer->result_symbol = INTERPOLATION_START_QUOTE;
        return current_interpolation->quote_count > 0;
    }

    if (valid_symbols[INTERPOLATION_END_QUOTE] && scanner->interpolation_stack.size > 0) {
        Interpolation *current_interpolation = array_back(&scanner->interpolation_stack);

        while (lexer->lookahead == '"') {
            advance(lexer);
            quote_count++;
            if (is_verbatim(current_interpolation) && quote_count == 2) {
                lexer->mark_end(lexer);
                did_advance = true;
                quote_count = 0;
            }
        }

        if (is_verbatim(current_interpolation) && did_advance && quote_count == 1) {
            lexer->result_symbol = INTERPOLATION_STRING_CONTENT;
            return valid_symbols[INTERPOLATION_STRING_CONTENT];
        }

        if (quote_count == current_interpolation->quote_count) {
            lexer->result_symbol = INTERPOLATION_END_QUOTE;
            array_pop(&scanner->interpolation_stack);
            return true;
        }

        did_advance = did_advance || quote_count > 0;
    }

    if (valid_symbols[INTERPOLATION_OPEN_BRACE] && scanner->interpolation_stack.size > 0) {
        Interpolation *current_interpolation = array_back(&scanner->interpolation_stack);

        if (did_advance) lexer->mark_end(lexer);

        while (lexer->lookahead == '{' && brace_advanced < current_interpolation->dollar_count) {
            advance(lexer);
            brace_advanced++;
            if (is_raw(current_interpolation) && !did_advance && brace_advanced == 1) lexer->mark_end(lexer);
        }

        if (!is_raw(current_interpolation) && brace_advanced == 1 && lexer->lookahead == '{') {
            advance(lexer);
            brace_advanced = 0;
            did_advance = true;
        }

        if (is_raw(current_interpolation) && brace_advanced == current_interpolation->dollar_count && lexer->lookahead == '{') {
            lexer->result_symbol = INTERPOLATION_STRING_CONTENT;
            return valid_symbols[INTERPOLATION_STRING_CONTENT];
        }

        if (brace_advanced > 0 && brace_advanced == current_interpolation->dollar_count &&
            (brace_advanced == 0 || lexer->lookahead != '{')) {
            if (did_advance) {
                lexer->result_symbol = INTERPOLATION_STRING_CONTENT;
                return valid_symbols[INTERPOLATION_STRING_CONTENT];
            }
            lexer->mark_end(lexer);
            current_interpolation->open_brace_count = brace_advanced;
            lexer->result_symbol = INTERPOLATION_OPEN_BRACE;
            return true;
        }
    }

    if (valid_symbols[INTERPOLATION_CLOSE_BRACE] && scanner->interpolation_stack.size > 0) {
        uint8_t brace_advanced = 0;
        Interpolation *current_interpolation = array_back(&scanner->interpolation_stack);

        while (is_unicode_whitespace(lexer->lookahead)) advance(lexer);

        while (lexer->lookahead == '}') {
            advance(lexer);
            brace_advanced++;

            if (brace_advanced == current_interpolation->open_brace_count) {
                current_interpolation->open_brace_count = 0;
                lexer->mark_end(lexer);
                lexer->result_symbol = INTERPOLATION_CLOSE_BRACE;
                return true;
            }
        }

        return false;
    }

    if (valid_symbols[INTERPOLATION_STRING_CONTENT] && scanner->interpolation_stack.size > 0) {
        lexer->result_symbol = INTERPOLATION_STRING_CONTENT;
        Interpolation *current_interpolation = array_back(&scanner->interpolation_stack);
        bool raw = is_raw(current_interpolation);
        bool verbatim = !raw && is_verbatim(current_interpolation);
        bool regular = !raw && !verbatim && is_regular(current_interpolation);

        while (!at_eof(lexer)) {
            if (raw) {
                if (lexer->lookahead == '"') {
                    lexer->mark_end(lexer);
                    advance(lexer);
                    if (lexer->lookahead == '"') {
                        uint8_t quote_advanced = 1 + consume_run(lexer, '"');
                        if (quote_advanced == current_interpolation->quote_count) return did_advance;
                    }
                }
            } else if (verbatim) {
                if (lexer->lookahead == '"') {
                    lexer->mark_end(lexer);
                    advance(lexer);
                    if (lexer->lookahead != '"') return did_advance;
                    advance(lexer);
                    did_advance = true;
                    continue;
                }
            } else if (regular) {
                if (lexer->lookahead == '\\' || is_line_terminator(lexer->lookahead) || lexer->lookahead == '"') {
                    lexer->mark_end(lexer);
                    return did_advance;
                }
            }

            if ((raw || verbatim || regular) && lexer->lookahead == '{') {
                lexer->mark_end(lexer);
                while (lexer->lookahead == '{' && brace_advanced < current_interpolation->open_brace_count) {
                    advance(lexer);
                    brace_advanced++;
                }
                if (brace_advanced == current_interpolation->open_brace_count &&
                    (brace_advanced == 0 || lexer->lookahead != '{')) {
                    return did_advance;
                }
            }

            if (lexer->lookahead != '{') brace_advanced = 0;
            advance(lexer);
            did_advance = true;
        }

        lexer->mark_end(lexer);
        return did_advance;
    }

    return false;
}

static bool is_directive_horizontal(int32_t c) {
    return c == ' ' || c == '\t' || c == '\v' || c == '\f' || c == 0xA0 || c == 0x1680 ||
        (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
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

// code-gauge-allow functionCognitiveComplexity -- Quote-width and brace-count synchronization share the active interpolation frame.
// code-gauge-allow functionNcss -- Quote-width and brace-count synchronization share the active interpolation frame.
static bool scan_interpolation_recovery(Scanner *scanner, TSLexer *lexer) {
    Interpolation *interpolation = array_back(&scanner->interpolation_stack);
    bool closes_hole = lexer->lookahead == '}';
    bool line_end = false;
    if (closes_hole) {
        if (!interpolation->open_brace_count) return false;
        unsigned braces = 0;
        while (lexer->lookahead == '}' && braces < interpolation->open_brace_count) {
            advance(lexer);
            braces++;
        }
        if (braces != interpolation->open_brace_count) return false;
        lexer->mark_end(lexer);
        if (is_regular(interpolation) && !is_verbatim(interpolation)) {
            while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
            line_end = is_line_terminator(lexer->lookahead);
        }
    }
    unsigned quotes = 0;
    while (lexer->lookahead == '"' && quotes < interpolation->quote_count) {
        advance(lexer);
        quotes++;
    }
    if (!line_end && (!quotes || quotes != interpolation->quote_count || lexer->lookahead == '"')) return false;
    if (closes_hole) {
        interpolation->open_brace_count = 0;
        lexer->result_symbol = INTERPOLATION_CLOSE_BRACE;
    } else {
        array_pop(&scanner->interpolation_stack);
        lexer->result_symbol = INTERPOLATION_END_QUOTE;
    }
    return true;
}

static bool scan_recovery(Scanner *scanner, TSLexer *lexer, bool next_file_directive) {
    bool line_start = next_file_directive;
    while (is_directive_horizontal(lexer->lookahead) || is_line_terminator(lexer->lookahead)) {
        if (is_line_terminator(lexer->lookahead)) line_start = true;
        skip(lexer);
    }
    if (scanner->interpolation_stack.size && (lexer->lookahead == '"' || lexer->lookahead == '}')) {
        return scan_interpolation_recovery(scanner, lexer);
    }
    if (lexer->lookahead != '#') return false;
    advance(lexer);
    if (lexer->lookahead != ':') return scan_preproc_inactive(lexer);
    advance(lexer);
    return line_start ? scan_file_directive_kind(lexer) : scan_preproc_arg(lexer, true, FILE_DIRECTIVE_PREPROC_ARG);
}

#include "preprocInactive.h"

typedef char QuestionKeyword[sizeof("stackalloc")];

static bool is_word(const char *word, size_t length, const QuestionKeyword *words, size_t count) {
    if (length >= sizeof *words) return false;
    for (size_t i = 0; i < count; i++) {
        if (buf_equals(word, length, words[i])) return true;
    }
    return false;
}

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
    static const QuestionKeyword operators[] = {"is", "as", "switch", "with"};
    if (lexer->lookahead == '{' || lexer->lookahead == '@') return NULLABLE;
    if (is_ascii_in(lexer->lookahead, "(<#")) return NULLABLE_OR_TERNARY;
    if (is_id_start(lexer->lookahead)) {
        QuestionKeyword word;
        size_t length = consume_identifier_into(lexer, word, sizeof word);
        return is_word(word, length, operators, sizeof operators / sizeof *operators) ? TERNARY : NULLABLE;
    }
    if (is_ascii_in(lexer->lookahead, ";,)")) return NULLABLE;
    if (lexer->lookahead != '=') return TERNARY;
    advance(lexer);
    return lexer->lookahead == '=' || lexer->lookahead == '>' ? TERNARY : NULLABLE_OR_TERNARY;
}

static bool is_predefined_type(const char *word, size_t length) {
    static const QuestionKeyword types[] = {
        "bool", "byte", "char", "decimal", "double", "float", "int", "long", "object", "sbyte", "short", "string",
        "uint", "ulong", "ushort", "void",
    };
    return is_word(word, length, types, sizeof types / sizeof *types);
}

// Reads a `?` after a type, followed by an identifier: the identifier names a declaration or a local function, or is a
// keyword that continues a pattern or an expression after a type.
static QuestionReading identifier_follows_type(TSLexer *lexer, bool verbatim) {
    static const QuestionKeyword expression_starts[] = {
        "new", "typeof", "default", "null", "true", "false", "this", "base", "sizeof", "checked", "unchecked",
        "throw", "stackalloc", "delegate", "ref", "static",
    };
    static const QuestionKeyword type_followers[] = {"in", "is", "as", "switch"};
    // Contextual keywords may also name a declaration (`DateTime? from = null;`) or be an operand (`c ? when : d`).
    static const QuestionKeyword contextual[] = {"await", "async", "from", "not", "nameof", "and", "or", "when", "where", "with"};
    QuestionKeyword word;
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

// The written parser's branch selection can take this read past an entire inactive body.
static bool skip_trivia_and_directives(TSLexer *lexer) {
    while (!skip_ws_and_comments(lexer)) {
        if (lexer->lookahead != '#') return false;
        advance(lexer);
        if (!skip_inactive_section(lexer)) advance_to_line_end(lexer);
    }
    return true;
}

static QuestionReading read_question_operand(TSLexer *lexer);
static bool scan_bracket_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols, bool adjacent);
static bool probe_expression(TSLexer *lexer, unsigned dollars, unsigned nesting);
static bool consume_access_dot(TSLexer *lexer);

static bool scan_question(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead == '?') return false;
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
    bool ambiguous = valid_symbols[TERNARY_QUESTION] && !valid_symbols[INTERPOLATION_CLOSE_BRACE];
    if (rank) {
        // In an is-pattern even adjacent empty brackets can start a collection arm.
        if (!ambiguous || lexer->lookahead != ']' || !valid_symbols[PATTERN_TYPE_END] || !valid_symbols[NULLABLE_QUESTION]) {
            return select_question(lexer, valid_symbols, adjacent ? NULLABLE : NULLABLE_OR_TERNARY);
        }
        lexer->result_symbol = NULLABLE_QUESTION;
    } else {
        if (!valid_symbols[CONDITIONAL_ACCESS_QUESTION]) return select_question(lexer, valid_symbols, TERNARY);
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
        if (arm->attribute_prefix && arrow) arm->clause = '=';
        arm->attribute_prefix = c == ')';
        return !attribute_name || c == QUERY_DELIMITER;
    }
    if (arrow || (arm->after_operand && c == QUERY_DELIMITER)) arm->clause = c;
    arm->after_operand = is_ascii_in(c, "]}\"'0123456789") || c == PROBE_LITERAL;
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
    if (*c != '?' || lexer->result_symbol == TERNARY_QUESTION || (index && arm->attribute_prefix)) return false;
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
        static const QuestionKeyword clauses[] = {"from", "join", "on", "equals", "into", "let", "orderby",
                                                  "ascending", "descending", "where", "group", "by", "select"};
        static const QuestionKeyword literals[] = {"true", "false", "null", "this", "base"};
        QuestionKeyword word;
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
        return 0;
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

// Reads the token after the closing `>` of type arguments: one of the followers that the C# compiler prefers as
// closing them (§6.2.5), such as `(`, `)`, `.` or `;`, does, even where a comparison could also continue with it.
static enum TokenType type_arguments_end(TSLexer *lexer, bool pattern) {
    if (skip_trivia_and_directives(lexer)) return LESS_THAN;
    int32_t c = lexer->lookahead;
    if (pattern && is_ascii_in(c, "<>")) return TYPE_LIST_OPEN;
    if (is_id_start(c) || c == '@' || c == '\\') return pattern ? TYPE_LIST_OPEN : TYPE_LIST_OR_LESS_THAN;
    if (c == '!' || c == '=') {
        advance(lexer);
        bool closes = lexer->lookahead == '=' || (c == '=' && lexer->lookahead == '>');
        return closes ? TYPE_LIST_OPEN : LESS_THAN;
    }
    return at_eof(lexer) || is_ascii_in(c, "()]}:;,.?|^&[{*") ? TYPE_LIST_OPEN : LESS_THAN;
}

// Whether a token cannot follow a complete type (a name, `?`, `]`, or `>`) in type arguments: only a tuple element name
// follows one without a separator, and a tuple type never does, so `(` after one is a call.
static bool follows_complete_type(int32_t c, bool identifier, unsigned parentheses) {
    return (identifier && parentheses == 0) || c == '(';
}

static bool scan_type_name(TSLexer *lexer);

// code-gauge-allow functionCognitiveComplexity -- Bracket depths and identifier adjacency share one bounded forward scan.
// code-gauge-allow functionNcss -- Bracket depths and identifier adjacency share one bounded forward scan.
static bool type_arguments_follow(TSLexer *lexer, bool *definite) {
    unsigned angles = 1;
    unsigned parentheses = 0;
    bool after_identifier = false;
    for (unsigned budget = 128; budget > 0; budget--) {
        if (skip_trivia_and_directives(lexer) || at_eof(lexer)) return false;
        int32_t c = lexer->lookahead;
        bool identifier = is_id_start(c) || c == '@' || c == '\\';
        if (after_identifier && follows_complete_type(c, identifier, parentheses)) return false;
        after_identifier = identifier || is_ascii_in(c, "?]>");
        if (identifier) {
            *definite |= scan_type_name(lexer) && angles == 1;
            continue;
        }
        advance(lexer);
        switch (c) {
            case '>':
                if (--angles == 0) return parentheses == 0;
                break;
            case '<':
                angles++;
                break;
            case '(':
                parentheses++;
                break;
            case ')':
                if (parentheses-- == 0) return false;
                break;
            case ':':
                if (lexer->lookahead != ':') return false;
                advance(lexer);
                break;
            case '[':
                if (!starts_rank(lexer)) return false;
                *definite |= angles == 1;
                break;
            case '?':
                *definite |= angles == 1;
                break;
            default:
                if (!is_ascii_in(c, ".,*]")) return false;
        }
    }
    return false;
}

static bool scan_type_name(TSLexer *lexer) {
    QuestionKeyword word;
    size_t length = consume_identifier_into(lexer, word, sizeof word);
    if (!length) advance(lexer);
    bool predefined = length && lexer->lookahead != '\\' && is_predefined_type(word, length);
    advance_identifier(lexer);
    return predefined && !skip_trivia_and_directives(lexer) && lexer->lookahead != '.';
}

// The lexer is at `<` where type arguments or a comparison may follow. `<<`, `<=`, and `<<=` are left to the grammar.
static bool scan_less_than(TSLexer *lexer, const bool *valid_symbols) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead == '<' || lexer->lookahead == '=') return false;
    // In a type context the closing angle can precede an operator. Speculating on a comparison
    // at the comma in `o is A<T,U> x` would also reduce every enclosing conditional.
    lexer->result_symbol = TYPE_LIST_OPEN;
    if (!valid_symbols[LESS_THAN]) return true;
    bool definite = false;
    bool pattern = valid_symbols[PATTERN_TYPE_END];
    if (!valid_symbols[TYPE_LIST_OPEN] || !type_arguments_follow(lexer, &definite)) {
        lexer->result_symbol = LESS_THAN;
    } else if (valid_symbols[AS_TYPE_END] || (definite && pattern)) {
        return true;
    } else if (pattern && lexer->lookahead == '>') {
        // After a pattern, `A < B >>> n` shifts B, but `A<B>> n` compares the type test with n.
        if (consume_run(lexer, '>') == 2 && lexer->lookahead != '=') lexer->result_symbol = LESS_THAN;
    } else {
        lexer->result_symbol = type_arguments_end(lexer, pattern);
    }
    return true;
}
