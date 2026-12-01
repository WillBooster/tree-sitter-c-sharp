#ifndef TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_
#define TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_

static bool scan_directive_word(TSLexer *lexer, const char *word);
static bool scan_if_alternative_tail(TSLexer *lexer);
static QuestionScanResult scan_preprocessor_line_directive(TSLexer *lexer, const bool *valid_symbols, bool next_line_directive);
static bool can_scan_file_directive(const bool *valid_symbols);
static QuestionScanResult scan_conditional_directive_word(TSLexer *lexer, const bool *valid_symbols);
static bool scan_conditional_directive_line(
    TSLexer *lexer, const char *word, unsigned size, TSLexerCheckpoint *delimiter_end
);
static bool scan_conditional_delimiter_suffix(TSLexer *lexer, bool allow_eof, TSLexerCheckpoint *delimiter_end);
static bool scan_conditional_condition_line(TSLexer *lexer);

static QuestionScanResult scan_line_bound_directive(
    TSLexer *lexer, const bool *valid_symbols, bool next_line_directive
) {
    if (valid_symbols[PREPROCESSOR_LINE_CONTEXT_IF] || valid_symbols[PREPROCESSOR_LINE_ELIF] ||
        valid_symbols[PREPROCESSOR_LINE_ELSE] || valid_symbols[PREPROCESSOR_LINE_ENDIF] ||
        valid_symbols[PREPROCESSOR_BRANCH_END]) {
        QuestionScanResult directive = scan_preprocessor_line_directive(lexer, valid_symbols, next_line_directive);
        if (directive != QUESTION_NOT_STARTED) return directive;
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
    TSLexer *lexer, const bool *valid_symbols, bool next_line_directive
) {
    bool line_start = next_line_directive || lexer->get_column(lexer) == 0;
    while (is_directive_horizontal(lexer->lookahead) || is_line_terminator(lexer->lookahead)) {
        line_start |= is_line_terminator(lexer->lookahead);
        skip(lexer);
    }
    if (lexer->lookahead != '#') return QUESTION_NOT_STARTED;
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

static QuestionScanResult scan_conditional_directive_word(TSLexer *lexer, const bool *valid_symbols) {
    char word[5];
    unsigned size = 0;
    while (size < sizeof(word) && lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        word[size++] = (char)lexer->lookahead;
        advance(lexer);
    }
    if (is_directive_identifier_continue(lexer->lookahead) || lexer->lookahead == '\\') return QUESTION_MISMATCHED;
    TSLexerCheckpoint delimiter_end;
    lexer->get_checkpoint(lexer, &delimiter_end);
    if (!scan_conditional_directive_line(lexer, word, size, &delimiter_end)) return QUESTION_MISMATCHED;
    if (valid_symbols[PREPROCESSOR_BRANCH_END] && buf_equals(word, size, "endif")) {
        lexer->result_symbol = PREPROCESSOR_BRANCH_END;
        return QUESTION_MATCHED;
    }
    if (valid_symbols[IF_ALTERNATIVE_DIRECTIVE] && buf_equals(word, size, "if") && scan_if_alternative_tail(lexer)) {
        lexer->result_symbol = IF_ALTERNATIVE_DIRECTIVE;
        return QUESTION_MATCHED;
    }
    static const struct {
        enum TokenType symbol;
        enum TokenType context;
        const char *name;
    } directives[] = {
        {PREPROCESSOR_LINE_IF, PREPROCESSOR_LINE_CONTEXT_IF, "if"},
        {PREPROCESSOR_LINE_ELIF, PREPROCESSOR_LINE_ELIF, "elif"},
        {PREPROCESSOR_LINE_ELSE, PREPROCESSOR_LINE_ELSE, "else"},
        {PREPROCESSOR_LINE_ENDIF, PREPROCESSOR_LINE_ENDIF, "endif"},
    };
    for (unsigned i = 0; i < sizeof(directives) / sizeof(directives[0]); i++) {
        enum TokenType symbol = directives[i].symbol;
        if (!valid_symbols[symbol] || !valid_symbols[directives[i].context] ||
            !buf_equals(word, size, directives[i].name)) continue;
        lexer->mark_end_at(lexer, &delimiter_end);
        lexer->result_symbol = symbol;
        return QUESTION_MATCHED;
    }
    return QUESTION_MISMATCHED;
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

static bool can_scan_file_directive(const bool *valid_symbols) {
    return valid_symbols[FILE_DIRECTIVE_KIND] && !valid_symbols[FILE_DIRECTIVE_LITERAL_CONTEXT] && !valid_symbols[FILE_DIRECTIVE_PREPROC_ARG] &&
        !valid_symbols[END_OF_INPUT] && !valid_symbols[DIRECTIVE_NEWLINE] && !valid_symbols[FILE_DIRECTIVE_NEWLINE] && !valid_symbols[OPT_SEMI] &&
        !valid_symbols[RAW_STRING_CONTENT] && !valid_symbols[INTERPOLATION_STRING_CONTENT];
}

#endif // TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_
