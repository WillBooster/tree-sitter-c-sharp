#ifndef TREE_SITTER_C_SHARP_QUESTION_ASSIGNMENTS_H_
#define TREE_SITTER_C_SHARP_QUESTION_ASSIGNMENTS_H_

static bool question_completed_arm_rank(TSLexer *, QuestionWalk *, QuestionCheckpoint, int32_t, bool);
static bool question_comma_rank(TSLexer *);
static bool question_ternary_operand(TSLexer *, QuestionInput *, int32_t);
static bool question_expression_continues(int32_t);

static void question_end_cast(QuestionWalk *walk) {
    if (walk->assignment.cast_type) walk->type_operand = false;
    walk->assignment.cast_type = false;
}

static void question_walk_coalescing(TSLexer *lexer, QuestionWalk *walk) {
    if (!walk->depth) {
        walk->is_name_pending = false;
        walk->as_operand = false;
        question_end_cast(walk);
        walk->allocation_type = false;
        walk->allocation_rank = false;
    }
    if (walk->is_as_phase) walk->is_eligible = false;
    if (!walk->depth && walk->binding && !walk->cache_colon) walk->root_binary = true;
    advance(lexer);
    if (lexer->lookahead == '=') {
        question_walk_assignment_context(walk, false);
        advance(lexer);
    }
}

// code-gauge-allow functionCognitiveComplexity -- The equals token also starts a comparison or a lambda arrow.
static QuestionWalkStep question_walk_assignment(TSLexer *lexer, QuestionWalk *walk) {
    advance(lexer);
    if (lexer->lookahead == '=' && walk->ordinary_name_candidate && walk->recording && !walk->depth && !walk->nullable_only) {
        walk->known_ternary = true;
        walk->known_nullable = false;
    }
    walk->ordinary_name_candidate = false;
    if (!walk->depth && walk->binding && !walk->cache_colon && lexer->lookahead == '=') walk->root_binary = true;
    if (lexer->lookahead == '>') {
        walk->suffix.regular = false;
        bool own_argument = !walk->depth && !walk->argument_ended && walk->recording;
        if (own_argument) walk->lambda_boundary = true;
        if (walk->recording) {
            array_push(&walk->events, 'l');
        }
        if (own_argument) {
            if (walk->context_known && !walk->interpolation_depth && walk->following.token == '(')
                walk->known_nullable = true;
            walk->cache_shaped = false;
            walk->role_active = false;
            walk->role_known = false;
            walk->is_eligible = false;
        }
        advance(lexer);
        return QUESTION_WALK_CONTINUE;
    }
    bool comparison = lexer->lookahead == '=';
    if (comparison) advance(lexer);
    question_walk_assignment_context(walk, comparison);
    if (!walk->role_active || !walk->binding || walk->depth != 1) return QUESTION_WALK_CONTINUE;
    int32_t next = question_skip_separators(lexer);
    return question_closing_group(next) || next == ',' || next == ';' ? QUESTION_WALK_UNKNOWN : QUESTION_WALK_CONTINUE;
}

static bool question_walk_comparison(TSLexer *lexer, QuestionWalk *walk) {
    QuestionCheckpoint start = question_input_checkpoint(walk->input);
    int32_t first = lexer->lookahead;
    advance(lexer);
    bool shift = (first == '<' || first == '>') && lexer->lookahead == first;
    if (shift) {
        advance(lexer);
        if (first == '>' && lexer->lookahead == '>') advance(lexer);
    }
    if (lexer->lookahead != '=') {
        question_input_restore(walk->input, start);
        return false;
    }
    question_input_restore(walk->input, (QuestionCheckpoint){walk->input->cursor, start.capturing});
    advance(lexer);
    if (!walk->depth && walk->binding && !walk->cache_colon) walk->root_binary = true;
    question_walk_assignment_context(walk, !shift);
    return true;
}

