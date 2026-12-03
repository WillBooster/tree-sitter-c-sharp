#ifndef TREE_SITTER_C_SHARP_PREPROC_INACTIVE_H_
#define TREE_SITTER_C_SHARP_PREPROC_INACTIVE_H_

// Reads a directive name after `#` into `name` (truncated to `max` characters).
static size_t read_directive_name(TSLexer *lexer, char *name, size_t max) {
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    size_t length = 0;
    while (lexer->lookahead >= 'a' && lexer->lookahead <= 'z') {
        if (length < max) name[length] = (char)lexer->lookahead;
        length++;
        advance(lexer);
    }
    return length;
}

static void advance_to_line_end(TSLexer *lexer) {
    while (!at_eof(lexer) && !is_line_terminator(lexer->lookahead)) advance(lexer);
}

typedef struct {
    unsigned depth;
    bool valid;
} Condition;

static bool evaluate_or(TSLexer *lexer, Condition *condition);

static bool evaluate_primary(TSLexer *lexer, Condition *condition) {
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    // Bounds the recursion of a condition that nests deeply.
    if (lexer->lookahead == '!' || lexer->lookahead == '(') {
        if (++condition->depth > 32) {
            condition->valid = false;
            return true;
        }
    }
    if (lexer->lookahead == '!') {
        advance(lexer);
        bool value = !evaluate_primary(lexer, condition);
        condition->depth--;
        return value;
    }
    if (lexer->lookahead == '(') {
        advance(lexer);
        bool value = evaluate_or(lexer, condition);
        condition->depth--;
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead == ')') advance(lexer);
        else condition->valid = false;
        return value;
    }
    if (!is_id_start(lexer->lookahead)) {
        condition->valid = false;
        return true;
    }
    char word[6];
    size_t length = consume_identifier_into(lexer, word, sizeof word);
    return !buf_equals(word, length, "false");
}

static bool evaluate_equality(TSLexer *lexer, Condition *condition) {
    bool value = evaluate_primary(lexer, condition);
    for (;;) {
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        bool equal = lexer->lookahead == '=';
        if (!equal && lexer->lookahead != '!') return value;
        advance(lexer);
        if (lexer->lookahead != '=') {
            condition->valid = false;
            return value;
        }
        advance(lexer);
        value = (value == evaluate_primary(lexer, condition)) == equal;
    }
}

static bool evaluate_and(TSLexer *lexer, Condition *condition) {
    bool value = evaluate_equality(lexer, condition);
    for (;;) {
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead != '&') return value;
        advance(lexer);
        if (lexer->lookahead == '&') advance(lexer);
        else condition->valid = false;
        value = evaluate_equality(lexer, condition) && value;
    }
}

static bool evaluate_or(TSLexer *lexer, Condition *condition) {
    bool value = evaluate_and(lexer, condition);
    for (;;) {
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead != '|') return value;
        advance(lexer);
        if (lexer->lookahead == '|') advance(lexer);
        else condition->valid = false;
        value = evaluate_and(lexer, condition) || value;
    }
}

// Evaluates the condition of `#if` or `#elif` as if every symbol were defined. A malformed condition counts as true, so
// that its branch stays source code.
static bool evaluate_condition(TSLexer *lexer) {
    Condition condition = {.depth = 0, .valid = true};
    bool value = evaluate_or(lexer, &condition);
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    if (!at_eof(lexer) && !is_line_terminator(lexer->lookahead) && lexer->lookahead != '/') return true;
    return value || !condition.valid;
}

// Consumes source lines up to and including the line of the `#endif` that closes the current conditional section or,
// with `stop_at_alternative`, of its next `#else` or `#elif` with a true condition, which starts a kept branch.
// code-gauge-allow functionCognitiveComplexity -- Nesting depth and the directive kinds that end a section share one line scan.
static void skip_inactive_lines(TSLexer *lexer, bool stop_at_alternative) {
    unsigned depth = 0;
    for (;;) {
        advance_to_line_end(lexer);
        lexer->mark_end(lexer);
        if (at_eof(lexer)) return;
        advance(lexer);
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        if (lexer->lookahead != '#') continue;
        advance(lexer);
        char name[5];
        size_t length = read_directive_name(lexer, name, sizeof name);
        if (buf_equals(name, length, "if")) {
            depth++;
        } else if (buf_equals(name, length, "endif")) {
            if (depth == 0) break;
            depth--;
        } else if (depth == 0 && stop_at_alternative &&
                   (buf_equals(name, length, "else") || (buf_equals(name, length, "elif") && evaluate_condition(lexer)))) {
            break;
        }
    }
    advance_to_line_end(lexer);
    lexer->mark_end(lexer);
}

// The lexer is after `#`. Matches the source that is not kept, as one token: from an `#if` whose condition is false
// through the directive line of the next kept branch (an `#elif` whose condition is true, or `#else`) or the closing
// `#endif`, and from an `#elif` or `#else` that follows a kept branch through the closing `#endif`.
static bool scan_preproc_inactive(TSLexer *lexer) {
    char name[5];
    size_t length = read_directive_name(lexer, name, sizeof name);
    bool stop_at_alternative = buf_equals(name, length, "if");
    if (stop_at_alternative) {
        if (evaluate_condition(lexer)) return false;
    } else if (!buf_equals(name, length, "elif") && !buf_equals(name, length, "else")) {
        return false;
    }
    skip_inactive_lines(lexer, stop_at_alternative);
    lexer->result_symbol = PREPROC_INACTIVE;
    return true;
}

#endif
