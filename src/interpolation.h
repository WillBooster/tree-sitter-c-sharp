#ifndef TREE_SITTER_C_SHARP_INTERPOLATION_H_
#define TREE_SITTER_C_SHARP_INTERPOLATION_H_

// Interpolated strings: their start, quotes, text, and the braces of their holes.

static bool scan_interpolation_start(Scanner *scanner, TSLexer *lexer);
static bool scan_opening_quote(Interpolation *interpolation, TSLexer *lexer);
static bool scan_brace_rest(Interpolation *interpolation, TSLexer *lexer);
static bool scan_interpolation_text(Scanner *scanner, TSLexer *lexer);
static bool consume_quotes(const Interpolation *interpolation, TSLexer *lexer);
static bool consume_braces(const Interpolation *interpolation, TSLexer *lexer, bool has_text);

static bool scan_interpolation(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    if (scanner->interpolation_stack.size == 0) return false;
    Interpolation *interpolation = array_back(&scanner->interpolation_stack);
    if (valid_symbols[INTERPOLATION_QUOTE]) return scan_opening_quote(interpolation, lexer);
    // Only the holes of a raw string can close with more than one brace.
    if (valid_symbols[INTERPOLATION_BRACE_REST] && is_raw(interpolation) && interpolation->dollar_count > 1) {
        return scan_brace_rest(interpolation, lexer);
    }
    return valid_symbols[INTERPOLATION_STRING_CONTENT] && scan_interpolation_text(scanner, lexer);
}

static bool scan_interpolation_start(Scanner *scanner, TSLexer *lexer) {
    bool verbatim = lexer->lookahead == '@';
    if (verbatim) advance(lexer);
    Interpolation interpolation = {.dollar_count = consume_run(lexer, '$'), .string_type = REGULAR};
    if (!interpolation.dollar_count) return false;
    if (lexer->lookahead == '@') {
        advance(lexer);
        verbatim = true;
    }
    if (lexer->lookahead != '"') return false;
    lexer->mark_end(lexer);
    advance(lexer);
    if (verbatim) {
        interpolation.string_type |= VERBATIM;
    } else if (lexer->lookahead == '"') {
        advance(lexer);
        if (lexer->lookahead == '"') interpolation.string_type = RAW;
    }
    array_push(&scanner->interpolation_stack, interpolation);
    lexer->result_symbol = INTERPOLATION_START;
    return true;
}

static bool scan_opening_quote(Interpolation *interpolation, TSLexer *lexer) {
    if (is_raw(interpolation)) {
        interpolation->quote_count = consume_run(lexer, '"');
    } else if (lexer->lookahead == '"') {
        advance(lexer);
        interpolation->quote_count = 1;
    }
    lexer->mark_end(lexer);
    lexer->result_symbol = INTERPOLATION_QUOTE;
    return interpolation->quote_count > 0;
}

static bool scan_brace_rest(Interpolation *interpolation, TSLexer *lexer) {
    unsigned rest = interpolation->dollar_count - 1;
    for (; rest > 0 && lexer->lookahead == '}'; rest--) advance(lexer);
    lexer->mark_end(lexer);
    lexer->result_symbol = INTERPOLATION_BRACE_REST;
    return rest == 0;
}

// Reads text up to the closing quotes, a hole, an escape sequence, or a line break that ends the string, or, in the
// absence of text, the quotes or the opening braces of the hole.
// code-gauge-allow functionCognitiveComplexity -- Runs of braces and quotes end the text by one shared rule.
static bool scan_interpolation_text(Scanner *scanner, TSLexer *lexer) {
    Interpolation *interpolation = array_back(&scanner->interpolation_stack);
    bool regular = !is_raw(interpolation) && !is_verbatim(interpolation);
    bool has_text = false;
    lexer->result_symbol = INTERPOLATION_STRING_CONTENT;
    while (!at_eof(lexer)) {
        int32_t c = lexer->lookahead;
        if (regular && (c == '\\' || is_line_terminator(c))) break;
        if (c != '"' && c != '{') {
            advance(lexer);
            has_text = true;
            continue;
        }
        lexer->mark_end(lexer);
        if (c == '"' ? consume_quotes(interpolation, lexer) : consume_braces(interpolation, lexer, has_text)) {
            if (has_text) return true;
            lexer->mark_end(lexer);
            if (c == '"') {
                lexer->result_symbol = INTERPOLATION_END_QUOTE;
                array_pop(&scanner->interpolation_stack);
            } else {
                lexer->result_symbol = INTERPOLATION_BRACE;
            }
            return true;
        }
        if (c == '{' && is_raw(interpolation) && lexer->lookahead == '{') return true;
        has_text = true;
    }
    lexer->mark_end(lexer);
    return has_text;
}

// Returns whether the quotes that the lexer is at end the string.
static bool consume_quotes(const Interpolation *interpolation, TSLexer *lexer) {
    if (is_raw(interpolation)) return consume_run(lexer, '"') == interpolation->quote_count;
    advance(lexer);
    if (!is_verbatim(interpolation) || lexer->lookahead != '"') return true;
    advance(lexer);
    return false;
}

// Returns whether the braces that the lexer is at open a hole. In a raw string, only the last braces of a longer run do:
// then this stops at the next brace, having marked the first one as text.
static bool consume_braces(const Interpolation *interpolation, TSLexer *lexer, bool has_text) {
    advance(lexer);
    if (!is_raw(interpolation)) {
        if (lexer->lookahead != '{') return true;
        advance(lexer);
        return false;
    }
    if (!has_text) lexer->mark_end(lexer);
    unsigned count = 1;
    for (; count < interpolation->dollar_count && lexer->lookahead == '{'; count++) advance(lexer);
    return count == interpolation->dollar_count && lexer->lookahead != '{';
}

#endif