static void question_walk_assignment_context(QuestionWalk *walk, bool comparison) {
    if (!comparison) walk->suffix.regular = false;
    walk->access_chain_value = false;
    if (walk->depth) return;
    walk->as_operand = false;
    walk->is_name_pending = false;
    if (!comparison) {
        if (!walk->assignment.arm_complete) {
            walk->assignment.nested_receivers += walk->assignment.bracket_questions > 0;
            walk->assignment.bracket_questions = 0;
            walk->assignment.nested_access |= walk->assignment.rhs_access;
            if (walk->assignment.nested_access) walk->cache_shaped = false;
        }
        walk->assignment.possible = true;
    }
    else if (walk->recording) walk->definite_ternary = walk->ordinary;
}

static bool question_walk_proves_binding_ternary(const QuestionWalk *walk) {
    if (!walk->binding || walk->nullable_only || !walk->context_known) return false;
    if (walk->assignment.possible || walk->lambda_boundary || walk->case_colon_possible || walk->case_boundary) return false;
    return walk->proved_ternary && !walk->mandatory && !walk->optional;
}

static bool question_assignment_postfix_role(QuestionWalk *walk, unsigned *role) {
    const QuestionAssignment *assignment = &walk->assignment;
    if (!assignment->postfix || walk->known_ternary || walk->known_nullable ||
        walk->root_colons <= assignment->consumed_colons) return false;
    uint64_t remaining = walk->root_colons - assignment->consumed_colons;
    bool extra_colon = remaining > (uint64_t)walk->reserved + walk->case_boundary;
    bool target_consequence = extra_colon && (assignment->target_bracket || assignment->target_member);
    if (!assignment->nested_access && !target_consequence) {
        *role = remaining <= walk->reserved ? 1 : 0;
        return true;
    }
    bool nested_consequence = extra_colon && !assignment->target_bracket &&
        !assignment->rhs_member_after_bracket && assignment->nested_receivers <= 1;
    if (assignment->nested_access && !nested_consequence) return false;
    walk->known_ternary = true;
    *role = 2;
    return true;
}

static bool question_nullable_operator(TSLexer *lexer, QuestionInput *input) {
    if (lexer->lookahead == ':' || lexer->lookahead == '?' || lexer->lookahead == '|' || lexer->lookahead == '<' || lexer->lookahead == '>') return true;
    if (lexer->lookahead == '&' || lexer->lookahead == '!') {
        QuestionCheckpoint start = question_input_checkpoint(input);
        int32_t first = lexer->lookahead;
        advance(lexer);
        bool binary = lexer->lookahead == (first == '!' ? '=' : first);
        question_input_restore(input, start);
        return binary;
    }
    return false;
}

static bool question_assignment_rank(TSLexer *lexer, QuestionWalk *walk) {
    QuestionCheckpoint rank_start = question_input_checkpoint(walk->input);
    bool nullable = true;
    int32_t tail = question_walk_cached_suffix(lexer, walk, &nullable, true);
    if (walk->assignment.cast_type) {
        if (tail < -1) return tail == QUESTION_SUFFIX_SECOND_QUESTION;
        if (nullable || tail == -1 || tail == '*' || tail == '=' || question_operator(tail) ||
            question_nullable_operator(lexer, walk->input)) return true;
    } else if (walk->assignment.arm_complete) {
        return question_completed_arm_rank(lexer, walk, rank_start, tail, nullable);
    } else {
        if (tail < -1) return false;
        if (nullable && (tail == '=' || question_nullable_operator(lexer, walk->input))) return true;
    }
    return question_rank_tail_proof(lexer, walk, &walk->assignment_suffix, nullable, false);
}

