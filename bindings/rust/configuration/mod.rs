//! C# source as written or selected with a set of external symbols.

mod condition;
mod lexical;
#[cfg(all(feature = "web", target_arch = "wasm32", target_os = "unknown"))]
mod web;

use condition::{evaluate, symbol};
use lexical::LexicalState;
use std::{collections::HashSet, ops::Range};
use tree_sitter::SourceView;

#[derive(Debug)]
pub struct Projection<'a> {
    pub view: SourceView<'a>,
    /// Active #define and #undef lines to restore when compiling a selected program.
    pub definitions: Vec<Range<usize>>,
    pub branches: Vec<Branch>,
    /// Names read during selection, including local definitions. In a written
    /// view, collect candidates from every condition, including skipped arms.
    pub tested_symbols: HashSet<String>,
}

#[derive(Debug)]
#[cfg_attr(
    all(feature = "web", target_arch = "wasm32", target_os = "unknown"),
    derive(serde::Serialize)
)]
pub struct Branch {
    /// Index of the #if branch in the same group.
    pub group: usize,
    /// The original directive line, excluding its line ending.
    pub directive: Range<usize>,
    /// Original condition without the directive keyword or trailing line comment.
    pub condition: Option<Range<usize>>,
    /// Up to the start of the next alternative or closing directive.
    pub body: Range<usize>,
    /// Unspecified for a written view, including literal conditions.
    pub active: Option<bool>,
}

struct Group {
    parent_active: bool,
    taken: bool,
    has_else: bool,
    branch: usize,
    first: usize,
}

/// Select a configuration, including a build with no external symbols.
pub fn project<'a>(source: &'a str, symbols: &[&str]) -> Result<Projection<'a>, String> {
    select(source, Some(symbols))
}

/// Pass `None` for the written file or `Some(&[])` for a build with no external definitions.
/// Parsing `&projection.view` retains the original UTF-8 byte positions in either case.
/// Written views tolerate unmatched directives. Open branches extend to EOF.
pub fn select<'a>(source: &'a str, symbols: Option<&[&str]>) -> Result<Projection<'a>, String> {
    let mut projection = Projection {
        view: SourceView::written(source),
        definitions: Vec::new(),
        branches: Vec::new(),
        tested_symbols: HashSet::new(),
    };
    let Some(symbols) = symbols else {
        projection.read_written(source);
        return Ok(projection);
    };
    let mut defined = symbols
        .iter()
        .map(|name| symbol(name))
        .collect::<Result<HashSet<_>, _>>()?;
    let mut lexical = LexicalState::default();
    let mut groups = Vec::new();
    let mut excluded = Vec::new();
    let mut active = true;
    let mut offset = 0;
    while offset < source.len() {
        let (line, end) = line_at(source, offset);
        let directive = read_line(&mut lexical, line, active);
        if let Some(command) = directive {
            active = projection
                .process(
                    &mut groups,
                    Some(&mut defined),
                    active,
                    offset..end,
                    command,
                )
                .map_err(|error| format!("{error} at byte {offset}"))?;
        }
        if !line.is_empty() {
            projection.record_line(
                &mut excluded,
                offset..offset + line.len(),
                active,
                directive.map(|v| v.0),
            );
        }
        offset = end;
    }
    if !groups.is_empty() {
        return Err("Missing #endif".into());
    }
    projection.view = SourceView::selected(source, excluded)
        .map_err(|index| format!("Invalid exclusion at index {index}"))?;
    Ok(projection)
}

