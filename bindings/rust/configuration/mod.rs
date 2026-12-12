//! C# source as written or selected with a set of external symbols.

mod condition;
mod lexical;
#[cfg(all(feature = "web", target_arch = "wasm32", target_os = "unknown"))]
mod web;

use condition::{ALL, NONE, Value, evaluate, intersect, invert, symbol, union};
use lexical::LexicalState;
use std::{
    collections::{HashMap, HashSet},
    ops::Range,
};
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
    parent: Value,
    remaining: Value,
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
    let written = symbols.is_none();
    let mut pending = Vec::new();
    let mut defined = symbols
        .unwrap_or_default()
        .iter()
        .map(|s| symbol(s).map(|name| (name, ALL)))
        .collect::<Result<_, _>>()?;
    let (mut lexical, mut groups) = (LexicalState::default(), Vec::new());
    let mut excluded = Vec::new();
    let (mut offset, mut active) = (0, ALL);
    while offset < source.len() {
        let (line, end) = line_at(source, offset);
        let recover = (written && !groups.is_empty()).then_some(&mut pending);
        let directive = read_line(&mut lexical, line, active, offset..end, recover);
        if let Some(command) = directive {
            active = match projection.process(
                &mut groups,
                &mut defined,
                written,
                active,
                offset..end,
                command,
            ) {
                Ok(value) => value,
                Err(_) if written => active,
                Err(error) => return Err(format!("{error} at byte {offset}")),
            };
        }
        if !written && !line.is_empty() {
            projection.record_line(
                &mut excluded,
                offset..offset + line.len(),
                active != NONE,
                directive.map(|v| v.0),
            );
        }
        offset = end;
    }
    // Only unfinished lexical contexts can hide directives that need recovery at EOF.
    for (range, command) in pending {
        let _ = projection.process(&mut groups, &mut defined, true, ALL, range, command);
    }
    if !written {
        if !groups.is_empty() {
            return Err("Missing #endif".into());
        }
        projection.view = SourceView::selected(source, excluded)
            .map_err(|index| format!("Invalid exclusion at index {index}"))?;
    }
    Ok(projection)
}

impl Projection<'_> {
    fn process(
        &mut self,
        groups: &mut Vec<Group>,
        defined: &mut HashMap<String, Value>,
        written: bool,
        active: Value,
        range: Range<usize>,
        (kind, argument): (&str, &str),
    ) -> Result<Value, String> {
        if matches!(kind, "define" | "undef") {
            update(defined, kind, argument, active, written)?;
            return Ok(active);
        }
        let index = self.branches.len();
        if kind == "if" {
            groups.push(Group {
                parent: active,
                remaining: active,
                branch: index,
                first: index,
            });
        } else {
            let group = groups
                .last_mut()
                .ok_or_else(|| format!("Unexpected #{kind}"))?;
            self.branches[group.branch].body.end = range.start;
            if kind == "endif" {
                return Ok(groups.pop().unwrap().parent);
            }
            if self.branches[group.branch].condition.is_none() {
                return Err(format!("Unexpected #{kind} after #else"));
            }
        }
        let group = groups.last_mut().unwrap();
        group.branch = index;
        let condition = if kind == "else" || (!written && group.remaining == NONE) {
            ALL
        } else {
            evaluate(argument, |name| {
                self.tested_symbols.insert(name.clone());
                resolve(defined, name, written)
            })
            .or_else(|e| if written { Ok(None) } else { Err(e) })?
        };
        let selected = intersect(group.remaining, condition);
        group.remaining = intersect(group.remaining, invert(condition));
        let chosen = (!written).then_some(selected == ALL);
        self.record_branch(group.first, range, (kind, argument), chosen);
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
        (kind, argument): (&str, &str),
        active: Option<bool>,
    ) {
        let source = self.view.source();
        let start = argument.as_ptr() as usize - source.as_ptr() as usize;
        let condition =
            (kind != "else").then_some(start..start + argument.trim_end_matches(space).len());
        self.branches.push(Branch {
            group,
            directive: range.start..range.start + line_at(source, range.start).0.len(),
            condition,
            body: range.end..source.len(),
            active,
        });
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
    let width = newline.len_utf8() + usize::from(text[i..].starts_with("\r\n"));
    (&text[..i], start + i + width)
}

fn resolve(defined: &mut HashMap<String, Value>, name: String, written: bool) -> Value {
    let id = Some((u64::MAX / 3, [defined.len() as u32 + 1, 0, 0, 0, 0, 0]));
    *defined
        .entry(name)
        .or_insert(if written { id } else { NONE })
}

fn update(
    defined: &mut HashMap<String, Value>,
    kind: &str,
    argument: &str,
    active: Value,
    written: bool,
) -> Result<(), String> {
    if active == NONE {
        return Ok(());
    }
    let (token, trivia) = argument.split_once(separator).unwrap_or((argument, ""));
    if !trivia.trim_matches(space).is_empty() {
        return Err("Unexpected text after conditional symbol".into());
    }
    let name = symbol(token)?;
    let old = resolve(defined, name.clone(), written);
    let value = match kind {
        "define" => union(old, active),
        _ => intersect(old, invert(active)),
    };
    defined.insert(name, value);
    Ok(())
}

fn space(c: char) -> bool {
    separator(c) || c == '\u{feff}'
}

fn separator(c: char) -> bool {
    c.is_whitespace() || c == '\u{1a}'
}

type Pending<'a> = Vec<(Range<usize>, (&'a str, &'a str))>;

fn read_line<'a>(
    lexical: &mut LexicalState,
    line: &'a str,
    active: Value,
    range: Range<usize>,
    pending: Option<&mut Pending<'a>>,
) -> Option<(&'a str, &'a str)> {
    if active == NONE || (lexical.in_code() && line.trim_start_matches(space).starts_with('#')) {
        return directive(line);
    }
    lexical.consume(line);
    if let Some(pending) = pending {
        if lexical.in_code() {
            pending.clear();
        } else {
            pending.extend(directive(line).map(|command| (range, command)));
        }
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
    let arg = rest
        .split_once("//")
        .map_or(rest, |v| v.0)
        .trim_start_matches(space);
    matches!(kind, "if" | "elif" | "else" | "endif" | "define" | "undef").then_some((kind, arg))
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
            let open = format!("#if DEBUG\n{text}\nclass Shared {{}}");
            let unclosed = select(&open, None).unwrap();
            assert_eq!(unclosed.branches.len(), 1);
            assert_eq!(unclosed.branches[0].body.end, open.len());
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
        for guard in [
            "#if DEBUG && false",
            "#if DEBUG && !DEBUG",
            "#if DEBUG\n#define LOCAL\n#endif\n#if DEBUG && !LOCAL",
            "#define DEBUG\n#if !DEBUG",
        ] {
            let disabled = format!("{guard}\n/*\n#endif\n/* comment */\nclass Following {{}}");
            let written = select(&disabled, None).unwrap();
            let body = written.branches.last().unwrap().body.clone();
            assert_eq!(&disabled[body], "/*\n");
        }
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
