#ifndef TREE_SITTER_C_SHARP_PRAGMA_DIRECTIVES_H_
#define TREE_SITTER_C_SHARP_PRAGMA_DIRECTIVES_H_

static bool is_structured_pragma_warning(TSLexer *lexer);
static bool is_structured_pragma_warning_list(TSLexer *lexer);
static bool is_structured_pragma_checksum(TSLexer *lexer);
static bool skip_pragma_space(TSLexer *lexer);
static bool is_pragma_tail(TSLexer *lexer);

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
    if (!skip_pragma_space(lexer)) return false;
    char action[8];
    size_t length = 0;
    while (length < sizeof(action) && lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        action[length++] = (char)lexer->lookahead;
        advance(lexer);
    }
    if (!buf_equals(action, length, "disable") && !buf_equals(action, length, "restore")) return false;
    if (lexer->lookahead == '\\' || is_directive_identifier_continue(lexer->lookahead)) return false;
    skip_pragma_space(lexer);
    if (lexer->eof(lexer) || is_line_terminator(lexer->lookahead) || lexer->lookahead == '/') return is_pragma_tail(lexer);
    return is_structured_pragma_warning_list(lexer);
}

// An identifier with a Unicode escape keeps the structured reading, whose grammar validates it.
static bool is_structured_pragma_warning_list(TSLexer *lexer) {
    for (;;) {
        if (!is_directive_identifier_continue(lexer->lookahead)) return lexer->lookahead == '\\';
        while (is_directive_identifier_continue(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead == '\\') return true;
        skip_pragma_space(lexer);
        if (lexer->lookahead != ',') return is_pragma_tail(lexer);
        advance(lexer);
        skip_pragma_space(lexer);
    }
}

static bool is_structured_pragma_checksum(TSLexer *lexer) {
    for (int i = 0; i < 3; i++) {
        skip_pragma_space(lexer);
        if (lexer->lookahead != '"') return false;
        advance(lexer);
        while (lexer->lookahead != '"') {
            if (lexer->eof(lexer) || is_line_terminator(lexer->lookahead)) return false;
            advance(lexer);
        }
        advance(lexer);
    }
    skip_pragma_space(lexer);
    return is_pragma_tail(lexer);
}

static bool skip_pragma_space(TSLexer *lexer) {
    bool skipped = false;
    for (; is_directive_horizontal(lexer->lookahead); skipped = true) advance(lexer);
    return skipped;
}

// A delimited comment keeps the structured reading because the grammar already handles comments as extras.
static bool is_pragma_tail(TSLexer *lexer) {
    if (lexer->eof(lexer) || is_line_terminator(lexer->lookahead)) return true;
    if (lexer->lookahead != '/') return false;
    advance(lexer);
    return lexer->lookahead == '/' || lexer->lookahead == '*';
}

#endif // TREE_SITTER_C_SHARP_PRAGMA_DIRECTIVES_H_