// Mirrors Roslyn after `is T?[`: a comma-led rank or a second nullable marker makes an array type, while `[]` starts a
// conditional consequence when the expression read from it continues (Roslyn then expects the conditional's colon).
static bool question_completed_arm_rank(TSLexer *lexer, QuestionWalk *walk, QuestionCheckpoint rank_start, int32_t tail, bool nullable) {
    QuestionCheckpoint tail_start = question_input_checkpoint(walk->input);
    question_input_restore(walk->input, rank_start);
    if (question_comma_rank(lexer) || tail == QUESTION_SUFFIX_SECOND_QUESTION) return true;
    if (tail < -1) return false;
    question_input_restore(walk->input, tail_start);
    bool member_access = nullable && tail == '.';
    if (nullable && !member_access)
        return !question_ternary_operand(lexer, walk->input, tail) ||
            ((is_id_start(tail) || tail == '@' || tail == '\\') && question_rank_tail_proof(lexer, walk, &walk->assignment_suffix, nullable, false));
    if (is_id_start(tail) ? question_type_keyword_follower(lexer, walk->input) : question_expression_continues(tail)) return false;
    return question_rank_tail_proof(lexer, walk, &walk->assignment_suffix, nullable, false);
}

static bool question_comma_rank(TSLexer *lexer) {
    for (int32_t c = question_skip_separators(lexer); c == '[' || c == '?'; c = question_skip_separators(lexer)) {
        advance(lexer);
        if (c == '?') continue;
        int32_t first = question_skip_separators(lexer);
        if (first == ',') return true;
        if (first != ']') return false;
        advance(lexer);
    }
    return false;
}

static bool question_ternary_operand(TSLexer *lexer, QuestionInput *input, int32_t first) {
    if (is_id_start(first)) return !question_type_keyword_follower(lexer, input);
    QuestionCheckpoint start = question_input_checkpoint(input);
    bool operand = question_expression_start(lexer, first);
    if (operand && first > 0 && first < 128 && strchr("!&+-*^", first)) {
        advance(lexer);
        operand = lexer->lookahead != '=' && (first != '&' || lexer->lookahead != '&');
    }
    question_input_restore(input, start);
    return operand;
}

static bool question_expression_continues(int32_t c) {
    return c == ':' || c == '.' || c == '?' || c == '=' || c == '<' || c == '>' || c == '*' || question_operator(c);
}

static bool question_assignment_nullable(TSLexer *lexer, QuestionWalk *walk, QuestionFollowing following) {
    if (!walk->type_operand) return false;
    if (following.token == '/' || following.token == '%') return true;
    QuestionCheckpoint start = question_input_checkpoint(walk->input);
    question_skip_separators(lexer);
    bool nullable;
    if (following.token == '[') nullable = question_assignment_rank(lexer, walk);
    else nullable = lexer->lookahead == '=' || question_nullable_operator(lexer, walk->input) ||
        question_type_keyword_follower(lexer, walk->input) || question_walk_proven_pattern_tail(lexer, walk, true);
    question_input_restore(walk->input, start);
    return nullable;
}

static void question_assignment_question(QuestionAssignment *assignment, QuestionFollowing following) {
    bool bracket = following.token == '[';
    if (assignment->arm_complete) {
        if (bracket) assignment->bracket_questions++;
        else if (!following.member) assignment->ternaries++;
        return;
    }
    if (!assignment->possible) {
        if (!bracket && !following.member) assignment->ternaries++;
        assignment->rhs_access |= assignment->target_bracket && (following.member || bracket);
        assignment->target_bracket |= bracket;
        assignment->target_member |= following.member;
        return;
    }
    assignment->rhs_access |= following.member || bracket;
    if (following.member) {
        assignment->rhs_member_after_bracket |= assignment->bracket_questions > 0 || assignment->nested_receivers > 0;
        return;
    }
    if (bracket) assignment->bracket_questions++;
    else assignment->ternaries++;
}

static void question_assignment_colon(QuestionAssignment *assignment) {
    if (assignment->ternaries || assignment->bracket_questions) assignment->consumed_colons++;
    if (assignment->ternaries) assignment->ternaries--;
    else if (assignment->bracket_questions) assignment->bracket_questions--;
    else assignment->arm_complete = true;
}

#endif
