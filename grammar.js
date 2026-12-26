/**
 * @file C# grammar for tree-sitter
 * @author Max Brunsfeld <maxbrunsfeld@gmail.com>
 * @author Damien Guard <damieng@gmail.com>
 * @author Amaan Qureshi <amaanq12@gmail.com>
 * @license MIT
 */

// @ts-check

const { alias, choice, field, grammar, optional, prec, repeat, repeat1, reserved, seq, sym, token } =
  /** @type {typeof globalThis & import('@willbooster/web-tree-sitter/dsl').DSL} */ (globalThis);

const PREC = {
  DOT: 18,
  UNARY: 17,
  RANGE: 16,
  SWITCH: 15,
  WITH: 14,
  MULT: 13,
  ADD: 12,
  SHIFT: 11,
  REL: 10,
  EQUAL: 9,
  AND: 8,
  XOR: 7,
  OR: 6,
  LOGICAL_AND: 5,
  LOGICAL_OR: 4,
  COALESCING: 3,
  CONDITIONAL: 2,
};

const directiveHorizontal = String.raw` \t\v\f\u00A0\u1680\u2000-\u200A\u202F\u205F\u3000\uFEFF`;
const directiveLineBreak = String.raw`\r\n\u0085\u2028\u2029`;
const directiveWhitespace = directiveHorizontal + directiveLineBreak;

const OPERATORS = {
  '=>': '_arrow',
  '==': '_equal',
  '!=': '_not_equal',
  '::': '_double_colon',
  '&&': '_logical_and',
  '||': '_logical_or',
  '??': '_coalesce',
  '>=': '_greater_equal',
  '++': '_increment',
  '--': '_decrement',
  '->': '_pointer_arrow',
};

// The predefined types are absent, as they share one token, which cannot be reserved.
const KEYWORDS = [
  'abstract',
  'as',
  'base',
  'break',
  'case',
  'catch',
  'checked',
  'class',
  'const',
  'continue',
  'default',
  'delegate',
  'do',
  'else',
  'enum',
  'event',
  'explicit',
  'extern',
  'false',
  'finally',
  'fixed',
  'for',
  'foreach',
  'goto',
  'if',
  'implicit',
  'in',
  'interface',
  'internal',
  'is',
  'lock',
  'namespace',
  'new',
  'null',
  'operator',
  'out',
  'override',
  'params',
  'private',
  'protected',
  'public',
  'readonly',
  'ref',
  'return',
  'sealed',
  'sizeof',
  'stackalloc',
  'static',
  'struct',
  'switch',
  'this',
  'throw',
  'true',
  'try',
  'typeof',
  'unchecked',
  'unsafe',
  'using',
  'virtual',
  'volatile',
  'while',
];

// Words that can follow an expression or a pattern.
const CLAUSE_WORDS = [
  'ascending',
  'by',
  'descending',
  'equals',
  'group',
  'into',
  'join',
  'let',
  'on',
  'orderby',
  'select',
  'when',
  'where',
];

// Outside literals and comments, valid code has no characters outside ASCII but those of identifiers and whitespace.
const identifierCharacter = new RegExp(`[a-zA-Z_]|[^\\x00-\\x7F${directiveWhitespace}]`);
const unicodeEscape = /\\u[0-9A-Fa-f]{4}|\\U[0-9A-Fa-f]{8}/;

const decimalDigitSequence = /([0-9][0-9_]*[0-9]|[0-9])/;

const stringEncoding = /(u|U)8/;

// Tokens by which the scanner tells what it may read, or that it returns where another token could start instead.
const contextTokens = [
  '_conditional_access_question',
  '_pattern_type_end',
  'interpolation_quote',
  '_interpolation_end_quote',
  'interpolation_brace',
  // The closing braces of a raw string's hole after the first one, which the grammar reads.
  '_interpolation_brace_rest',
  '_interpolation_content',
  '_directive_newline',
  '_end_of_input',
  'preproc_arg',
  '_file_directive_sdk',
  '_file_directive_package',
  '_file_directive_property',
  '_file_directive_project',
  '_file_directive_ref',
  '_file_directive_include',
  '_file_directive_exclude',
  'file_directive_kind',
  '_file_directive_literal_context',
  '_file_directive_newline',
  '_pragma_boundary',
  '_pragma_text',
  'preproc_inactive',
  'comment',
];

// Tokens that the scanner chooses from the following text alone, so that states that differ only in accepting one of them
// can be merged.
const textTokens = [
  'interpolation_start',
  'raw_string_literal',
  // The `(` of a parameter list that ends with `) =>` and has a parameter with a modifier but no type (C# 14).
  '_lambda_paren_open',
  '_nullable_question',
  '_ternary_question',
  '_type_list_open',
  '_as_type_end',
  '_less_than',
  '_type_list_or_less_than',
  '_nullable_or_ternary_question',
  '_await_identifier',
  '_combinator_designation',
  '_arrow',
  '_equal',
  '_not_equal',
  '_double_colon',
  '_logical_and',
  '_logical_or',
  '_coalesce',
  '_greater_equal',
  '_increment',
  '_decrement',
  '_pointer_arrow',
  'assignment_operator',
  '_contextual_modifier',
  '_from_keyword',
  '_global_keyword',
  '_nameof_keyword',
  '_union_keyword',
  '_yield_keyword',
  '_scoped_keyword',
  '_var_keyword',
  '_with_keyword',
  '_record_keyword',
  '_creation_nullable_question',
];

