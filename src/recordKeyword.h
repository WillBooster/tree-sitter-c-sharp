#ifndef TREE_SITTER_C_SHARP_RECORD_KEYWORD_H_
#define TREE_SITTER_C_SHARP_RECORD_KEYWORD_H_

static QuestionScanResult scan_record_keyword(TSLexer *lexer, const bool *valid_symbols);

static QuestionScanResult scan_contextual_word(TSLexer *lexer, const bool *valid_symbols) {
    QuestionScanResult record = scan_record_keyword(lexer, valid_symbols);
    return record == QUESTION_NOT_STARTED ? scan_await_identifier(lexer, valid_symbols) : record;
}

// code-gauge-allow functionCognitiveComplexity -- Constructor and creation lookahead share one marked keyword token.
static QuestionScanResult scan_record_keyword(TSLexer *lexer, const bool *valid_symbols) {
    if (!valid_symbols[RECORD_KEYWORD] || valid_symbols[DIRECTIVE_NEWLINE] || valid_symbols[FILE_DIRECTIVE_NEWLINE] ||
        valid_symbols[PRAGMA_TEXT] || valid_symbols[PRAGMA_BOUNDARY]) return QUESTION_NOT_STARTED;
    while (is_space_but_line_feed(lexer->lookahead) || is_line_terminator(lexer->lookahead)) skip(lexer);
    if (lexer->lookahead != 'r') return QUESTION_NOT_STARTED;
    char word[6];
    size_t length = consume_identifier_into(lexer, word, sizeof(word));
    if (!buf_equals(word, length, "record") || lexer->lookahead == '\\') return QUESTION_MISMATCHED;
    lexer->mark_end(lexer);
    if ((valid_symbols[CREATION_TYPE_START] || valid_symbols[RECORD_CONSTRUCTOR]) && skip_await_trivia(lexer)) {
        int32_t next = lexer->lookahead;
        if (valid_symbols[CREATION_TYPE_START] &&
            (next == '(' || next == '[' || next == '<' || next == '.' || next == '{' || next == ':' || next == '?' || next == '*'))
            return QUESTION_MISMATCHED;
        if (valid_symbols[RECORD_CONSTRUCTOR] && (next == '=' || next == ';' || next == ',' || next == '{'))
            return QUESTION_MISMATCHED;
        if (next == ':') {
            advance(lexer);
            if (lexer->lookahead != ':') next = 0;
        }
        if ((next == '(' || next == '<' || next == '.' || next == ':') && valid_symbols[RECORD_CONSTRUCTOR]) {
            lexer->result_symbol = RECORD_CONSTRUCTOR;
            return QUESTION_MATCHED;
        }
    }
    lexer->result_symbol = RECORD_KEYWORD;
    return QUESTION_MATCHED;
}

#endif
