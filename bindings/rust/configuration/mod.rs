//! A C# build configuration projected onto the original UTF-8 byte coordinates.

mod condition;
mod lexical;

use condition::{evaluate, symbol};
use lexical::LexicalState;
use std::{
    collections::{HashMap, HashSet},
    ops::Range,
};

#[derive(Debug)]
pub struct Projection<'a> {
    pub source: &'a str,
    pub code: String,
    /// Ordered, non-overlapping ranges replaced with whitespace, excluding line endings.
    pub excluded: Vec<Range<usize>>,
    /// Active #define and #undef lines to restore when compiling a projected program.
    pub definitions: Vec<Range<usize>>,
    pub branches: Vec<Branch>,
    /// Symbols read while selecting this view, including names defined in the file.
    pub tested_symbols: HashSet<String>,
    /// Names read before an active local definition or undefinition overrides them.
    pub external_symbols: HashSet<String>,
}

#[derive(Debug)]
pub struct Branch {
    /// The original #if, #elif or #else line, excluding its line ending.
    pub directive: Range<usize>,
    /// Up to the start of the next alternative or closing directive.
    pub body: Range<usize>,
    pub active: bool,
}

struct Symbols {
    external: HashSet<String>,
    local: HashMap<String, bool>,
}

struct Group {
    parent_active: bool,
    taken: bool,
    has_else: bool,
    branch: usize,
}

/// Select a configuration. An empty symbol set explicitly leaves all external symbols undefined.
/// Local definitions take effect in source order. The input is never modified.
// code-gauge-allow functionCognitiveComplexity -- A single source pass keeps active definitions, lexical context and masked offsets in sync.
pub fn project<'a>(source: &'a str, symbols: &[&str]) -> Result<Projection<'a>, String> {
    let external = symbols
        .iter()
        .map(|name| symbol(name))
        .collect::<Result<HashSet<_>, _>>()?;
    let mut defined = Symbols {
        external,
        local: HashMap::new(),
    };
    let mut projection = Projection {
        source,
        code: String::with_capacity(source.len()),
        excluded: Vec::new(),
        definitions: Vec::new(),
        branches: Vec::new(),
        tested_symbols: HashSet::new(),
        external_symbols: HashSet::new(),
    };
    let mut lexical = LexicalState::default();
    let mut groups = Vec::new();
    let mut active = true;
    let mut offset = 0;
    while offset < source.len() {
        let (line, end) = line_at(source, offset);
        let directive = (!active || lexical.in_code())
            .then(|| conditional(line))
            .flatten();
        if let Some(command) = directive {
            active = projection
                .process(&mut groups, &mut defined, active, offset..end, command)
                .map_err(|error| format!("{error} at byte {offset}"))?;
        } else if active && !(lexical.in_code() && line.trim_start_matches(space).starts_with('#'))
        {
            lexical.consume(line);
        }
        let body_end = offset + line.len();
        if active && matches!(directive, Some(("define" | "undef", _))) {
            projection.definitions.push(offset..body_end);
        }
        if (!active || directive.is_some()) && !line.is_empty() {
            projection.excluded.push(offset..body_end);
            projection.code.extend(std::iter::repeat_n(' ', line.len()));
        } else {
            projection.code.push_str(line);
        }
        projection.code.push_str(&source[body_end..end]);
        offset = end;
    }
    if !groups.is_empty() {
        return Err("Missing #endif".into());
    }
    Ok(projection)
}

impl Projection<'_> {
    fn process(
        &mut self,
        groups: &mut Vec<Group>,
        defined: &mut Symbols,
        active: bool,
        range: Range<usize>,
        (kind, argument): (&str, &str),
    ) -> Result<bool, String> {
        let index = self.branches.len();
        let selected = match kind {
            "define" | "undef" => {
                if active {
                    defined
                        .local
                        .insert(definition_name(argument)?, kind == "define");
                }
                return Ok(active);
            }
            "if" => {
                let selected = active && self.condition(argument, defined)?;
                groups.push(Group {
                    parent_active: active,
                    taken: selected,
                    has_else: false,
                    branch: index,
                });
                selected
            }
            _ => {
                let group = groups
                    .last_mut()
                    .ok_or_else(|| format!("Unexpected #{kind}"))?;
                self.branches[group.branch].body.end = range.start;
                if kind == "endif" {
                    return Ok(groups.pop().unwrap().parent_active);
                }
                if group.has_else {
                    return Err(format!("Unexpected #{kind} after #else"));
                }
                group.has_else = kind == "else";
                let selected = group.parent_active
                    && !group.taken
                    && (group.has_else || self.condition(argument, defined)?);
                group.taken |= selected;
                group.branch = index;
                selected
            }
        };
        self.branches.push(Branch {
            directive: range.start..range.start + line_at(self.source, range.start).0.len(),
            body: range.end..range.end,
            active: selected,
        });
        Ok(selected)
    }
    fn condition(&mut self, argument: &str, defined: &Symbols) -> Result<bool, String> {
        evaluate(argument, |name| {
            let value = defined.local.get(&name).copied().unwrap_or_else(|| {
                self.external_symbols.insert(name.clone());
                defined.external.contains(&name)
            });
            self.tested_symbols.insert(name);
            value
        })
    }
}

fn line_at(source: &str, start: usize) -> (&str, usize) {
    let text = &source[start..];
    let Some((i, newline)) = text
        .char_indices()
        .find(|(_, c)| matches!(c, '\n' | '\r' | '\u{85}' | '\u{2028}' | '\u{2029}'))
    else {
        return (text, source.len());
    };
    let width = if text[i..].starts_with("\r\n") {
        2
    } else {
        newline.len_utf8()
    };
    (&text[..i], start + i + width)
}

