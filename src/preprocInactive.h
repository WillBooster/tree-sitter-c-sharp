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

// Each bit represents an assignment of the first six symbols. Additional names
// may take either value at every occurrence, so only an empty yes proves false.
typedef struct {
    uint64_t yes, no;
} Possibilities;

typedef struct {
    Possibilities left;
    char op;
} PendingCondition;

typedef struct {
    Array(PendingCondition) stack;
    Array(int32_t) spelling;
    uint32_t ends[6];
    unsigned count;
} Condition;

static bool read_false_condition(TSLexer *, Condition *);
static bool read_condition_operand(TSLexer *, Condition *, Possibilities *);
static char read_condition_operator(TSLexer *);
static Possibilities read_condition_symbol(TSLexer *, Condition *);
static int condition_precedence(char);
static Possibilities reduce_condition(PendingCondition, Possibilities);

static bool condition_is_false(TSLexer *lexer) {
    Condition condition = {0};
    bool result = read_false_condition(lexer, &condition);
    array_delete(&condition.stack);
    array_delete(&condition.spelling);
    return result;
}

// code-gauge-allow functionCognitiveComplexity -- Operand position, reductions and closing parentheses share one operator stack.
static bool read_false_condition(TSLexer *lexer, Condition *condition) {
    Possibilities value;
    bool operand = true;
    for (;;) {
        if (operand && !read_condition_operand(lexer, condition, &value)) return false;
        char op = read_condition_operator(lexer);
        int precedence = condition_precedence(op);
        while (condition->stack.size && condition_precedence(array_back(&condition->stack)->op) >= precedence) {
            value = reduce_condition(array_pop(&condition->stack), value);
        }
        if (!op) return !condition->stack.size && !value.yes;
        operand = op != ')';
        if (operand) {
            if (!precedence) return false;
            array_push(&condition->stack, ((PendingCondition){value, op}));
        } else {
            if (!condition->stack.size) return false;
            (void)array_pop(&condition->stack);
        }
    }
}

static bool read_condition_operand(TSLexer *lexer, Condition *condition, Possibilities *value) {
    for (;;) {
        while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
        int32_t c = lexer->lookahead;
        if (c != '!' && c != '(') break;
        array_push(&condition->stack, ((PendingCondition){.op = (char)c}));
        advance(lexer);
    }
    if (!is_id_start(lexer->lookahead)) return false;
    *value = read_condition_symbol(lexer, condition);
    return true;
}

static char read_condition_operator(TSLexer *lexer) {
    while (is_directive_horizontal(lexer->lookahead)) advance(lexer);
    int32_t c = lexer->lookahead;
    if (at_eof(lexer) || is_line_terminator(c) || c == '/') return 0;
    advance(lexer);
    if (c == ')') return ')';
    if (c != '&' && c != '|' && c != '=' && c != '!') return '?';
    if (lexer->lookahead != (c == '!' ? '=' : c)) return '?';
    advance(lexer);
    return c == '!' ? '~' : (char)c;
}

static Possibilities read_condition_symbol(TSLexer *lexer, Condition *condition) {
    uint32_t start = condition->spelling.size;
    char keyword[6];
    uint32_t length = 0;
    while (is_id_continue(lexer->lookahead)) {
        if (length < sizeof keyword) keyword[length] = lexer->lookahead <= 127 ? (char)lexer->lookahead : '?';
        array_push(&condition->spelling, lexer->lookahead);
        length++;
        advance(lexer);
    }
    condition->spelling.size = start;
    if (buf_equals(keyword, length, "true")) return (Possibilities){UINT64_MAX, 0};
    if (buf_equals(keyword, length, "false")) return (Possibilities){0, UINT64_MAX};

    const int32_t *names = condition->spelling.contents;
    uint32_t offset = 0;
    unsigned i = 0;
    for (; i < condition->count; i++) {
        uint32_t next = condition->ends[i];
        if (next - offset == length && !memcmp(names + start, names + offset, length * sizeof(*names))) break;
        offset = next;
    }
    if (i == 6) return (Possibilities){UINT64_MAX, UINT64_MAX};
    if (i == condition->count) {
        condition->spelling.size += length;
        condition->ends[condition->count++] = condition->spelling.size;
    }
    uint64_t yes = UINT64_MAX / ((1ull << (1u << i)) + 1);
    return (Possibilities){yes, ~yes};
}

static int condition_precedence(char op) {
    switch (op) {
        case '(': return -1;
        case '|': return 1;
        case '&': return 2;
        case '=': case '~': return 3;
        case '!': return 4;
        default: return 0;
    }
}

static Possibilities reduce_condition(PendingCondition pending, Possibilities b) {
    Possibilities a = pending.left;
    switch (pending.op) {
        case '!': return (Possibilities){b.no, b.yes};
        case '&': return (Possibilities){a.yes & b.yes, a.no | b.no};
        case '|': return (Possibilities){a.yes | b.yes, a.no & b.no};
        default: {
            uint64_t equal = (a.yes & b.yes) | (a.no & b.no);
            uint64_t different = (a.yes & b.no) | (a.no & b.yes);
            return pending.op == '=' ? (Possibilities){equal, different} : (Possibilities){different, equal};
        }
    }
}

// code-gauge-allow functionCognitiveComplexity -- Nesting depth and the directive kinds that end a section share one line scan.
static void skip_inactive_lines(TSLexer *lexer, bool stop_at_alternative) {
    unsigned depth = 0;
    for (;;) {
        advance_to_line_end(lexer);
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
                   (buf_equals(name, length, "else") || (buf_equals(name, length, "elif") && !condition_is_false(lexer)))) {
            break;
        }
    }
    advance_to_line_end(lexer);
}

static bool scan_preproc_inactive(TSLexer *lexer) {
    if (!skip_inactive_section(lexer)) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = PREPROC_INACTIVE;
    return true;
}

static bool skip_inactive_section(TSLexer *lexer) {
    char name[5];
    size_t length = read_directive_name(lexer, name, sizeof name);
    bool stop_at_alternative = buf_equals(name, length, "if");
    if (stop_at_alternative) {
        if (!condition_is_false(lexer)) return false;
    } else if (!buf_equals(name, length, "elif") && !buf_equals(name, length, "else")) {
        return false;
    }
    skip_inactive_lines(lexer, stop_at_alternative);
    return true;
}

#endif
