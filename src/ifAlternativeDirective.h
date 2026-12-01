#ifndef TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_
#define TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_

static bool scan_directive_word(TSLexer *lexer, const char *word);
static bool scan_if_alternative_tail(TSLexer *lexer);
static QuestionScanResult scan_preprocessor_line_directive(TSLexer *lexer, const bool *valid_symbols, uint32_t directive_byte);
static bool can_scan_file_directive(const bool *valid_symbols);
static QuestionScanResult scan_conditional_directive_word(TSLexer *lexer, const bool *valid_symbols);
static bool has_directive_keyword_boundary(TSLexer *lexer, bool error_directive);
static bool scan_conditional_directive_line(
    TSLexer *lexer, const char *word, unsigned size, TSLexerCheckpoint *delimiter_end
);
static bool scan_conditional_delimiter_suffix(TSLexer *lexer, bool allow_eof, TSLexerCheckpoint *delimiter_end);
static bool scan_conditional_condition_line(TSLexer *lexer);

static uint32_t current_directive_byte(const TSLexer *lexer) {
    if (lexer->lookahead != '#') return UINT32_MAX;
    TSLexerPosition position;
    lexer->get_position(lexer, &position);
    return position.bytes;
}

static QuestionScanResult scan_line_bound_directive(
    Scanner *scanner, TSLexer *lexer, const bool *valid_symbols, uint32_t directive_byte
) {
    if (valid_symbols[PREPROCESSOR_LINE_CONTEXT_IF] || valid_symbols[PREPROCESSOR_LINE_ELIF] ||
        valid_symbols[PREPROCESSOR_LINE_ELSE] || valid_symbols[PREPROCESSOR_LINE_ENDIF] ||
        valid_symbols[PREPROCESSOR_BRANCH_END] || valid_symbols[PREPROCESSOR_BRANCH_ERROR]) {
        QuestionScanResult directive = scan_preprocessor_line_directive(lexer, valid_symbols, directive_byte);
        if (directive == QUESTION_MATCHED && lexer->result_symbol == PREPROCESSOR_BRANCH_END) {
            TSLexerPosition end;
            lexer->get_mark_end(lexer, &end);
            scanner->next_line_directive_byte = end.bytes;
        }
        return directive;
    }
    return QUESTION_NOT_STARTED;
}

// Marks an `#if` after an if statement's consequence when its first branch continues that statement with `else`.
// Deciding here keeps a directive that starts the next statement from being read as part of the if statement.
static QuestionScanResult scan_if_alternative_directive(TSLexer *lexer, const bool *valid_symbols) {
    if (!valid_symbols[IF_ALTERNATIVE_DIRECTIVE]) return QUESTION_NOT_STARTED;
    while (is_space_but_line_feed(lexer->lookahead) || is_line_terminator(lexer->lookahead)) skip(lexer);
    if (lexer->lookahead != '#') return QUESTION_NOT_STARTED;
    lexer->mark_end(lexer);
    advance(lexer);
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    if (!scan_directive_word(lexer, "if")) return QUESTION_MISMATCHED;
    if (!scan_if_alternative_tail(lexer)) return QUESTION_MISMATCHED;
    lexer->result_symbol = IF_ALTERNATIVE_DIRECTIVE;
    return QUESTION_MATCHED;
}

static bool scan_if_alternative_tail(TSLexer *lexer) {
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) advance(lexer);
    skip_ws_and_comments(lexer);
    return scan_directive_word(lexer, "else");
}

static bool scan_directive_word(TSLexer *lexer, const char *word) {
    for (; *word; word++) {
        if (lexer->lookahead != *word) return false;
        advance(lexer);
    }
    return !is_id_continue(lexer->lookahead) && lexer->lookahead != '\\';
}

static QuestionScanResult scan_preprocessor_line_directive(
    TSLexer *lexer, const bool *valid_symbols, uint32_t directive_byte
) {
    bool line_start = lexer->get_column(lexer) == 0;
    while (is_directive_horizontal(lexer->lookahead) || is_line_terminator(lexer->lookahead)) {
        line_start |= is_line_terminator(lexer->lookahead);
        skip(lexer);
    }
    if (lexer->lookahead != '#') return QUESTION_NOT_STARTED;
    line_start |= directive_byte != UINT32_MAX && current_directive_byte(lexer) == directive_byte;
    lexer->mark_end(lexer);
    advance(lexer);
    if (lexer->lookahead == ':' && can_scan_file_directive(valid_symbols)) {
        advance(lexer);
        return scan_file_directive_kind(lexer) ? QUESTION_MATCHED : QUESTION_MISMATCHED;
    }
    if (!line_start) return QUESTION_MISMATCHED;
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    return scan_conditional_directive_word(lexer, valid_symbols);
}