fn definition_name(argument: &str) -> Result<String, String> {
    let (token, trivia) = argument.split_once(separator).unwrap_or((argument, ""));
    if !trivia.trim_matches(space).is_empty() {
        return Err("Unexpected text after conditional symbol".into());
    }
    symbol(token)
}

fn space(c: char) -> bool {
    separator(c) || c == '\u{feff}'
}

fn separator(c: char) -> bool {
    c.is_whitespace() || c == '\u{1a}'
}

fn conditional(line: &str) -> Option<(&str, &str)> {
    let tail = line
        .trim_start_matches(space)
        .strip_prefix('#')?
        .trim_start_matches(space);
    let len = tail.bytes().take_while(u8::is_ascii_lowercase).count();
    let (kind, rest) = tail.split_at(len);
    if rest.starts_with(|c: char| c.is_alphanumeric() || c == '_') {
        return None;
    }
    matches!(kind, "if" | "elif" | "else" | "endif" | "define" | "undef").then(|| {
        (
            kind,
            rest.split_once("//")
                .map_or(rest, |v| v.0)
                .trim_start_matches(space),
        )
    })
}

#[cfg(test)]
mod tests {
    use super::project;
    use tree_sitter::Parser;

    #[test]
    fn selected_statements_retain_original_positions() {
        let source = concat!(
            "#define LOCAL\r\n#undef OLD\r\n#if OLD\r\n🦀\r\n",
            "#elif LOCAL && (!TRACE || DEBUG != true)\r\n",
            "int result = 1;\r\n#else\r\n#if TRACE\r\nint result = 2;\r\n#endif\r\n#endif\r\n",
            "System.Console.Write(result);\r\n",
        );
        let mut parser = Parser::new();
        parser.set_language(&crate::LANGUAGE.into()).unwrap();
        for (symbols, expected) in [(&["OLD"][..], "1"), (&["TRACE", "DEBUG"][..], "2")] {
            let view = project(source, symbols).unwrap();
            let tree = parser.parse(&view.code).unwrap();
            let root = tree.root_node();
            assert!(!root.has_error(), "{}", root.to_sexp());
            let start = source.find(expected).unwrap();
            let value = root
                .named_descendant_for_byte_range(start, start + 1)
                .unwrap();
            assert_eq!(value.kind(), "integer_literal");
            assert_eq!(&source[value.byte_range()], expected);
            let branch = view
                .branches
                .iter()
                .find(|b| b.active && b.body.contains(&start))
                .unwrap();
            assert!(source[branch.directive.clone()].starts_with("#"));
            assert_eq!(view.code.len(), source.len());
        }
    }

    #[test]
    fn external_reads_follow_the_selected_path() {
        let source = "#if A\n#define B\n#undef A\n#endif\n#if A || B\nint x;\n#endif\n";
        let selected = project(source, &["A"]).unwrap();
        assert!(selected.tested_symbols.contains("B"));
        assert_eq!(selected.external_symbols, ["A".into()].into());
        let other = project(source, &[]).unwrap();
        assert_eq!(other.external_symbols, ["A".into(), "B".into()].into());
    }

    #[test]
    fn opaque_active_text_and_disabled_source_have_different_lexical_rules() {
        let source = r####"var s = $"""
            #if DEBUG
            {42}
            #endif
            """;
/*
#else
*/
#if OFF
@"unfinished
#else
var active = true;
#endif"####;
        let view = project(source, &[]).unwrap();
        assert_eq!(view.branches.len(), 2);
        assert!(view.code.contains("#if DEBUG"));
        assert!(view.code.contains("var active"));
        assert!(!view.code.contains("unfinished"));
        assert!(project("#if DEBUG\n", &[]).is_err());
    }

    #[test]
    fn format_text_does_not_start_comments() {
        for value in [
            r#"$"{System.DateTime.Today:yyyy/MM/*dd}""#,
            r#"$"{(true ? 1 : 2):0//0}""#,
            r####"$$"""{{1:0/*0}}""""####,
        ] {
            let source = format!(
                "System.Console.WriteLine({value});\n#if DEBUG\nSystem.Console.WriteLine(\"debug\");\n#else\nSystem.Console.WriteLine(\"release\");\n#endif\n"
            );
            let view = project(&source, &["DEBUG"]).unwrap();
            assert!(view.code.contains(value));
            assert!(!view.code.contains("release"));
            assert_eq!(view.branches.len(), 2);
        }
    }

    #[test]
    fn parser_sees_only_selected_code_after_unicode_directives() {
        let source = "#define false\u{feff} \u{feff}\t// keep\n#undef true\u{feff}\n#define \\u0066alse\n#undef \\u0074rue\n#define f\u{200c}alse\n# \u{feff}if !DE\u{feff}BUG\n#define OTHER\n#else\n#\u{2003}define\u{2003}LO\u{feff}CAL \u{feff}\n#endif\n#if \u{feff}LOCAL && \\u0074rue && !\\u0066alse\nclass A {}\n#endif\n";
        let view = project(source, &["DEBUG"]).unwrap();
        let mut parser = Parser::new();
        parser.set_language(&crate::LANGUAGE.into()).unwrap();
        assert!(!parser.parse(&view.code).unwrap().root_node().has_error());
        assert_eq!(view.code.trim(), "class A {}");
        assert_eq!(
            &source[view.definitions.last().unwrap().clone()],
            "#\u{2003}define\u{2003}LO\u{feff}CAL \u{feff}"
        );
    }
}