// oxlint-disable-next-line unicorn/prefer-module -- This package is CommonJS, so tree-sitter loads grammar.js as CommonJS.
module.exports = grammar({
  name: 'c_sharp',

  conflicts: ($) => [
    [$.modifier, $.unsafe_expression],
    [$._name, $._primary_expression],
    [$.using_directive, $.modifier],
    [$._deconstruction, $.type],
    [$._simple_name, $.generic_name],
    [$.enum_header],
    [$._array_base_type, $.array_creation_expression],
    [$.type, $.array_creation_expression],
    [$.array_creation_expression, $._creation_array_type],
    [$.modifier, $.anonymous_method_expression],
    [$._array_base_type, $.stackalloc_expression],
    [$._simple_name, $._generic_type_name],
    [$.using_directive],
    [$.attribute, $.type],
    [$.attribute_target_specifier, $._simple_name],
    [$.parameter, $._primary_expression],
    [$.parameter, $._simple_name],
    [$.nullable_type, $.array_creation_expression],
    [$.tuple_element, $.declaration_expression],
    [$._constructor_declaration_initializer, $._simple_name],
    [$.using_variable_declarator, $.tuple_element],
    [$.parameter, $.tuple_element, $.declaration_expression],
    [$.argument, $.expression_element],
    [$._as_type, $._as_nullable],
    [$.nullable_type, $.type_pattern],
    [$._simple_name, $._qualified_generic_name],
    [$._simple_name, $._alias_qualified_generic_name],
    [$.parameter, $.declaration_expression],
    [$.implicit_type, $.var_pattern],
    [$.type, $.recursive_pattern],
    [$.constant_pattern, $._shift_expression],
    [$.type, $.type_pattern],
    [$.type, $.declaration_pattern],
    [$.pattern, $._nonconstant_pattern],
    [$._simple_name, $.subpattern],
    [$.modifier, $._lambda_expression_init, $.anonymous_method_expression],
    [$._simple_name, $.labeled_statement],
    [$.parameter, $.tuple_element],
    [$.parameter, $.tuple_pattern],
    [$.event_declaration, $.variable_declarator],
    [$.explicit_interface_specifier, $.qualified_name],
    [$.list_pattern, $.collection_expression],
    [$.attribute, $.type_pattern],
    [$.attribute, $.type, $.recursive_pattern],
    [$.tuple_pattern, $._simple_name],
    [$.type_parameter, $._simple_name],
    [$.binary_expression, $._bitwise_constant_expression],
    [$._named_subpattern, $.subpattern],
  ],

  externals: () => [...contextTokens, ...textTokens].map((name) => sym(name)),

  mergeableExternals: () => textTokens.map((name) => sym(name)),

  extras: ($) => [
    new RegExp(`[${directiveWhitespace}]+`),
    $.comment,
    $.preproc_region,
    $.preproc_endregion,
    $.preproc_line,
    $.preproc_pragma,
    $.preproc_nullable,
    $.preproc_error,
    $.preproc_warning,
    $.preproc_define,
    $.preproc_undef,
    $.preproc_if,
    $.preproc_endif,
    sym('preproc_inactive'),
    $.file_directive,
  ],

  inline: ($) => [
    $._namespace_member_declaration,
    $._unmodified_type,
    $._non_array_type,
    $._named_or_tuple_type,
    $._nullable_base_type,
    $._parameter_type_with_modifiers,
    $._top_level_item_no_statement,
  ],

  precedences: ($) => [
    [$._anonymous_object_member_declarator, $._simple_name],
    [$.block, $.initializer_expression],
  ],

  supertypes: ($) => [$.declaration, $.expression, $.literal, $.statement, $.type, $.type_declaration, $.pattern],

  word: ($) => $._identifier_token,

  // `(x) is > 0` would otherwise also read as a cast of a variable named `is` compared with 0.
  reserved: {
    global: () => KEYWORDS,
    // `x is (-1) and > 0` combines patterns instead of deconstructing into a variable named `and`.
    designation: () => [...KEYWORDS, 'and', 'or'],
  },

  rules: {
    compilation_unit: ($) => seq(optional($.shebang_directive), repeat($._top_level_item)),

    _top_level_item: ($) => prec(2, choice($._top_level_item_no_statement, $.global_statement)),

    _top_level_item_no_statement: ($) =>
      choice(
        $.extern_alias_directive,
        $.using_directive,
        $.global_attribute,
        $._namespace_member_declaration,
        $.file_scoped_namespace_declaration
      ),

    global_statement: ($) => prec(1, $.statement),

    extern_alias_directive: ($) => seq('extern', 'alias', field('name', $.identifier), ';'),

    using_directive: ($) =>
      seq(
        optional(contextual('global')),
        'using',
        choice(
          seq(optional('unsafe'), field('name', $.identifier), '=', $.type),
          seq(repeat(choice('static', 'unsafe')), $._name)
        ),
        ';'
      ),

    global_attribute: ($) => seq('[', choice('assembly', 'module'), ':', commaSep1($.attribute), optional(','), ']'),

    attribute: ($) => seq(field('name', $._name), optional($.attribute_argument_list)),

    attribute_argument_list: ($) => prec(-1, seq('(', commaSep($.attribute_argument), ')')),

    attribute_argument: ($) =>
      prec(-1, seq(optional(prec(1, seq(field('name', $.identifier), choice(':', '=')))), $.expression)),

    attribute_list: ($) => seq('[', optional($.attribute_target_specifier), commaSep1($.attribute), optional(','), ']'),

    attribute_target_specifier: ($) => seq(choice($.identifier, 'event', 'return'), ':'),

    _namespace_member_declaration: ($) => choice($.namespace_declaration, $.type_declaration),

    namespace_declaration: ($) =>
      prec.right(
        seq(
          'namespace',
          field('name', $._name),
          field('body', alias($._namespace_body, $.declaration_list)),
          optional(';')
        )
      ),

    _namespace_body: ($) => seq('{', repeat(choice($.extern_alias_directive, $.declaration)), '}'),

    file_scoped_namespace_declaration: ($) =>
      prec.right(seq('namespace', field('name', $._name), ';', repeat($._top_level_item_no_statement))),

    type_declaration: ($) =>
      choice(
        $.class_declaration,
        $.struct_declaration,
        $.enum_declaration,
        $.interface_declaration,
        $.delegate_declaration,
        $.record_declaration,
        $.union_declaration
      ),

    _type_constraints: ($) => repeat1($.type_parameter_constraints_clause),
    _type_header: ($) =>
      seq(
        field('name', $.identifier),
        repeat(choice($.type_parameter_list, $.parameter_list)),
        repeat($.base_list),
        optional($._type_constraints)
      ),

    class_declaration: ($) => seq($._class_declaration_initializer, $._declaration_list_body),

    _class_declaration_initializer: ($) => seq(repeat($.attribute_list), repeat($.modifier), 'class', $._type_header),

    struct_declaration: ($) => seq($._struct_declaration_initializer, $._declaration_list_body),

    _struct_declaration_initializer: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        optional(seq('ref', optional(alias(sym('_contextual_modifier'), $.modifier)))),
        'struct',
        $._type_header
      ),

    enum_declaration: ($) =>
      prec.right(
        seq(
          $._enum_declaration_initializer,
          choice(seq(repeat(':'), field('body', $.enum_member_declaration_list), optional(';')), ';')
        )
      ),

    _enum_declaration_initializer: ($) => seq(repeat($.attribute_list), repeat($.modifier), 'enum', $.enum_header),

    enum_header: ($) => {
      const path = seq($.identifier, repeat(seq(choice('.', operator('::')), $.identifier)));
      const types = choice(path, $.predefined_type);
      return seq($.identifier, repeat(choice(seq(repeat1(':'), types), $.predefined_type)));
    },

    enum_member_declaration_list: ($) => seq('{', commaSep($.enum_member_declaration), optional(','), '}'),

    enum_member_declaration: ($) =>
      seq(repeat($.attribute_list), field('name', $.identifier), optional(seq('=', field('value', $.expression)))),

    interface_declaration: ($) => seq($._interface_declaration_initializer, $._declaration_list_body),

    _interface_declaration_initializer: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        'interface',
        field('name', $.identifier),
        field('type_parameters', optional($.type_parameter_list)),
        optional($.base_list),
        optional($._type_constraints)
      ),

    delegate_declaration: ($) => seq($._delegate_declaration_initializer, optional($._type_constraints), ';'),

    _delegate_declaration_initializer: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        'delegate',
        field('type', $.type),
        field('name', $.identifier),
        field('type_parameters', optional($.type_parameter_list)),
        field('parameters', $.parameter_list)
      ),

    record_declaration: ($) => seq($._record_declaration_initializer, $._declaration_list_body),

    _record_declaration_initializer: ($) => seq(repeat($.attribute_list), repeat($.modifier), $._record_header),

    // `record` is a contextual keyword, which the scanner reads as one only before a record declaration's name.
    _record_header: ($) =>
      seq(
        sym('_record_keyword'),
        optional(choice('class', 'struct')),
        field('name', $.identifier),
        repeat(choice($.type_parameter_list, $.parameter_list)),
        optional(alias($.record_base, $.base_list)),
        optional($._type_constraints)
      ),

    record_base: ($) =>
      choice(
        seq(':', commaSep1($._name)),
        seq(':', $.primary_constructor_base_type, optional(seq(',', commaSep1($._name))))
      ),

    union_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        contextual('union'),
        field('name', $.identifier),
        optional(field('type_parameters', $.type_parameter_list)),
        field('cases', $.union_case_list),
        optional($.base_list),
        optional($._type_constraints),
        $._declaration_list_body
      ),

    union_case_list: ($) => seq('(', commaSep1($.type), ')'),

    _declaration_list_body: ($) => prec.right(choice(seq(field('body', $.declaration_list), optional(';')), ';')),

    primary_constructor_base_type: ($) => seq(field('type', $._name), $.argument_list),

    modifier: () =>
      choice(
        'unsafe',
        prec.right(
          choice(
            sym('_contextual_modifier'),
            'abstract',
            'const',
            'extern',
            'fixed',
            'internal',
            'new',
            'override',
            'private',
            'protected',
            'public',
            'readonly',
            // 'ref',     // `ref` as a modifier can only be used on struct declarations. Other than that it's a ref type or a ref parameter in a declaration.
            // 'scoped',  // `scoped` is either part of a scoped type or a scoped parameter. Both of which are handled outside of `modifier`.
            'sealed',
            'static',
            'virtual',
            'volatile'
          )
        )
      ),

    type_parameter_list: ($) => seq(typeListOpen(), commaSep1($.type_parameter), '>'),

    type_parameter: ($) => seq(repeat($.attribute_list), optional(choice('in', 'out')), field('name', $.identifier)),

    base_list: ($) => seq(':', commaSep1(seq($.type, optional($.argument_list)))),

    type_parameter_constraints_clause: ($) => seq('where', $.identifier, ':', commaSep1($.type_parameter_constraint)),

    type_parameter_constraint: ($) =>
      choice(
        seq('class', optional(alias(sym('_nullable_question'), '?'))),
        'struct',
        'default',
        'notnull',
        'unmanaged',
        seq('allows', 'ref', 'struct'),
        $.constructor_constraint,
        field('type', $.type)
      ),

    constructor_constraint: () => seq('new', '(', ')'),

    operator_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('type', $.type),
        optional($.explicit_interface_specifier),
        'operator',
        optional('checked'),
        field(
          'operator',
          choice(
            '!',
            '~',
            operator('++'),
            operator('--'),
            'true',
            'false',
            '+',
            '-',
            '*',
            '/',
            '%',
            '^',
            '|',
            '&',
            '<<',
            '>>',
            '>>>',
            operator('=='),
            operator('!='),
            '>',
            '<',
            operator('>='),
            '<=',
            '+=',
            '-=',
            '*=',
            '/=',
            '%=',
            '^=',
            '|=',
            '&=',
            '<<=',
            '>>=',
            '>>>='
          )
        ),
        field('parameters', $.parameter_list),
        $._function_body
      ),

    conversion_operator_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        choice('implicit', 'explicit'),
        optional($.explicit_interface_specifier),
        'operator',
        optional('checked'),
        field('type', $.type),
        field('parameters', $.parameter_list),
        $._function_body
      ),

    declaration_list: ($) =>
      seq('{', repeat(seq(optional(alias($._enum_declaration_initializer, $.enum_declaration)), $.declaration)), '}'),

    declaration: ($) =>
      choice(
        $.class_declaration,
        $.struct_declaration,
        $.enum_declaration,
        $.delegate_declaration,
        $.field_declaration,
        $.method_declaration,
        $.event_declaration,
        $.event_field_declaration,
        $.record_declaration,
        $.union_declaration,
        $.constructor_declaration,
        $.destructor_declaration,
        $.indexer_declaration,
        $.interface_declaration,
        $.namespace_declaration,
        $.operator_declaration,
        $.conversion_operator_declaration,
        $.property_declaration,
        $.using_directive,
        $.extension_declaration
      ),

    // C# 14: extension declarations introduce extension methods, properties,
    // and operators with a shared receiver inside a non-generic static class.
    // https://learn.microsoft.com/en-us/dotnet/csharp/language-reference/proposals/csharp-14.0/extensions
    //
    // `extension` is contextual; it is recognized as the start of an
    // extension declaration when followed by `<` or `(` in declaration
    // position. Use prec.dynamic so an identifier named `extension` in
    // other positions still parses.
    extension_declaration: ($) =>
      prec.dynamic(
        1,
        seq(
          repeat($.attribute_list),
          'extension',
          optional($.type_parameter_list),
          '(',
          $.receiver_parameter,
          ')',
          optional($._type_constraints),
          $.extension_body
        )
      ),

    // The precedence reads the `ref` of `extension(ref int)` as a modifier rather than a ref_type.
    receiver_parameter: ($) =>
      prec(1, seq(repeat($.attribute_list), $._parameter_type_with_modifiers, optional(field('name', $.identifier)))),

    extension_body: ($) => seq('{', repeat($.declaration), '}', optional(';')),

    field_declaration: ($) => seq(repeat($.attribute_list), repeat($.modifier), $.variable_declaration, ';'),

    constructor_declaration: ($) => seq($._constructor_declaration_initializer, $._function_body),

    _constructor_declaration_initializer: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('name', $.identifier),
        field('parameters', $.parameter_list),
        optional($.constructor_initializer)
      ),

    destructor_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        '~',
        field('name', $.identifier),
        field('parameters', $.parameter_list),
        $._function_body
      ),

    method_declaration: ($) => seq($._method_signature, $._function_body),

    _method_signature: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('returns', $.type),
        optional($.explicit_interface_specifier),
        field('name', $.identifier),
        field('type_parameters', optional($.type_parameter_list)),
        field('parameters', $.parameter_list),
        optional($._type_constraints)
      ),

    event_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        'event',
        field('type', $.type),
        optional($.explicit_interface_specifier),
        field('name', $.identifier),
        choice(field('accessors', $.accessor_list), ';')
      ),

    event_field_declaration: ($) =>
      prec.dynamic(1, seq(repeat($.attribute_list), repeat($.modifier), 'event', $.variable_declaration, ';')),

    accessor_list: ($) => seq('{', repeat($.accessor_declaration), '}'),

    accessor_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('name', choice('get', 'set', 'add', 'remove', 'init', $.identifier)),
        $._function_body
      ),

    indexer_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('type', $.type),
        optional($.explicit_interface_specifier),
        'this',
        field('parameters', $.bracketed_parameter_list),
        choice(field('accessors', $.accessor_list), seq(field('value', $.arrow_expression_clause), ';'))
      ),

    bracketed_parameter_list: ($) => seq('[', sep(choice($.parameter, $._parameter_array), ','), ']'),

    property_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('type', $.type),
        optional($.explicit_interface_specifier),
        field('name', $.identifier),
        choice(
          seq(field('accessors', $.accessor_list), optional(seq('=', field('value', $.expression), ';'))),
          seq(field('value', $.arrow_expression_clause), ';')
        )
      ),

    explicit_interface_specifier: ($) => prec(PREC.DOT, seq($._name, '.')),

    parameter_list: ($) => seq('(', sep(choice($.parameter, $._parameter_array), ','), ')'),

    // `ref`, `out`, and `in` stay out of the repeat: reducing the repeat after them would compete with the shift of
    // the next token into an argument (`(ref x)`), whose precedence wins, so `(ref int i) =>` would read `ref int` as a
    // ref_type while a method's `(ref int i)` reads `ref` as a modifier.
    _parameter_type_with_modifiers: ($) =>
      seq(
        repeat(prec.left(alias(choice('this', sym('_scoped_keyword'), 'readonly'), $.modifier))),
        optional(
          seq(
            alias(choice('ref', 'out', 'in'), $.modifier),
            repeat(prec.left(alias(choice('this', 'readonly'), $.modifier)))
          )
        ),
        field('type', $.type)
      ),

    parameter: ($) =>
      seq(
        repeat($.attribute_list),
        optional($._parameter_type_with_modifiers),
        field('name', $.identifier),
        optional(seq('=', $.expression))
      ),

    _parameter_array: ($) =>
      seq(
        repeat($.attribute_list),
        optional(alias(sym('_scoped_keyword'), $.modifier)),
        'params',
        field('type', $.type),
        field('name', $.identifier)
      ),

    constructor_initializer: ($) => seq(':', choice('base', 'this'), $.argument_list),

    // The scanner cannot tell `(x, out y) =>` after a method name, as in `when F(x, out y) => z`, from a lambda.
    argument_list: ($) => seq(choice('(', alias(sym('_lambda_paren_open'), '(')), commaSep($.argument), ')'),

    tuple_pattern: ($) => seq('(', commaSep1(choice(field('name', $.identifier), $.discard, $.tuple_pattern)), ')'),

    _deconstruction: ($) => seq(field('type', $.implicit_type), $.parenthesized_variable_designation),

    argument: ($) =>
      prec(
        1,
        seq(
          optional(seq(field('name', $.identifier), ':')),
          choice(seq(optional(choice('ref', 'out', 'in')), $.expression), seq('out', $.declaration_expression))
        )
      ),

    block: ($) => seq('{', repeat($.statement), '}'),

    arrow_expression_clause: ($) => seq(operator('=>'), $.expression),

    _function_body: ($) => choice(field('body', $.block), seq(field('body', $.arrow_expression_clause), ';'), ';'),

    variable_declaration: ($) => seq(field('type', $.type), commaSep1($.variable_declarator)),

    using_variable_declaration: ($) =>
      seq(field('type', $.type), commaSep1(alias($.using_variable_declarator, $.variable_declarator))),

    variable_declarator: ($) =>
      seq(
        choice(field('name', $.identifier), $.tuple_pattern),
        optional($.bracketed_argument_list),
        optional(seq('=', $.expression))
      ),

    using_variable_declarator: ($) => seq(field('name', $.identifier), optional(seq('=', $.expression))),

    bracketed_argument_list: ($) => seq('[', commaSep1($.argument), optional(','), ']'),

    qualified_identifier: ($) => sep1($.identifier, '.'),

    _name: ($) => choice($.alias_qualified_name, $.qualified_name, $._simple_name),

    alias_qualified_name: ($) => seq(field('alias', $.identifier), operator('::'), field('name', $._simple_name)),

    _simple_name: ($) => choice($.identifier, $.generic_name),

    qualified_name: ($) => prec(PREC.DOT, seq(field('qualifier', $._name), '.', field('name', $._simple_name))),

    generic_name: ($) => prec.dynamic(1, seq($.identifier, $.type_argument_list)),

    type_argument_list: ($) =>
      seq(
        choice(typeListOpen(), alias(sym('_type_list_or_less_than'), '<')),
        choice(repeat(','), commaSep1($.type)),
        '>'
      ),

    type: ($) => choice($._unmodified_type, $.implicit_type, $.ref_type, $.scoped_type),

    _unmodified_type: ($) => choice($.array_type, $._non_array_type),

    _non_array_type: ($) => choice($._named_or_tuple_type, $.nullable_type, $.pointer_type, $.function_pointer_type),

    _named_or_tuple_type: ($) => choice($._name, $.predefined_type, $.tuple_type),

    implicit_type: () => contextual('var'),

    array_type: ($) => prec.dynamic(3, seq(field('type', $._array_base_type), field('rank', $.array_rank_specifier))),

    _array_base_type: ($) => $._unmodified_type,

    array_rank_specifier: ($) => seq('[', commaSep(optional(prec.dynamic(-3, $.expression))), ']'),

    nullable_type: ($) => seq(field('type', $._nullable_base_type), nullableQuestion()),

    _nullable_base_type: ($) => choice($.array_type, $._named_or_tuple_type),

    pointer_type: ($) => seq(field('type', $._pointer_base_type), '*'),

    _pointer_base_type: ($) => $._non_array_type,

    function_pointer_type: ($) =>
      seq(
        'delegate',
        '*',
        optional($.calling_convention),
        '<',
        repeat(seq($.function_pointer_parameter, ',')),
        field('returns', $.type),
        '>'
      ),

    calling_convention: ($) => choice('managed', seq('unmanaged', optional(seq('[', commaSep1($.identifier), ']')))),

    function_pointer_parameter: ($) => seq(optional(choice('ref', 'out', 'in')), field('type', $._ref_base_type)),

    predefined_type: () =>
      token(
        choice(
          'bool',
          'byte',
          'char',
          'decimal',
          'double',
          'float',
          'int',
          'long',
          'object',
          'sbyte',
          'short',
          'string',
          'uint',
          'ulong',
          'ushort',
          'void'
        )
      ),

    // Right-associative so that a parameter's `ref int x` keeps `ref` as a modifier instead of reducing a ref_type.
    ref_type: ($) => prec.right(seq('ref', optional('readonly'), field('type', $.type))),

    _ref_base_type: ($) => choice($._unmodified_type, $.implicit_type),

    scoped_type: ($) => seq(contextual('scoped'), field('type', $._scoped_base_type)),

    _scoped_base_type: ($) => choice($._name, $.ref_type),

    tuple_type: ($) => seq('(', commaSep2($.tuple_element), ')'),

    tuple_element: ($) => seq(field('type', $.type), field('name', optional($.identifier))),

    statement: ($) =>
      prec(
        1,
        choice(
          $.block,
          $.break_statement,
          $.checked_statement,
          $.continue_statement,
          $.do_statement,
          $.empty_statement,
          $.expression_statement,
          $.fixed_statement,
          $.for_statement,
          $.return_statement,
          $.lock_statement,
          $.yield_statement,
          $.switch_statement,
          $.throw_statement,
          $.try_statement,
          $.unsafe_statement,
          $.using_statement,
          $.foreach_statement,
          $.goto_statement,
          $.labeled_statement,
          $.if_statement,
          $.while_statement,
          $.local_declaration_statement,
          $.local_function_statement
        )
      ),

    break_statement: ($) => seq('break', optional(field('label', $.identifier)), ';'),

    checked_statement: ($) => seq(choice('checked', 'unchecked'), $.block),

    continue_statement: ($) => seq('continue', optional(field('label', $.identifier)), ';'),

    do_statement: ($) =>
      seq('do', field('body', $.statement), 'while', '(', field('condition', $.expression), ')', ';'),

    empty_statement: () => ';',

    expression_statement: ($) => seq($._expression_statement_expression, ';'),

    fixed_statement: ($) => seq('fixed', '(', $.variable_declaration, ')', $.statement),

    for_statement: ($) => seq('for', $._for_statement_conditions, field('body', $.statement)),

    _for_statement_conditions: ($) =>
      seq(
        '(',
        field('initializer', optional(choice($.variable_declaration, commaSep1($.expression)))),
        ';',
        field('condition', optional($.expression)),
        ';',
        field('update', optional(commaSep1($.expression))),
        ')'
      ),

    return_statement: ($) => seq('return', optional($.expression), ';'),

    lock_statement: ($) => seq('lock', '(', $.expression, ')', $.statement),

    yield_statement: ($) => seq(contextual('yield'), choice(seq('return', $.expression), 'break'), ';'),

    switch_statement: ($) =>
      seq(
        'switch',
        choice(seq('(', field('value', $.expression), ')'), field('value', $.tuple_expression)),
        field('body', $.switch_body)
      ),

    switch_body: ($) => seq('{', repeat($.switch_section), '}'),

    switch_section: ($) =>
      prec.left(seq(choice(seq('case', $.pattern, optional($.when_clause)), 'default'), ':', repeat($.statement))),

    throw_statement: ($) => seq('throw', optional($.expression), ';'),

    try_statement: ($) => seq('try', field('body', $.block), repeat($.catch_clause), optional($.finally_clause)),

    catch_clause: ($) =>
      seq('catch', repeat(choice($.catch_declaration, $.catch_filter_clause)), field('body', $.block)),

    catch_declaration: ($) => seq('(', field('type', $.type), optional(field('name', $.identifier)), ')'),

    catch_filter_clause: ($) => seq('when', '(', $.expression, ')'),

    finally_clause: ($) => seq('finally', $.block),

    unsafe_statement: ($) => seq('unsafe', $.block),

    using_statement: ($) =>
      seq(
        optional('await'),
        'using',
        '(',
        choice(alias($.using_variable_declaration, $.variable_declaration), $.expression),
        ')',
        field('body', $.statement)
      ),

    foreach_statement: ($) => seq($._foreach_statement_initializer, field('body', $.statement)),

    _foreach_statement_initializer: ($) =>
      seq(
        optional('await'),
        'foreach',
        '(',
        choice(
          seq(field('type', $.type), field('left', choice($.identifier, $.tuple_pattern))),
          field('left', $.expression)
        ),
        'in',
        field('right', $.expression),
        ')'
      ),

    goto_statement: ($) => seq('goto', optional(choice('case', 'default')), optional($.expression), ';'),

    labeled_statement: ($) => seq($.identifier, ':', $.statement),

    if_statement: ($) =>
      prec.right(
        seq(
          'if',
          '(',
          field('condition', $.expression),
          ')',
          field('consequence', $.statement),
          optional(seq('else', field('alternative', $.statement)))
        )
      ),

    while_statement: ($) => seq('while', '(', field('condition', $.expression), ')', field('body', $.statement)),

    local_declaration_statement: ($) =>
      seq(optional('await'), optional('using'), repeat($.modifier), $.variable_declaration, ';'),

    local_function_statement: ($) =>
      seq($._local_function_declaration, optional($._type_constraints), $._function_body),

    _local_function_declaration: ($) =>
      seq(
        repeat($.attribute_list),
        repeat($.modifier),
        field('type', $.type),
        field('name', $.identifier),
        field('type_parameters', optional($.type_parameter_list)),
        field('parameters', $.parameter_list)
      ),

    pattern: ($) => choice($.constant_pattern, ...nonconstantPatterns($)),

    // A parenthesized constant is a parenthesized expression, so `x is (1 << 8) - 1` keeps the arithmetic in the constant.
    _nonconstant_pattern: ($) => choice(...nonconstantPatterns($)),

    // Uses '(' pattern ')' to create direct conflict with parenthesized_pattern
    _parenthesized_pattern_with_designation: ($) => seq('(', $._nonconstant_pattern, ')', $._simple_designation),

    constant_pattern: ($) => choice(alias($._bitwise_constant_expression, $.binary_expression), $._constant_expression),

    // The pattern of `is` ends before a bitwise operator, which applies to the whole test (`x is A | B`) as in the C#
    // compiler, while delimited patterns (case labels, switch arms, subpatterns, list elements) may combine constants
    // with it (`A | B or C => ...`). Keeping `|` out of the `is` operand also keeps long `is ... |` chains linear.
    _is_pattern: ($) =>
      choice(
        alias($._is_generic_type_pattern, $.type_pattern),
        alias($._is_constant_pattern, $.constant_pattern),
        alias($._is_negated_pattern, $.negated_pattern),
        alias($._is_and_pattern, $.and_pattern),
        alias($._is_or_pattern, $.or_pattern),
        ...nonconstantPatterns($, false)
      ),

    // A generic type must beat the constant binary expression so `x is A<int> >> n` shifts the entire test.
    _is_generic_type_pattern: ($) => prec.dynamic(2, field('type', $._generic_type_name)),

    _is_constant_pattern: ($) =>
      choice($._constant_expression, seq($.member_access_expression, sym('_pattern_type_end'))),

    _is_negated_pattern: ($) => prec(PREC.UNARY, seq('not', $._is_pattern)),

    _is_and_pattern: ($) =>
      prec.left(PREC.ADD, seq(field('left', $._is_pattern), field('operator', 'and'), field('right', $._is_pattern))),

    _is_or_pattern: ($) =>
      prec.left(PREC.SHIFT, seq(field('left', $._is_pattern), field('operator', 'or'), field('right', $._is_pattern))),

    discard: () => '_',

    parenthesized_pattern: ($) => seq('(', $._nonconstant_pattern, ')'),

    // `var (x, y)` must outrank the positional recursive_pattern (1) that reads `var` as a name.
    var_pattern: ($) => prec.dynamic(2, seq(contextual('var'), $.parenthesized_variable_designation)),

    // No associativity: tree-sitter 0.27 resolves a precedence tie with a right-associative reduce as a shift, which
    // makes `case int when x:` and `x is A or nameof(y)` read `when` and `(y)` as a variable designation.
    // A name such as `A.B` in `R(A.B or C)` also parses as a constant pattern. The negative dynamic precedence makes
    // that reading win whenever both survive; without it, the choice depends on the other GLR stack versions alive at
    // that point, so unrelated surrounding text could switch it.
    type_pattern: ($) => prec.dynamic(-1, field('type', $._unmodified_type)),

    // Left-associative so that a contextual keyword after `]` (`when` in a switch arm or section, `select` in a query)
    // ends the pattern instead of becoming its designation.
    list_pattern: ($) =>
      prec.left(
        seq(
          '[',
          optional(seq(commaSep1(choice($.pattern, $.slice_pattern)), optional(','))),
          ']',
          optional($._simple_designation)
        )
      ),

    slice_pattern: ($) => seq(elementSpread(), optional($.pattern)),

    recursive_pattern: ($) =>
      prec.left(
        choice(
          prec.dynamic(
            1,
            seq(
              field('type', $._name),
              $.positional_pattern_clause,
              optional($.property_pattern_clause),
              $._simple_designation
            )
          ),
          // A name with positional subpatterns deconstructs a type rather than calling a method.
          prec.dynamic(
            1,
            seq(field('type', $._name), $.positional_pattern_clause, optional($.property_pattern_clause))
          ),
          prec.dynamic(1, seq($.positional_pattern_clause, $._simple_designation)),
          // Outranks a constant tuple.
          prec.dynamic(1, alias($._untyped_positional_pattern_clause, $.positional_pattern_clause)),
          seq(field('type', $._unmodified_type), $.property_pattern_clause, optional($._simple_designation)),
          // A positional clause follows only a name (above), a predefined type, or an array type. Letting any type take
          // one reads `Name(A.B)` once more, through `type`; after a syntax error, the extra GLR versions then exceed
          // the runtime's limit, and which reading survives depends on the versions alive, not on dynamic precedence.
          seq(
            field('type', choice($.predefined_type, $.array_type)),
            $.positional_pattern_clause,
            optional($.property_pattern_clause),
            optional($._simple_designation)
          ),
          // no type, just pattern clauses (no variable designation to avoid conflict with above)
          seq(
            choice(seq($.positional_pattern_clause, $.property_pattern_clause), $.property_pattern_clause),
            optional($._simple_designation)
          )
        )
      ),

    positional_pattern_clause: ($) => prec(1, seq('(', optional(commaSep($.subpattern)), ')')),

    // Without a type or a designation, one unnamed subpattern is a parenthesized pattern or expression instead.
    _untyped_positional_pattern_clause: ($) =>
      prec(1, seq('(', optional(choice(commaSep2($.subpattern), alias($._named_subpattern, $.subpattern))), ')')),

    _named_subpattern: ($) => prec.right(seq(choice($.expression, $.identifier), ':', $.pattern)),

    property_pattern_clause: ($) => prec(1, seq('{', commaSep($.subpattern), optional(','), '}')),

    subpattern: ($) => prec.right(seq(optional(choice(seq($.expression, ':'), seq($.identifier, ':'))), $.pattern)),

    relational_pattern: ($) => seq(choice(lessThan(), '<=', '>', operator('>=')), $._shift_expression),

    negated_pattern: ($) => prec(PREC.UNARY, seq('not', $.pattern)),

    and_pattern: ($) =>
      prec.left(PREC.AND, seq(field('left', $.pattern), field('operator', 'and'), field('right', $.pattern))),

    or_pattern: ($) =>
      prec.left(PREC.OR, seq(field('left', $.pattern), field('operator', 'or'), field('right', $.pattern))),

    declaration_pattern: ($) =>
      seq(
        field('type', choice($._nullable_base_type, $.implicit_type)),
        optional(sym('_pattern_type_end')),
        $._simple_designation
      ),

    _variable_designation: ($) => choice($._simple_designation, $.parenthesized_variable_designation),

    // C# admits a parenthesized designation in a pattern only after `var`; elsewhere `T (x)` and `nameof(x)` are
    // positional patterns or invocations.
    // `and` and `or` also name a designation where the pattern ends after them (`case string or:`).
    _simple_designation: ($) =>
      prec(1, choice($.discard, field('name', alias($._designation_identifier, $.identifier)))),

    parenthesized_variable_designation: ($) => seq('(', commaSep($._variable_designation), ')'),

    expression: ($) =>
      choice(
        $._shift_expression,
        $.assignment_expression,
        $.binary_expression,
        $.conditional_expression,
        $.is_pattern_expression,
        $.as_expression,
        alias($._as_operation, $.binary_expression),
        $.throw_expression,
        $.lambda_expression,
        $.ref_expression,
        $.initializer_expression,
        $._query_operation,
        $.invalid_expression
      ),

    // Accepts the tokens that can follow an expression in some context in every context, so that the states of an
    // expression are the same in all of them. The precedences make any other reading win.
    invalid_expression: ($) =>
      prec(-100, prec.dynamic(-100, seq($.expression, choice(':', 'and', 'or', ...CLAUSE_WORDS)))),

    // The operands of the shift, additive, and multiplicative operators.
    _shift_expression: ($) =>
      choice(
        $._constant_expression,
        $.await_expression,
        $.range_expression,
        $.switch_expression,
        $.with_expression,
        $.anonymous_method_expression,
        $.collection_expression
      ),

    // What a constant pattern may consist of.
    _constant_expression: ($) =>
      choice(
        $._primary_expression,
        $.prefix_unary_expression,
        $.cast_expression,
        alias($._constant_binary_expression, $.binary_expression)
      ),

    _unary_expression: ($) =>
      choice(
        $._primary_expression,
        $.prefix_unary_expression,
        $.cast_expression,
        $.await_expression,
        $.anonymous_method_expression,
        $.collection_expression
      ),

    _primary_expression: ($) =>
      choice(
        'base',
        'this',
        $._simple_name,
        $.alias_qualified_name,
        $.literal,
        $.interpolated_string_expression,
        $.member_access_expression,
        $.element_access_expression,
        $.conditional_access_expression,
        $.invocation_expression,
        $.postfix_unary_expression,
        $.parenthesized_expression,
        $.tuple_expression,
        $.object_creation_expression,
        $.array_creation_expression,
        $.anonymous_object_creation_expression,
        $.implicit_array_creation_expression,
        $.implicit_object_creation_expression,
        $.stackalloc_expression,
        $.implicit_stackalloc_expression,
        $.checked_expression,
        $.unsafe_expression,
        $.default_expression,
        $.sizeof_expression,
        $.typeof_expression,
        $.makeref_expression,
        $.reftype_expression,
        $.refvalue_expression
      ),

    // Covers error CS0201: Only assignment, call, increment, decrement, await, and new object expressions can be used as a statement
    _expression_statement_expression: ($) =>
      choice(
        $.assignment_expression,
        $.invocation_expression,
        $.postfix_unary_expression,
        $.prefix_unary_expression,
        $.await_expression,
        alias($._awaited_query, $.await_expression),
        $.object_creation_expression,
        $.parenthesized_expression
      ),

    assignment_expression: ($) =>
      seq(
        field('left', choice($._primary_expression, $.prefix_unary_expression)),
        field('operator', assignmentOperator()),
        field('right', $.expression)
      ),

    binary_expression: ($) =>
      choice(
        .../** @type {[import('@willbooster/web-tree-sitter/dsl').RuleOrLiteral, number][]} */ ([
          [operator('&&'), PREC.LOGICAL_AND],
          [operator('||'), PREC.LOGICAL_OR],
          ['&', PREC.AND],
          ['^', PREC.XOR],
          ['|', PREC.OR],
          [lessThan(), PREC.REL],
          ['<=', PREC.REL],
          [operator('=='), PREC.EQUAL],
          [operator('!='), PREC.EQUAL],
          [operator('>='), PREC.REL],
          ['>', PREC.REL],
        ]).map(([operator, precedence]) =>
          prec.left(
            precedence,
            seq(field('left', $.expression), field('operator', operator), field('right', $.expression))
          )
        ),
        prec.right(
          PREC.COALESCING,
          seq(field('left', $.expression), field('operator', operator('??')), field('right', $.expression))
        )
      ),

    // A constant pattern ends before a logical, relational, or equality operator, so these binary operators stay out of
    // it; reading `a is T && b` also as `a is (T && b)` would keep GLR versions alive through long `&&` chains.
    _constant_binary_expression: ($) =>
      choice(
        .../** @type {[string, number][]} */ ([
          ['>>', PREC.SHIFT],
          ['>>>', PREC.SHIFT],
          ['<<', PREC.SHIFT],
          ['+', PREC.ADD],
          ['-', PREC.ADD],
          ['*', PREC.MULT],
          ['/', PREC.MULT],
          ['%', PREC.MULT],
        ]).map(([operator, precedence]) =>
          prec.left(
            precedence,
            seq(field('left', $._shift_expression), field('operator', operator), field('right', $._shift_expression))
          )
        )
      ),

    // The compiler reads `x as string + y` as `(x as string) + y`, but `x as T * y` as a cast to a pointer type.
    _as_operation: ($) =>
      choice(
        .../** @type {[string, number][]} */ ([
          ['>>', PREC.SHIFT],
          ['>>>', PREC.SHIFT],
          ['<<', PREC.SHIFT],
          ['+', PREC.ADD],
          ['-', PREC.ADD],
          ['/', PREC.MULT],
          ['%', PREC.MULT],
        ]).map(([operator, precedence]) =>
          prec.left(
            precedence,
            seq(
              field('left', choice($.as_expression, alias($._as_operation, $.binary_expression))),
              field('operator', operator),
              field('right', $._shift_expression)
            )
          )
        )
      ),

    postfix_unary_expression: ($) => seq($._primary_expression, choice(operator('++'), operator('--'), '!')),

    prefix_unary_expression: ($) =>
      choice(
        seq(choice(operator('++'), operator('--'), '!', '~'), $._unary_expression),
        prec.dynamic(-2, seq(choice('+', '-', '^', '*', '&'), $._unary_expression))
      ),

    query_expression: ($) => seq($.from_clause, $._query_body),

    from_clause: ($) =>
      seq(contextual('from'), optional(field('type', $.type)), field('name', $.identifier), 'in', $.expression),

    _query_body: ($) =>
      prec.right(sep1(seq(repeat($._query_clause), $._select_or_group_clause), seq('into', $.identifier))),

    _query_clause: ($) => choice($.from_clause, $.join_clause, $.let_clause, $.order_by_clause, $.where_clause),

    join_clause: ($) => seq('join', $._join_header, $._join_body, optional($.join_into_clause)),

    _join_header: ($) => seq(optional(field('type', $.type)), $.identifier, 'in', $.expression),

    _join_body: ($) => seq('on', $.expression, 'equals', $.expression),

    join_into_clause: ($) => seq('into', $.identifier),

    let_clause: ($) => seq('let', $.identifier, '=', $.expression),

    order_by_clause: ($) => seq('orderby', commaSep1($._ordering)),

    _ordering: ($) => seq($.expression, optional(choice('ascending', 'descending'))),

    where_clause: ($) => seq('where', $.expression),

    _select_or_group_clause: ($) => choice($.group_clause, $.select_clause),

    group_clause: ($) => seq('group', $.expression, 'by', $.expression),

    select_clause: ($) => seq('select', $.expression),

    conditional_expression: ($) =>
      prec.right(
        PREC.CONDITIONAL,
        seq(
          field('condition', $.expression),
          choice(alias(sym('_ternary_question'), '?'), alias(sym('_nullable_or_ternary_question'), '?')),
          field('consequence', $.expression),
          ':',
          field('alternative', $.expression)
        )
      ),

    // The scanner decides whether each `?` is a conditional access, a ternary, or a nullable type `?`.
    conditional_access_expression: ($) =>
      seq(
        field('condition', $._primary_expression),
        alias(sym('_conditional_access_question'), '?'),
        choice($.member_binding_expression, alias($.bracketed_argument_list, sym('element_binding_expression')))
      ),

    as_expression: ($) =>
      prec(
        PREC.REL,
        seq(
          field('left', $.expression),
          field('operator', 'as'),
          field('right', $._as_type),
          optional(sym('_as_type_end'))
        )
      ),

    _as_base: ($) => choice(alias($._as_array, $.array_type), $._named_or_tuple_type),

    _as_type: ($) => choice($._as_base, alias($._as_nullable, $.nullable_type), $.function_pointer_type),

    _as_nullable: ($) => seq(field('type', $._as_base), nullableQuestion()),

    _as_array_base: ($) => prec(PREC.REL, choice($._as_type, alias($._as_pointer, $.pointer_type))),

    _as_pointer: ($) => seq(field('type', $._as_array_base), '*'),

    _as_array: ($) => prec.dynamic(7, seq(field('type', $._as_array_base), field('rank', $.array_rank_specifier))),

    is_pattern_expression: ($) =>
      prec(PREC.REL, seq(field('expression', $.expression), 'is', field('pattern', $._is_pattern))),

    cast_expression: ($) =>
      choice(
        prec.dynamic(1, seq('(', field('type', $.type), ')', field('value', $._unary_expression))),
        prec(1, prec.dynamic(1, seq('(', field('type', $._name), ')', field('value', $._named_cast_operand)))),
        // Roslyn reads a bracket after a parenthesized generic name as a cast operand (`(ReadOnlySpan<int>)[1, 2]`),
        // which outweighs the element access preference (+5) for `(items)[i]`.
        prec.dynamic(6, seq('(', field('type', $._generic_type_name), ')', field('value', $.collection_expression)))
      ),

    // The compiler reads an operator that is unary or binary after `(a)` as binary, unlike after `(int)`.
    _named_cast_operand: ($) =>
      choice(
        $._primary_expression,
        alias($._named_cast_prefix, $.prefix_unary_expression),
        $.cast_expression,
        $.await_expression,
        $.anonymous_method_expression
      ),

    _named_cast_prefix: ($) => seq(choice('!', '~'), $._unary_expression),

    // A query extends as far as possible, so an operation on one is no operand of a tighter operator.
    _query_operation: ($) =>
      choice(
        $.query_expression,
        alias($._cast_query, $.cast_expression),
        alias($._prefixed_query, $.prefix_unary_expression),
        alias($._awaited_query, $.await_expression)
      ),

    _cast_query: ($) =>
      choice(
        seq('(', field('type', $.type), ')', field('value', $._query_operation)),
        prec(1, seq('(', field('type', $._name), ')', field('value', $._query_operation)))
      ),

    _prefixed_query: ($) => seq(choice('+', '-', '!', '~'), $._query_operation),

    _awaited_query: ($) => seq('await', $._query_operation),

    _generic_type_name: ($) =>
      choice(
        $.generic_name,
        alias($._qualified_generic_name, $.qualified_name),
        alias($._alias_qualified_generic_name, $.alias_qualified_name)
      ),

    _qualified_generic_name: ($) => seq(field('qualifier', $._name), '.', field('name', $.generic_name)),

    _alias_qualified_generic_name: ($) =>
      seq(field('alias', $.identifier), operator('::'), field('name', $.generic_name)),

    checked_expression: ($) => seq(choice('checked', 'unchecked'), '(', $.expression, ')'),

    unsafe_expression: ($) => seq('unsafe', '(', $.expression, ')'),

    invocation_expression: ($) =>
      seq(
        // `nameof(x)` is a constant, unlike other names before a parenthesized list, which deconstruct a type in a pattern.
        field('function', choice($._primary_expression, alias(sym('_nameof_keyword'), $.identifier))),
        field('arguments', $.argument_list)
      ),

    switch_expression: ($) => prec(PREC.SWITCH, seq($._shift_expression, 'switch', $._switch_expression_body)),

    _switch_expression_body: ($) => seq('{', commaSep($.switch_expression_arm), optional(','), '}'),

    switch_expression_arm: ($) => seq($.pattern, optional($.when_clause), operator('=>'), $.expression),

    _bitwise_constant_expression: ($) =>
      choice(
        .../** @type {[string, number][]} */ ([
          ['&', PREC.AND],
          ['^', PREC.XOR],
          ['|', PREC.OR],
        ]).map(([operator, precedence]) =>
          prec.left(
            precedence,
            seq(field('left', $.expression), field('operator', operator), field('right', $.expression))
          )
        )
      ),

    when_clause: ($) => seq('when', $.expression),

    await_expression: ($) => seq('await', $._unary_expression),

    throw_expression: ($) => seq('throw', $.expression),

    // C# reads `(a)[i]` as an element access, never as a cast of `[i]` (C# spec §12.9.8), so this outweighs a cast (+1).
    element_access_expression: ($) =>
      prec.dynamic(5, seq(field('expression', $._primary_expression), field('subscript', $.bracketed_argument_list))),

    interpolated_string_expression: ($) =>
      seq(
        sym('interpolation_start'),
        sym('interpolation_quote'),
        repeat(choice(alias(sym('_interpolation_content'), sym('string_content')), $.escape_sequence, $.interpolation)),
        alias(sym('_interpolation_end_quote'), sym('interpolation_quote'))
      ),

    interpolation: ($) =>
      seq(
        sym('interpolation_brace'),
        $.expression,
        optional($.interpolation_alignment_clause),
        optional($.interpolation_format_clause),
        alias('}', sym('interpolation_brace')),
        optional(alias(sym('_interpolation_brace_rest'), sym('interpolation_brace')))
      ),

    interpolation_alignment_clause: ($) => seq(',', $.expression),

    interpolation_format_clause: () =>
      seq(':', optional(sym('_file_directive_literal_context')), token.immediate(prec(1, /([^}"\\]|\\[^}])+/))),

    member_access_expression: ($) =>
      prec(
        PREC.DOT,
        seq(
          field('expression', choice($._primary_expression, $.predefined_type)),
          choice('.', operator('->')),
          field('name', $._simple_name)
        )
      ),

    member_binding_expression: ($) => seq('.', field('name', $._simple_name)),

    object_creation_expression: ($) =>
      prec.right(
        seq(
          'new',
          field('type', $.type),
          choice(
            seq(field('arguments', $.argument_list), field('initializer', optional($.initializer_expression))),
            field('initializer', $.initializer_expression)
          )
        )
      ),

    parenthesized_expression: ($) => seq('(', $.expression, ')'),

    lambda_expression: ($) =>
      prec(-1, seq($._lambda_expression_init, operator('=>'), field('body', choice($.block, $.expression)))),

    _lambda_expression_init: ($) =>
      prec(
        -1,
        seq(
          repeat($.attribute_list),
          repeat(prec.dynamic(1, alias(choice('static', sym('_contextual_modifier')), $.modifier))),
          choice(
            field('parameters', prec(-1, alias($.identifier, sym('implicit_parameter')))),
            field('parameters', $._lambda_parameters),
            // An explicit return type is rare; `when F() => (x) => x` reads `F()` as a call rather than a lambda header.
            prec.dynamic(-1, seq(field('type', $.type), field('parameters', $._lambda_parameters)))
          )
        )
      ),

    _lambda_parameters: ($) =>
      prec(
        -1,
        choice(
          $.parameter_list,
          // C# 14: `(ref x) => x`, `(out y) => ...`, `(text, out result) => ...`
          // The opening '(' is recognized via the external _lambda_paren_open
          // token, which the scanner only emits when it can confirm a closing
          // ')=>' follows a parameter list containing at least one modifier.
          $._implicit_parameter_list_with_modifiers
        )
      ),

    // C# 14 simple-lambda parameter list with modifiers. Each element is
    // either a bare identifier or one or more modifiers (scoped/ref/out/in/
    // readonly) followed by an identifier. The opening token is the
    // external _lambda_paren_open; the closing ')' is the regular literal.
    _implicit_parameter_list_with_modifiers: ($) =>
      seq(
        sym('_lambda_paren_open'),
        commaSep1(
          choice(
            seq(
              repeat1(alias(choice(sym('_scoped_keyword'), 'ref', 'out', 'in', 'readonly'), $.modifier)),
              alias($.identifier, sym('implicit_parameter'))
            ),
            alias($.identifier, sym('implicit_parameter'))
          )
        ),
        ')'
      ),

    array_creation_expression: ($) =>
      prec.dynamic(
        PREC.UNARY,
        seq(
          'new',
          field('type', choice($.array_type, alias($._creation_array_type, $.array_type))),
          optional($.initializer_expression)
        )
      ),

    // An array of nullable arrays (`new byte[]?[n]`), whose `?` the scanner reads as part of the type here rather than
    // as a conditional access on `new byte[]`.
    _creation_array_type: ($) =>
      prec.right(
        seq(
          field(
            'type',
            choice(alias($._creation_nullable_array_type, $.nullable_type), alias($._creation_array_type, $.array_type))
          ),
          field('rank', $.array_rank_specifier)
        )
      ),

    _creation_nullable_array_type: ($) =>
      seq(
        field('type', choice($.array_type, alias($._creation_array_type, $.array_type))),
        alias(sym('_creation_nullable_question'), '?')
      ),

    anonymous_method_expression: ($) =>
      seq(
        repeat(prec.dynamic(1, alias(choice('static', sym('_contextual_modifier')), $.modifier))),
        'delegate',
        optional(field('parameters', $.parameter_list)),
        $.block
      ),

    anonymous_object_creation_expression: ($) =>
      seq('new', '{', commaSep($._anonymous_object_member_declarator), optional(','), '}'),

    _anonymous_object_member_declarator: ($) => choice(seq($.identifier, '=', $.expression), $.expression),

    implicit_array_creation_expression: ($) => seq('new', '[', repeat(','), ']', $.initializer_expression),

    implicit_object_creation_expression: ($) =>
      prec.right(seq('new', $.argument_list, optional($.initializer_expression))),

    implicit_stackalloc_expression: ($) => seq('stackalloc', '[', ']', $.initializer_expression),

    collection_expression: ($) => seq('[', optional(seq(commaSep1($.collection_element), optional(','))), ']'),

    collection_element: ($) => choice($.expression_element, $.spread_element, $.with_element),

    with_element: ($) => prec(1, seq('with', field('arguments', $.argument_list))),

    expression_element: ($) => prec(1, $.expression),

    spread_element: ($) => seq(elementSpread(), $.expression),

    initializer_expression: ($) =>
      seq(
        '{',
        commaSep(choice($.expression, alias($._element_initializer, $.assignment_expression))),
        optional(','),
        '}'
      ),

    _element_initializer: ($) =>
      seq(
        field('left', alias($.bracketed_argument_list, sym('element_binding_expression'))),
        field('operator', assignmentOperator()),
        field('right', $.expression)
      ),

    declaration_expression: ($) => prec.dynamic(1, seq(field('type', $.type), field('name', $.identifier))),

    default_expression: ($) => prec.right(seq('default', optional(seq('(', field('type', $.type), ')')))),

    with_expression: ($) => prec.left(PREC.WITH, seq($._shift_expression, contextual('with'), $._with_body)),

    _with_body: ($) => seq('{', commaSep($.with_initializer), optional(','), '}'),

    with_initializer: ($) => seq($.identifier, '=', $.expression),

    sizeof_expression: ($) => seq('sizeof', '(', field('type', $.type), ')'),

    typeof_expression: ($) => seq('typeof', '(', field('type', $.type), ')'),

    makeref_expression: ($) => seq('__makeref', '(', $.expression, ')'),

    ref_expression: ($) => seq('ref', $.expression),

    reftype_expression: ($) => seq('__reftype', '(', $.expression, ')'),

    refvalue_expression: ($) => seq('__refvalue', '(', field('value', $.expression), ',', field('type', $.type), ')'),

    stackalloc_expression: ($) =>
      prec.left(seq('stackalloc', field('type', $.array_type), optional($.initializer_expression))),

    // The compiler reads `(start)..end` as a range, which must outweigh the cast (+1) of `..end` to a type `start`.
    range_expression: ($) =>
      prec.right(
        PREC.RANGE,
        choice(
          prec.dynamic(2, seq($._unary_expression, '..', optional($._unary_expression))),
          seq('..', optional($._unary_expression))
        )
      ),

    tuple_expression: ($) => seq('(', commaSep2(alias($._tuple_argument, $.argument)), ')'),

    _tuple_argument: ($) =>
      prec(
        1,
        seq(
          optional(seq(field('name', $.identifier), ':')),
          optional(choice('ref', 'out', 'in')),
          choice(
            $.expression,
            prec.dynamic(-1, $.declaration_expression),
            alias($._deconstruction, $.declaration_expression)
          )
        )
      ),

    literal: ($) =>
      choice(
        $.null_literal,
        $.character_literal,
        $.integer_literal,
        $.real_literal,
        $.boolean_literal,
        $.string_literal,
        $.verbatim_string_literal,
        sym('raw_string_literal')
      ),

    null_literal: () => 'null',

    character_literal: ($) => seq("'", choice($.character_literal_content, $.escape_sequence), token.immediate("'")),

    character_literal_content: () => token.immediate(/[^'\\\r\n\u0085\u2028\u2029]/),

    integer_literal: () =>
      token(
        seq(
          choice(
            decimalDigitSequence, // Decimal
            /0[xX][0-9a-fA-F_]*[0-9a-fA-F]+/, // Hex
            /0[bB][01_]*[01]+/ // Binary
          ),
          optional(/([uU][lL]?|[lL][uU]?)/)
        )
      ),

    real_literal: () => {
      const suffix = /[fFdDmM]/;
      const exponent = /[eE][+-]?[0-9][0-9_]*/;
      return token(
        choice(
          seq(decimalDigitSequence, '.', decimalDigitSequence, optional(exponent), optional(suffix)),
          seq('.', decimalDigitSequence, optional(exponent), optional(suffix)),
          seq(decimalDigitSequence, exponent, optional(suffix)),
          seq(decimalDigitSequence, suffix)
        )
      );
    },

    string_literal: ($) =>
      seq(
        '"',
        repeat(choice($.string_literal_content, $.escape_sequence, sym('_file_directive_literal_context'))),
        choice(token.immediate('"'), alias(token.immediate(/"[uU]8/), '"u8'))
      ),

    string_literal_content: () => token.immediate(prec(1, /[^"\\\r\n\u0085\u2028\u2029]+/)),

    escape_sequence: () =>
      token.immediate(choice(/\\x[0-9a-fA-F]{1,4}/, /\\u[0-9a-fA-F]{4}/, /\\U[0-9a-fA-F]{8}/, /\\[abefnrtv'"\\?0]/)),

    verbatim_string_literal: () => token(seq('@"', repeat(choice(/[^"]/, '""')), '"', optional(stringEncoding))),

    boolean_literal: () => choice('true', 'false'),

    _identifier_token: () =>
      token(
        seq(
          optional('@'),
          choice(identifierCharacter, unicodeEscape),
          repeat(choice(identifierCharacter, unicodeEscape, /[0-9]/))
        )
      ),
    identifier: ($) =>
      choice(
        $._identifier_token,
        $._reserved_identifier,
        $._clause_word,
        sym('_await_identifier'),
        sym('_combinator_designation')
      ),

    // The scanner decides whether a word that can continue or end a pattern names its variable instead.
    _designation_identifier: ($) =>
      choice(
        reserved('designation', $._identifier_token),
        $._reserved_identifier,
        sym('_await_identifier'),
        sym('_combinator_designation')
      ),

    _clause_word: () => choice(...CLAUSE_WORDS),

    _reserved_identifier: () => choice(prec(-1, '_'), 'with'),

    _preproc_expression: ($) =>
      choice(
        $.identifier,
        $.boolean_literal,
        $.integer_literal,
        $.character_literal,
        alias($.preproc_unary_expression, sym('unary_expression')),
        alias($.preproc_binary_expression, $.binary_expression),
        alias($.preproc_parenthesized_expression, $.parenthesized_expression)
      ),

    preproc_parenthesized_expression: ($) => seq('(', $._preproc_expression, ')'),

    preproc_unary_expression: ($) =>
      prec.left(PREC.UNARY, seq(field('operator', '!'), field('argument', $._preproc_expression))),

    preproc_binary_expression: ($) => {
      /** @type {[import('@willbooster/web-tree-sitter/dsl').RuleOrLiteral, number][]} */
      const table = [
        [operator('||'), PREC.LOGICAL_OR],
        [operator('&&'), PREC.LOGICAL_AND],
        [operator('=='), PREC.EQUAL],
        [operator('!='), PREC.EQUAL],
      ];

      return choice(
        ...table.map(([operator, precedence]) => {
          return prec.left(
            precedence,
            seq(
              field('left', $._preproc_expression),
              field('operator', operator),
              field('right', $._preproc_expression)
            )
          );
        })
      );
    },

    preproc_if: ($) => seq(preprocessor('if'), field('condition', $._preproc_expression), directiveEnd()),

    preproc_endif: () => seq(preprocessor('endif'), directiveEnd()),

    preproc_region: () => regionDirective('region'),

    preproc_endregion: () => regionDirective('endregion'),

    preproc_line: ($) =>
      seq(
        preprocessor('line'),
        choice(
          'default',
          'hidden',
          seq($.integer_literal, optional(alias($._preproc_filename, $.string_literal))),
          seq(
            '(',
            $.integer_literal,
            ',',
            $.integer_literal,
            ')',
            '-',
            '(',
            $.integer_literal,
            ',',
            $.integer_literal,
            ')',
            optional($.integer_literal),
            alias($._preproc_filename, $.string_literal)
          )
        ),
        directiveEnd()
      ),

    _preproc_filename: ($) =>
      seq(
        '"',
        repeat(
          choice(
            alias(token.immediate(prec(1, /[^"\r\n\u0085\u2028\u2029]+/)), $.string_literal_content),
            sym('_file_directive_literal_context')
          )
        ),
        token.immediate('"')
      ),

    preproc_pragma: ($) =>
      seq(
        preprocessor('pragma'),
        sym('_pragma_boundary'),
        optional(
          choice(
            seq('warning', choice('disable', 'restore'), commaSep(choice($.identifier, $.integer_literal))),
            seq('checksum', alias($._preproc_filename, $.string_literal), $.string_literal, $.string_literal),
            alias(sym('_pragma_text'), sym('preproc_arg'))
          )
        ),
        directiveEnd()
      ),

    preproc_nullable: () =>
      seq(
        preprocessor('nullable'),
        choice('enable', 'disable', 'restore'),
        optional(choice('annotations', 'warnings')),
        directiveEnd()
      ),

    preproc_error: () => argumentDirective('error'),

    preproc_warning: () => argumentDirective('warning'),

    preproc_define: ($) => seq(preprocessor('define'), $.identifier, directiveEnd()),

    preproc_undef: ($) => seq(preprocessor('undef'), $.identifier, directiveEnd()),

    file_directive: ($) =>
      seq(
        choice(
          fileDirectiveArguments(
            $,
            choice(alias(sym('_file_directive_sdk'), '#:sdk'), alias(sym('_file_directive_package'), '#:package')),
            '@',
            'metadata'
          ),
          fileDirectiveArguments($, alias(sym('_file_directive_property'), '#:property'), '=', 'value'),
          seq(
            choice(
              alias(sym('_file_directive_project'), '#:project'),
              alias(sym('_file_directive_ref'), '#:ref'),
              alias(sym('_file_directive_include'), '#:include'),
              alias(sym('_file_directive_exclude'), '#:exclude')
            ),
            optional(seq($._file_directive_spacing, field('value', $.file_directive_value)))
          ),
          seq(
            sym('file_directive_kind'),
            optional(seq($._file_directive_spacing, optional(field('value', $.file_directive_value))))
          )
        ),
        optional($._file_directive_spacing),
        choice(sym('_file_directive_newline'), sym('_end_of_input'))
      ),

    _file_directive_spacing: () => token.immediate(prec(1, new RegExp(`[${directiveHorizontal}]+`))),
    file_directive_name: () =>
      token.immediate(
        prec(
          2,
          choice(
            new RegExp(`[^${directiveWhitespace}@="]+`),
            new RegExp(String.raw`"([^"\\${directiveLineBreak}]|\\[^${directiveLineBreak}])*"`)
          )
        )
      ),
    file_directive_value: () =>
      token.immediate(
        prec(
          1,
          new RegExp(
            `[^${directiveWhitespace}]([^${directiveLineBreak}]*[^${directiveWhitespace}])?|//[^${directiveLineBreak}]*`
          )
        )
      ),

    shebang_directive: () => token(seq('#!', /[^\r\n\u0085\u2028\u2029]*/)),

    comment: () => token(choice(seq('//', /[^\r\n\u0085\u2028\u2029]*/), seq('/*', /[^*]*\*+([^/*][^*]*\*+)*/, '/'))),
  },
});

/** @param {string} command */
function regionDirective(command) {
  return seq(preprocessor(command), optional(field('content', sym('preproc_arg'))), directiveEnd());
}

/** @param {string} command */
function argumentDirective(command) {
  return seq(preprocessor(command), optional(sym('preproc_arg')), directiveEnd());
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').GrammarSymbols<'_file_directive_spacing' | 'file_directive_name' | 'file_directive_value'>} $
 * @param {import('@willbooster/web-tree-sitter/dsl').Rule} kind
 * @param {string} separator
 * @param {string} extraField
 * @returns {import('@willbooster/web-tree-sitter/dsl').SeqRule}
 */
function fileDirectiveArguments($, kind, separator, extraField) {
  return seq(
    kind,
    optional(
      seq(
        $._file_directive_spacing,
        choice(
          seq(
            field('name', $.file_directive_name),
            optional(
              choice(
                seq(
                  optional($._file_directive_spacing),
                  token.immediate(prec(2, separator)),
                  optional($._file_directive_spacing),
                  optional(field('value', $.file_directive_value))
                ),
                seq(optional($._file_directive_spacing), field(extraField, $.file_directive_value))
              )
            )
          ),
          field('value', $.file_directive_value)
        )
      )
    )
  );
}

/**
 * Ends a directive line at a line break, or at the end of the input, which a file may reach without a final line break.
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').ChoiceRule}
 */
function directiveEnd() {
  return choice(directiveNewLine(), sym('_end_of_input'));
}

function directiveNewLine() {
  return sym('_directive_newline');
}

/**
 * @param {string} command
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').AliasRule}
 */
function preprocessor(command) {
  return alias(new RegExp('#[ \t]*' + command), '#' + command);
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').Rule} rule
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').SeqRule}
 */
function commaSep1(rule) {
  return seq(rule, repeat(seq(',', rule)));
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').Rule} rule
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').SeqRule}
 */
function commaSep2(rule) {
  return seq(rule, repeat1(seq(',', rule)));
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').Rule} rule
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').ChoiceRule}
 */
function commaSep(rule) {
  return optional(commaSep1(rule));
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').RuleOrLiteral} rule
 *
 * @param {import('@willbooster/web-tree-sitter/dsl').RuleOrLiteral} separator
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').SeqRule}
 */
function sep1(rule, separator) {
  return seq(rule, repeat(seq(separator, rule)));
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').RuleOrLiteral} rule
 *
 * @param {import('@willbooster/web-tree-sitter/dsl').RuleOrLiteral} separator
 *
 * @returns {import('@willbooster/web-tree-sitter/dsl').ChoiceRule}
 */
function sep(rule, separator) {
  return optional(sep1(rule, separator));
}

/**
 * A `..` that begins a collection or list-pattern element spreads the entire element (`[.. a ?? b]`). The token
 * outranks the range operator, which would otherwise take only the first operand (`(.. a) ?? b`).
 */
function elementSpread() {
  return alias(token(prec(1, '..')), '..');
}

function nullableQuestion() {
  return choice(
    prec.dynamic(-3, alias(sym('_nullable_question'), '?')),
    prec.dynamic(-5, alias(sym('_nullable_or_ternary_question'), '?'))
  );
}

/**
 * A comparison `<`. Where an identifier follows the `>` that could close type arguments, the scanner leaves the choice
 * to the parser with `_type_list_or_less_than`, which both readings accept.
 */
function lessThan() {
  return choice(alias(sym('_less_than'), '<'), alias(sym('_type_list_or_less_than'), '<'));
}

/**
 * Opens type parameters or type arguments. Where a comparison may follow instead, the scanner approximates the rule of
 * the C# compiler: it opens type arguments when they close with `>` followed by a token that the compiler prefers after
 * type arguments (§6.2.5), such as `(`, even where a comparison could also continue with it.
 */
function typeListOpen() {
  return alias(sym('_type_list_open'), '<');
}

/**
 * @param {import('@willbooster/web-tree-sitter/dsl').GrammarSymbols<'_parenthesized_pattern_with_designation' | 'and_pattern' | 'declaration_pattern' | 'discard' | 'list_pattern' | 'negated_pattern' | 'or_pattern' | 'parenthesized_pattern' | 'recursive_pattern' | 'relational_pattern' | 'type_pattern' | 'var_pattern'>} $
 */
function nonconstantPatterns($, combinators = true) {
  return [
    $.declaration_pattern,
    $.discard,
    $.recursive_pattern,
    $.var_pattern,
    ...(combinators ? [$.negated_pattern] : []),
    prec.dynamic(1, alias($._parenthesized_pattern_with_designation, $.recursive_pattern)),
    $.parenthesized_pattern,
    $.relational_pattern,
    ...(combinators ? [$.or_pattern, $.and_pattern] : []),
    $.list_pattern,
    $.type_pattern,
  ];
}

function assignmentOperator() {
  return choice('=', sym('assignment_operator'));
}

/**
 * A word that is a keyword only where the scanner finds that the next tokens call for one, and an ordinary identifier
 * elsewhere.
 *
 * @param {string} word
 */
function contextual(word) {
  return alias(sym(`_${word}_keyword`), word);
}

/**
 * An operator that the scanner reads, so that a state that accepts only a prefix of it, such as `=`, can accept it too.
 *
 * @param {keyof typeof OPERATORS} text
 */
function operator(text) {
  return alias(sym(OPERATORS[text]), text);
}