static const struct {
    enum TokenType symbol;
    enum TokenType context;
    const char *name;
} LineBoundDirectives[] = {
    {PREPROCESSOR_LINE_IF, PREPROCESSOR_LINE_CONTEXT_IF, "if"},
    {PREPROCESSOR_LINE_ELIF, PREPROCESSOR_LINE_ELIF, "elif"},
    {PREPROCESSOR_LINE_ELSE, PREPROCESSOR_LINE_ELSE, "else"},
    {PREPROCESSOR_LINE_ENDIF, PREPROCESSOR_LINE_ENDIF, "endif"},
    {PREPROCESSOR_BRANCH_ERROR, PREPROCESSOR_BRANCH_ERROR, "error"},
};

static QuestionScanResult scan_conditional_directive_word(TSLexer *lexer, const bool *valid_symbols) {
    char word[5];
    unsigned size = 0;
    while (size < sizeof(word) && lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        word[size++] = (char)lexer->lookahead;
        advance(lexer);
    }
    TSLexerCheckpoint delimiter_end;
    lexer->get_checkpoint(lexer, &delimiter_end);
    if (!has_directive_keyword_boundary(lexer, buf_equals(word, size, "error"))) return QUESTION_MISMATCHED;
    if (!scan_conditional_directive_line(lexer, word, size, &delimiter_end)) return QUESTION_MISMATCHED;
    if (valid_symbols[PREPROCESSOR_BRANCH_END] && buf_equals(word, size, "endif")) {
        lexer->result_symbol = PREPROCESSOR_BRANCH_END;
        return QUESTION_MATCHED;
    }
    if (valid_symbols[IF_ALTERNATIVE_DIRECTIVE] && buf_equals(word, size, "if") && scan_if_alternative_tail(lexer)) {
        lexer->result_symbol = IF_ALTERNATIVE_DIRECTIVE;
        return QUESTION_MATCHED;
    }
    for (unsigned i = 0; i < sizeof(LineBoundDirectives) / sizeof(LineBoundDirectives[0]); i++) {
        enum TokenType symbol = LineBoundDirectives[i].symbol;
        if (!valid_symbols[symbol] || !valid_symbols[LineBoundDirectives[i].context] ||
            !buf_equals(word, size, LineBoundDirectives[i].name)) continue;
        lexer->mark_end_at(lexer, &delimiter_end);
        lexer->result_symbol = symbol;
        return QUESTION_MATCHED;
    }
    return QUESTION_MISMATCHED;
}

static bool has_directive_keyword_boundary(TSLexer *lexer, bool error_directive) {
    if (lexer->lookahead != '\\') return !is_directive_identifier_continue(lexer->lookahead);
    if (!error_directive) return false;
    advance(lexer);
    return lexer->lookahead != 'u' && lexer->lookahead != 'U';
}

static bool scan_conditional_directive_line(
    TSLexer *lexer, const char *word, unsigned size, TSLexerCheckpoint *delimiter_end
) {
    if (buf_equals(word, size, "if") || buf_equals(word, size, "elif")) return scan_conditional_condition_line(lexer);
    bool endif = buf_equals(word, size, "endif");
    if (endif || buf_equals(word, size, "else")) return scan_conditional_delimiter_suffix(lexer, endif, delimiter_end);
    return true;
}

static bool scan_conditional_delimiter_suffix(TSLexer *lexer, bool allow_eof, TSLexerCheckpoint *delimiter_end) {
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    lexer->get_checkpoint(lexer, delimiter_end);
    if (lexer->lookahead == '/') {
        advance(lexer);
        return lexer->lookahead == '/';
    }
    return is_line_terminator(lexer->lookahead) || (allow_eof && at_eof(lexer));
}

static bool scan_conditional_condition_line(TSLexer *lexer) {
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
        if (lexer->lookahead == '/') {
            advance(lexer);
            return lexer->lookahead == '/';
        }
        advance(lexer);
    }
    return is_line_terminator(lexer->lookahead);
}

static bool scan_preprocessor_error_arg(TSLexer *lexer) {
    while (is_directive_horizontal(lexer->lookahead)) skip(lexer);
    return !at_eof(lexer) && !is_line_terminator(lexer->lookahead) &&
        scan_preproc_arg(lexer, true, PREPROCESSOR_ERROR_ARG);
}

static bool can_scan_file_directive(const bool *valid_symbols) {
    return valid_symbols[FILE_DIRECTIVE_KIND] && !valid_symbols[FILE_DIRECTIVE_LITERAL_CONTEXT] && !valid_symbols[FILE_DIRECTIVE_PREPROC_ARG] &&
        !valid_symbols[END_OF_INPUT] && !valid_symbols[DIRECTIVE_NEWLINE] && !valid_symbols[FILE_DIRECTIVE_NEWLINE] && !valid_symbols[OPT_SEMI] &&
        !valid_symbols[RAW_STRING_CONTENT] && !valid_symbols[INTERPOLATION_STRING_CONTENT];
}

#endif // TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_