impl Projection<'_> {
    fn read_written(&mut self, source: &str) {
        let mut lexical = LexicalState::default();
        let mut groups = Vec::new();
        let mut pending = Vec::new();
        let mut possible = true;
        let mut offset = 0;
        while offset < source.len() {
            let (line, end) = line_at(source, offset);
            if !lexical.in_code() {
                if let Some(command) = directive(line) {
                    pending.push((offset..end, command));
                }
                lexical.consume(line);
                if lexical.in_code() {
                    pending.clear();
                }
            } else if let Some(command) = read_line(&mut lexical, line, possible) {
                possible = self
                    .process(&mut groups, None, possible, offset..end, command)
                    .unwrap_or(possible);
            }
            offset = end;
        }
        // An unfinished comment or literal in disabled text need not have a closing delimiter.
        for (range, command) in pending {
            let _ = self.process(&mut groups, None, true, range, command);
        }
    }

    fn process(
        &mut self,
        groups: &mut Vec<Group>,
        defined: Option<&mut HashSet<String>>,
        active: bool,
        range: Range<usize>,
        (kind, argument): (&str, &str),
    ) -> Result<bool, String> {
        let index = self.branches.len();
        let selected = match kind {
            "define" | "undef" => {
                if let Some(defined) = defined.filter(|_| active) {
                    update_symbol(defined, kind, argument)?;
                }
                return Ok(active);
            }
            "if" => {
                let condition = self.condition(active, argument, defined.as_deref())?;
                groups.push(Group {
                    parent_active: active,
                    taken: condition == Some(true),
                    has_else: false,
                    branch: index,
                    first: index,
                });
                condition != Some(false)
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
                let eligible = group.parent_active && !group.taken;
                let condition = if group.has_else {
                    Some(eligible)
                } else {
                    self.condition(eligible, argument, defined.as_deref())?
                };
                group.taken |= condition == Some(true);
                group.branch = index;
                condition != Some(false)
            }
        };
        self.record_branch(
            groups.last().unwrap().first,
            range,
            kind,
            argument,
            defined.map(|_| selected),
        );
        Ok(selected)
    }

    fn record_line(
        &mut self,
        excluded: &mut Vec<Range<usize>>,
        extent: Range<usize>,
        active: bool,
        directive: Option<&str>,
    ) {
        if active && matches!(directive, Some("define" | "undef")) {
            self.definitions.push(extent.clone());
        }
        if !active || directive.is_some() {
            excluded.push(extent);
        }
    }

    fn record_branch(
        &mut self,
        group: usize,
        range: Range<usize>,
        kind: &str,
        argument: &str,
        active: Option<bool>,
    ) {
        let source = self.view.source();
        let condition = (kind != "else").then(|| {
            let start = argument.as_ptr() as usize - source.as_ptr() as usize;
            start..start + argument.trim_end_matches(space).len()
        });
        self.branches.push(Branch {
            group,
            directive: range.start..range.start + line_at(source, range.start).0.len(),
            condition,
            body: range.end..source.len(),
            active,
        });
    }

    fn condition(
        &mut self,
        eligible: bool,
        argument: &str,
        defined: Option<&HashSet<String>>,
    ) -> Result<Option<bool>, String> {
        if !eligible && defined.is_some() {
            return Ok(Some(false));
        }
        let mut unknown = false;
        let result = evaluate(argument, |name| {
            unknown |= defined.is_none();
            let value = defined.is_some_and(|names| names.contains(&name));
            self.tested_symbols.insert(name);
            value
        });
        if defined.is_some() {
            return result.map(Some);
        }
        // Only a definitely disabled arm may contain arbitrary text, including unmatched delimiters.
        Ok(if !eligible {
            Some(false)
        } else if unknown {
            None
        } else {
            result.ok()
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

fn update_symbol(defined: &mut HashSet<String>, kind: &str, argument: &str) -> Result<(), String> {
    let (token, trivia) = argument.split_once(separator).unwrap_or((argument, ""));
    if !trivia.trim_matches(space).is_empty() {
        return Err("Unexpected text after conditional symbol".into());
    }
    let name = symbol(token)?;
    if kind == "define" {
        defined.insert(name);
    } else {
        defined.remove(&name);
    }
    Ok(())
}

fn space(c: char) -> bool {
    separator(c) || c == '\u{feff}'
}

fn separator(c: char) -> bool {
    c.is_whitespace() || c == '\u{1a}'
}

fn read_line<'a>(
    lexical: &mut LexicalState,
    line: &'a str,
    active: bool,
) -> Option<(&'a str, &'a str)> {
    if (!active || lexical.in_code()) && line.trim_start_matches(space).starts_with('#') {
        return directive(line);
    }
    if active {
        lexical.consume(line);
    }
    None
}

fn directive(line: &str) -> Option<(&str, &str)> {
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
    use super::{project, select};
    use tree_sitter::Parser;

    #[test]
    fn written_arms_round_trip_without_choosing_a_build() {
        let source =
            "#if DEBUG // note\r\n#if TRACE\r\n💡\r\n#endif\r\n#else\r\nclass A {}\r\n#endif";
        let written = select(source, None).unwrap();
        assert_eq!(written.view.code(), source);
        assert!(written.view.excluded().is_none());
        assert!(written.branches.iter().all(|arm| arm.active.is_none()));
        assert!(written.tested_symbols.contains("TRACE"));
        let [first, nested, last] = written.branches.as_slice() else {
            panic!()
        };
        assert_eq!(&source[first.condition.clone().unwrap()], "DEBUG");
        assert_eq!(&source[nested.body.clone()], "💡\r\n");
        assert_eq!(first.group, last.group);
        assert_ne!(first.group, nested.group);
        assert!(last.condition.is_none());

        let empty = select(source, Some(&[])).unwrap();
        assert_eq!(empty.view.source(), source);
        assert_eq!(empty.view.code().trim(), "class A {}");
        assert_eq!(empty.branches[2].active, Some(true));
        let offset = empty.view.code().find("class").unwrap();
        assert_eq!(offset, source.find("class").unwrap());
        assert_eq!(empty.view.line_index().point(offset).unwrap().row, 5);
    }

    #[test]
    fn written_alternatives_end_outside_comments_and_literals() {
        for text in ["/*\n#if FAKE\n*/", "@\"\n#endif\n\"", "/*"] {
            let source = format!("#if DEBUG\n#else\n{text}\n#endif\nclass Shared {{}}");
            let written = select(&source, None).unwrap();
            assert_eq!(written.branches.len(), 2);
            assert_eq!(
                &source[written.branches[1].body.clone()],
                format!("{text}\n")
            );
            assert!(!written.tested_symbols.contains("FAKE"));
        }
    }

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
            let projection = project(source, symbols).unwrap();
            let tree = parser.parse(&projection.view).unwrap();
            let root = tree.root_node();
            assert!(!root.has_error(), "{}", root.to_sexp());
            let start = source.find(expected).unwrap();
            let value = root
                .named_descendant_for_byte_range(start, start + 1)
                .unwrap();
            assert_eq!(value.kind(), "integer_literal");
            assert_eq!(&source[value.byte_range()], expected);
            let branch = projection
                .branches
                .iter()
                .find(|b| b.active == Some(true) && b.body.contains(&start))
                .unwrap();
            assert!(source[branch.directive.clone()].starts_with("#"));
            assert_eq!(projection.view.code().len(), source.len());
        }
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
        let projection = project(source, &[]).unwrap();
        assert_eq!(projection.branches.len(), 2);
        assert!(projection.view.code().contains("#if DEBUG"));
        assert!(projection.view.code().contains("var active"));
        assert!(!projection.view.code().contains("unfinished"));
        let disabled = "#if false\n/*\n#endif\n/* comment */\nclass Following {}";
        let written = select(disabled, None).unwrap();
        assert_eq!(&disabled[written.branches[0].body.clone()], "/*\n");
        let open = "#if DEBUG\n/*";
        let written = select(open, None).unwrap();
        assert_eq!(written.view.code(), open);
        assert_eq!(&open[written.branches[0].body.clone()], "/*");
        assert!(project(open, &[]).is_err());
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
            let projection = project(&source, &["DEBUG"]).unwrap();
            assert!(projection.view.code().contains(value));
            assert!(!projection.view.code().contains("release"));
            assert_eq!(projection.branches.len(), 2);
        }
    }

    #[test]
    fn parser_sees_only_selected_code_after_unicode_directives() {
        let source = "#define false\u{feff} \u{feff}\t// keep\n#undef true\u{feff}\n#define \\u0066alse\n#undef \\u0074rue\n#define f\u{200c}alse\n# \u{feff}if !DE\u{feff}BUG\n#define OTHER\n#else\n#\u{2003}define\u{2003}LO\u{feff}CAL \u{feff}\n#endif\n#if \u{feff}LOCAL && \\u0074rue && !\\u0066alse\nclass A {}\n#endif\n";
        let projection = project(source, &["DEBUG"]).unwrap();
        let mut parser = Parser::new();
        parser.set_language(&crate::LANGUAGE.into()).unwrap();
        assert!(
            !parser
                .parse(&projection.view)
                .unwrap()
                .root_node()
                .has_error()
        );
        assert_eq!(projection.view.code().trim(), "class A {}");
        assert_eq!(
            &source[projection.definitions.last().unwrap().clone()],
            "#\u{2003}define\u{2003}LO\u{feff}CAL \u{feff}"
        );
    }
}
