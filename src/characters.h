#ifndef TREE_SITTER_C_SHARP_CHARACTERS_H_
#define TREE_SITTER_C_SHARP_CHARACTERS_H_

#include "tree_sitter/parser.h"
#include <string.h>

static inline bool buf_equals(const char *buf, size_t n, const char *kw) {
    for (size_t i = 0; i < n; i++) {
        if (!kw[i] || buf[i] != kw[i]) return false;
    }
    return !kw[n];
}

// web-tree-sitter.wasm omits strchr; non-literal sets cannot lower to memchr.
static inline bool is_ascii_in(int32_t c, const char *characters) {
    if ((uint32_t)(c - 1) >= 127) return false;
    for (; *characters; characters++) {
        if (c == (unsigned char)*characters) return true;
    }
    return false;
}

static inline bool at_eof(const TSLexer *lexer) {
    return lexer->lookahead == 0 && lexer->eof(lexer);
}

static inline bool is_line_terminator(int32_t c) {
    return c == '\r' || c == '\n' || c == 0x85 || c == 0x2028 || c == 0x2029;
}

// Use a fixed set: `iswspace` depends on the C library and locale (it rejects NBSP on macOS).
static inline bool is_directive_horizontal(int32_t c) {
    return c == ' ' || c == '\t' || c == '\v' || c == '\f' || c == 0xA0 || c == 0x1680 ||
        (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}

static inline bool is_whitespace(int32_t c) { return is_directive_horizontal(c) || is_line_terminator(c); }

// `identifierCharacter` in grammar.js defines the same characters: every one outside ASCII that is no whitespace, as
// valid code has no others outside comments and literals.
static inline bool is_id_start(int32_t c) {
    if (c < 0x80) return ((uint32_t)c | 0x20u) - (uint32_t)'a' < 26u || c == '_';
    return !is_whitespace(c);
}

static inline bool is_id_continue(int32_t c) {
    return is_id_start(c) || (uint32_t)c - (uint32_t)'0' < 10u;
}

#endif
