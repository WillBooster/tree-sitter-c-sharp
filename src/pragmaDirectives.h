#ifndef TREE_SITTER_C_SHARP_PRAGMA_DIRECTIVES_H_
#define TREE_SITTER_C_SHARP_PRAGMA_DIRECTIVES_H_

typedef enum {
    PRAGMA_GAP_TOKEN,
    PRAGMA_GAP_END,
    PRAGMA_GAP_STRAY,
} PragmaGap;

static bool is_structured_pragma_warning(TSLexer *lexer);
static bool is_structured_pragma_warning_list(TSLexer *lexer);
static bool is_structured_pragma_checksum(TSLexer *lexer);
static PragmaGap skip_pragma_gap(TSLexer *lexer);
static bool is_pragma_end(TSLexer *lexer);

static bool scan_pragma_boundary(TSLexer *lexer) {
    if (is_directive_identifier_continue(lexer->lookahead)) return false;
    lexer->mark_end(lexer);
    if (lexer->lookahead == '\\') {
        advance(lexer);
        if (lexer->lookahead == 'u' || lexer->lookahead == 'U') return false;
    }
    lexer->result_symbol = PRAGMA_BOUNDARY;
    return true;
}

static bool scan_pragma_text(TSLexer *lexer) {
    char name[8];
    size_t length = 0;
    while (length < sizeof(name) && lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        name[length++] = (char)lexer->lookahead;
        advance(lexer);
    }
    if (!is_directive_identifier_continue(lexer->lookahead) && !is_id_continue(lexer->lookahead) &&
        lexer->lookahead != '\\') {
        if (buf_equals(name, length, "warning") && is_structured_pragma_warning(lexer)) return false;
        if (buf_equals(name, length, "checksum") && is_structured_pragma_checksum(lexer)) return false;
    }
    return scan_preproc_arg(lexer, true, PRAGMA_TEXT);
}

// Roslyn reports malformed `warning` and `checksum` pragmas as warnings and ignores them, so only well-formed ones keep
// their structured children; the rest become opaque text like unknown pragmas.
static bool is_structured_pragma_warning(TSLexer *lexer) {
    if (skip_pragma_gap(lexer) != PRAGMA_GAP_TOKEN) return false;
    char action[8];
    size_t length = 0;
    while (length < sizeof(action) && lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        action[length++] = (char)lexer->lookahead;
        advance(lexer);
    }
    if (!buf_equals(action, length, "disable") && !buf_equals(action, length, "restore")) return false;
    if (lexer->lookahead == '\\' || is_directive_identifier_continue(lexer->lookahead)) return false;
    PragmaGap gap = skip_pragma_gap(lexer);
    if (gap != PRAGMA_GAP_TOKEN) return gap == PRAGMA_GAP_END;
    if (lexer->eof(lexer) || is_line_terminator(lexer->lookahead)) return true;
    return is_structured_pragma_warning_list(lexer);
}

// An identifier with a Unicode escape keeps the structured reading, whose grammar validates it.
static bool is_structured_pragma_warning_list(TSLexer *lexer) {
    for (;;) {
        if (!is_directive_identifier_continue(lexer->lookahead)) return lexer->lookahead == '\\';
        while (is_directive_identifier_continue(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead == '\\') return true;
        PragmaGap gap = skip_pragma_gap(lexer);
        if (gap != PRAGMA_GAP_TOKEN) return gap == PRAGMA_GAP_END;
        if (lexer->lookahead != ',') return lexer->eof(lexer) || is_line_terminator(lexer->lookahead);
        advance(lexer);
        if (skip_pragma_gap(lexer) != PRAGMA_GAP_TOKEN) return false;
    }
}

static bool is_structured_pragma_checksum(TSLexer *lexer) {
    for (int i = 0; i < 3; i++) {
        if (skip_pragma_gap(lexer) != PRAGMA_GAP_TOKEN || lexer->lookahead != '"') return false;
        advance(lexer);
        while (lexer->lookahead != '"') {
            if (lexer->eof(lexer) || is_line_terminator(lexer->lookahead)) return false;
            advance(lexer);
        }
        advance(lexer);
    }
    return is_pragma_end(lexer);
}

// The grammar reads comments as extras anywhere on the line, so this skips horizontal space and delimited comments closed
// on the line. A line comment or an unclosed delimited comment ends the checked part of the line (END), and a `/` that
// starts neither is STRAY. TOKEN leaves the lookahead at the next character, which may end the line.
static PragmaGap skip_pragma_gap(TSLexer *lexer) {
    for (;;) {
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead != '/') return PRAGMA_GAP_TOKEN;
        advance(lexer);
        if (lexer->lookahead == '/') return PRAGMA_GAP_END;
        if (lexer->lookahead != '*') return PRAGMA_GAP_STRAY;
        advance(lexer);
        for (;;) {
            if (lexer->eof(lexer) || is_line_terminator(lexer->lookahead)) return PRAGMA_GAP_END;
            bool star = lexer->lookahead == '*';
            advance(lexer);
            if (star && lexer->lookahead == '/') break;
        }
        advance(lexer);
    }
}

static bool is_pragma_end(TSLexer *lexer) {
    PragmaGap gap = skip_pragma_gap(lexer);
    if (gap != PRAGMA_GAP_TOKEN) return gap == PRAGMA_GAP_END;
    return lexer->eof(lexer) || is_line_terminator(lexer->lookahead);
}

#endif // TREE_SITTER_C_SHARP_PRAGMA_DIRECTIVES_H_
