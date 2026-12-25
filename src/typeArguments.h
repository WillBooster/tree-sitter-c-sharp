#ifndef TREE_SITTER_C_SHARP_TYPE_ARGUMENTS_H_
#define TREE_SITTER_C_SHARP_TYPE_ARGUMENTS_H_

static bool type_arguments_follow(TSLexer *lexer, bool *definite);
static enum TokenType type_arguments_end(TSLexer *lexer, bool pattern);
static bool follows_complete_type(int32_t c, bool identifier, unsigned parentheses);
static bool continues_type(TSLexer *lexer, int32_t c, bool in_convention);
static bool skip_type_parameter_attributes(TSLexer *lexer);
static bool scan_type_word(TSLexer *lexer, bool *in_convention, bool *definite, bool outer);

// code-gauge-allow functionCognitiveComplexity -- The cases of one token exclude each other.
static bool scan_less_than(TSLexer *lexer, const bool *valid_symbols) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead == '<') {
        advance(lexer);
        return lexer->lookahead == '=' && finish_operator(lexer, valid_symbols, ASSIGNMENT_OPERATOR);
    }
    if (lexer->lookahead == '=' || (!valid_symbols[TYPE_LIST_OPEN] && !valid_symbols[LESS_THAN])) return false;
    // In a type context the closing angle can precede an operator. Speculating on a comparison
    // at the comma in `o is A<T,U> x` would also reduce every enclosing conditional.
    lexer->result_symbol = TYPE_LIST_OPEN;
    if (!valid_symbols[LESS_THAN]) return true;
    bool definite = false;
    bool pattern = valid_symbols[PATTERN_TYPE_END];
    // No operand of a comparison starts with an attribute.
    if (valid_symbols[TYPE_LIST_OPEN] && lexer->lookahead == '[') return true;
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

// code-gauge-allow functionCognitiveComplexity -- Bracket depths and identifier adjacency share one bounded forward scan.
// code-gauge-allow functionNcss -- Bracket depths and identifier adjacency share one bounded forward scan.
static bool type_arguments_follow(TSLexer *lexer, bool *definite) {
    unsigned angles = 1;
    unsigned parentheses = 0;
    bool after_type = false;
    bool in_convention = false;
    for (unsigned budget = 128; budget > 0; budget--) {
        if (skip_trivia_and_directives(lexer) || at_eof(lexer)) return false;
        int32_t c = lexer->lookahead;
        bool identifier = is_id_start(c) || c == '@' || c == '\\';
        if (after_type && follows_complete_type(c, identifier, parentheses)) return false;
        if (identifier) {
            after_type = scan_type_word(lexer, &in_convention, definite, angles == 1);
            continue;
        }
        if (c == '[' && !after_type && !in_convention) {
            if (!skip_type_parameter_attributes(lexer)) return false;
            continue;
        }
        after_type = is_ascii_in(c, "?]>");
        advance(lexer);
        switch (c) {
            case '>':
                if (--angles == 0) return parentheses == 0;
                break;
            case '<':
                in_convention = false;
                angles++;
                break;
            case '(':
                parentheses++;
                break;
            case ')':
                if (parentheses-- == 0) return false;
                break;
            default:
                if (!continues_type(lexer, c, in_convention)) return false;
                *definite |= angles == 1 && is_ascii_in(c, "[?");
        }
    }
    // No comparison goes on for so long with nothing but tokens of type arguments.
    return true;
}

// Whether the consumed `c` is part of a type, consuming the rest of its token.
static bool continues_type(TSLexer *lexer, int32_t c, bool in_convention) {
    if (c == '[') return in_convention || starts_rank(lexer);
    if (c != ':') return is_ascii_in(c, ".,*]?");
    if (lexer->lookahead != ':') return false;
    advance(lexer);
    return true;
}

static bool skip_type_parameter_attributes(TSLexer *lexer) {
    unsigned depth = 0;
    for (unsigned budget = 2048; budget > 0 && !at_eof(lexer); budget--) {
        int32_t c = advance_skipping_literal(lexer);
        if (c == '[') depth++;
        if (c == ']' && --depth == 0) return true;
    }
    return false;
}

static bool scan_type_word(TSLexer *lexer, bool *in_convention, bool *definite, bool outer) {
    Word word;
    size_t length = consume_identifier_into(lexer, word, sizeof word);
    if (!length) advance(lexer);
    bool unescaped = length && lexer->lookahead != '\\';
    advance_identifier(lexer);
    if (!unescaped) return true;
    static const Word modifiers[] = {"ref", "out", "in"};
    if (buf_equals(word, length, "delegate")) *in_convention = true;
    if (outer && is_predefined_type(word, length)) {
        *definite |= !skip_trivia_and_directives(lexer) && lexer->lookahead != '.';
    }
    return !is_word(word, length, modifiers, sizeof modifiers / sizeof *modifiers);
}

// Whether a token cannot follow a complete type (a name, `?`, `]`, or `>`) in type arguments: only a tuple element name
// follows one without a separator, and a tuple type never does, so `(` after one is a call.
static bool follows_complete_type(int32_t c, bool identifier, unsigned parentheses) {
    return (identifier && parentheses == 0) || c == '(';
}

// C# §6.2.5 gives these followers priority over a possible comparison.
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

#endif
