#ifndef TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_
#define TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_

static bool scan_directive_word(TSLexer *lexer, const char *word);
static QuestionScanResult scan_if_alternative_directive(TSLexer *lexer, const bool *valid_symbols);
static QuestionScanResult scan_preprocessor_line_start(TSLexer *lexer, const bool *valid_symbols, bool next_line_directive);
static bool can_scan_file_directive(const bool *valid_symbols);

static QuestionScanResult scan_preprocessor_context(
    TSLexer *lexer, const bool *valid_symbols, bool next_line_directive
) {
    if (valid_symbols[PREPROCESSOR_LINE_START]) {
        QuestionScanResult directive = scan_preprocessor_line_start(lexer, valid_symbols, next_line_directive);
        if (directive != QUESTION_NOT_STARTED) return directive;
    }
    return scan_if_alternative_directive(lexer, valid_symbols);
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
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) advance(lexer);
    skip_ws_and_comments(lexer);
    if (!scan_directive_word(lexer, "else")) return QUESTION_MISMATCHED;
    lexer->result_symbol = IF_ALTERNATIVE_DIRECTIVE;
    return QUESTION_MATCHED;
}

static bool scan_directive_word(TSLexer *lexer, const char *word) {
    for (; *word; word++) {
        if (lexer->lookahead != *word) return false;
        advance(lexer);
    }
    return !is_id_continue(lexer->lookahead) && lexer->lookahead != '\\';
}

static QuestionScanResult scan_preprocessor_line_start(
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
    if (!scan_directive_word(lexer, "if")) return QUESTION_MISMATCHED;
    lexer->result_symbol = PREPROCESSOR_LINE_START;
    return QUESTION_MATCHED;
}

static bool can_scan_file_directive(const bool *valid_symbols) {
    return valid_symbols[FILE_DIRECTIVE_KIND] && !valid_symbols[FILE_DIRECTIVE_LITERAL_CONTEXT] && !valid_symbols[FILE_DIRECTIVE_PREPROC_ARG] &&
        !valid_symbols[END_OF_INPUT] && !valid_symbols[DIRECTIVE_NEWLINE] && !valid_symbols[FILE_DIRECTIVE_NEWLINE] && !valid_symbols[OPT_SEMI] &&
        !valid_symbols[RAW_STRING_CONTENT] && !valid_symbols[INTERPOLATION_STRING_CONTENT];
}

#endif // TREE_SITTER_C_SHARP_IF_ALTERNATIVE_DIRECTIVE_H_
