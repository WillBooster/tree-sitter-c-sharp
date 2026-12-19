//! C# source as written or selected with a set of external symbols.

mod condition;
mod lexical;
#[cfg(all(feature = "web", target_arch = "wasm32", target_os = "unknown"))]
mod web;
mod written;

use condition::{evaluate, symbol};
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
    /// Completed arms, including those in unfinished groups. See `ambiguous` for unresolved regions.
    pub written_branches: Vec<Branch<()>>,
    /// Written regions that need a build selection or more input.
    pub ambiguous: Vec<Range<usize>>,
    /// Names read while selecting a build, including file-local names.
    pub tested_symbols: HashSet<String>,
    /// Names read before an active local definition or undefinition overrides them.
    pub external_symbols: HashSet<String>,
}

#[derive(Debug)]
#[cfg_attr(
    all(feature = "web", target_arch = "wasm32", target_os = "unknown"),
    derive(serde::Serialize)
)]
pub struct Branch<Active = bool> {
    /// Index of the #if branch in the same group.
    pub group: usize,
    /// The original directive line, excluding its line ending.
    pub directive: Range<usize>,
    /// Original condition without the directive keyword or trailing line comment.
    pub condition: Option<Range<usize>>,
    /// Up to the start of the next alternative or closing directive.
    pub body: Range<usize>,
    pub active: Active,
}

struct Symbols {
    external: HashSet<String>,
    local: HashMap<String, bool>,
}

struct Group {
    parent_active: bool,
    taken: bool,
    branch: usize,
    first: usize,
}

/// Select a configuration, including a build with no external symbols.
pub fn project<'a>(source: &'a str, symbols: &[&str]) -> Result<Projection<'a>, String> {
    select(source, Some(symbols))
}

/// Pass `None` for the written file or `Some(&[])` for a build with no external definitions.
/// Parsing `&projection.view` retains the original UTF-8 byte positions in either case.
/// Use written_branches and ambiguous for ranges without selecting a build.
/// For exact branch ranges, pass `Some(symbols)`. A directive inside a comment
/// in one build can delimit a disabled region in another.
pub fn select<'a>(source: &'a str, symbols: Option<&[&str]>) -> Result<Projection<'a>, String> {
    let (mut projection, excluded) = scan(source, symbols)?;
    if let Some(excluded) = excluded {
        projection.view = SourceView::selected(source, excluded)
            .map_err(|index| format!("Invalid exclusion at index {index}"))?;
    }
    Ok(projection)
}

type Selection<'a> = (Projection<'a>, Option<Vec<Range<usize>>>);

fn scan<'a>(source: &'a str, symbols: Option<&[&str]>) -> Result<Selection<'a>, String> {
    let mut projection = Projection {
        view: SourceView::written(source),
        definitions: Vec::new(),
        branches: Vec::new(),
        written_branches: Vec::new(),
        ambiguous: Vec::new(),
        tested_symbols: HashSet::new(),
        external_symbols: HashSet::new(),
    };
    let Some(symbols) = symbols else {
        let map = written::Written::scan(source);
        projection.written_branches = map.branches;
        projection.ambiguous = map.ambiguous;
        return Ok((projection, None));
    };
    let external = symbols
        .iter()
        .map(|s| symbol(s))
        .collect::<Result<_, _>>()?;
    let mut defined = Symbols {
        external,
        local: HashMap::new(),
    };
    let mut groups = Vec::new();
    let mut lexical = LexicalState::default();
    let mut excluded = Vec::new();
    let mut active = true;
    let mut offset = 0;
    while offset < source.len() {
        let (line, end) = line_at(source, offset);
        let command =
            if !active || (lexical.in_code() && line.trim_start_matches(space).starts_with('#')) {
                directive(line)
            } else {
                lexical.consume(line);
                None
            };
        if let Some(command) = command {
            active = projection
                .process(&mut groups, &mut defined, active, offset..end, command)
                .map_err(|error| format!("{error} at byte {offset}"))?;
        }
        if !line.is_empty() {
            projection.record_line(
                &mut excluded,
                offset..offset + line.len(),
                active,
                command.map(|v| v.0),
            );
        }
        offset = end;
    }
    if !groups.is_empty() {
        return Err("Missing #endif".into());
    }
    Ok((projection, Some(excluded)))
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
        if matches!(kind, "define" | "undef") {
            if active {
                update(defined, kind, argument)?;
            }
            return Ok(active);
        }
        let index = self.branches.len();
        if kind == "if" {
            groups.push(Group {
                parent_active: active,
                taken: false,
                branch: index,
                first: index,
            });
        } else {
            let group = groups.last().ok_or_else(|| format!("Unexpected #{kind}"))?;
            self.branches[group.branch].body.end = range.start;
            if kind == "endif" {
                return Ok(groups.pop().unwrap().parent_active);
            }
            if self.branches[group.branch].condition.is_none() {
                return Err(format!("Unexpected #{kind} after #else"));
            }
        }
        let group = groups.last_mut().unwrap();
        group.branch = index;
        let selected = group.parent_active
            && !group.taken
            && (kind == "else" || self.condition(argument, defined)?);
        group.taken |= selected;
        self.branches.push(Branch::new(
            self.view.source(),
            group.first,
            range,
            (kind, argument),
            selected,
        ));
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
}

impl<Active> Branch<Active> {
    fn new(
        source: &str,
        group: usize,
        range: Range<usize>,
        (kind, argument): (&str, &str),
        active: Active,
    ) -> Self {
        let start = argument.as_ptr() as usize - source.as_ptr() as usize;
        let condition =
            (kind != "else").then_some(start..start + argument.trim_end_matches(space).len());
        Self {
            group,
            directive: range.start..range.start + line_at(source, range.start).0.len(),
            condition,
            body: range.end..source.len(),
            active,
        }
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

fn update(defined: &mut Symbols, kind: &str, argument: &str) -> Result<(), String> {
    let (token, trivia) = argument.split_once(separator).unwrap_or((argument, ""));
    if !trivia.trim_matches(space).is_empty() {
        return Err("Unexpected text after conditional symbol".into());
    }
    defined.local.insert(symbol(token)?, kind == "define");
    Ok(())
}

fn space(c: char) -> bool {
    separator(c) || c == '\u{feff}'
}

fn separator(c: char) -> bool {
    c.is_whitespace() || c == '\u{1a}'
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
        assert!(written.branches.is_empty());
        let [outer, inner, alternative] = written.written_branches.as_slice() else {
            panic!()
        };
        assert_eq!(&source[outer.directive.clone()], "#if DEBUG // note");
        assert_eq!(&source[outer.condition.clone().unwrap()], "DEBUG");
        assert_eq!(&source[inner.body.clone()], "💡\r\n");
        assert_eq!(&source[alternative.body.clone()], "class A {}\r\n");
        assert_eq!(alternative.group, outer.group);
        assert!(written.ambiguous.is_empty());
        let debug = project(source, &["DEBUG"]).unwrap();
        assert!(debug.tested_symbols.contains("TRACE"));
        let [first, nested, last] = debug.branches.as_slice() else {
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
        assert!(empty.branches[2].active);
        let offset = empty.view.code().find("class").unwrap();
        assert_eq!(offset, source.find("class").unwrap());
        assert_eq!(empty.view.line_index().point(offset).unwrap().row, 5);
    }

    #[test]
    fn editing_a_final_arm_keeps_completed_siblings_and_nested_groups() {
        let source = "#if A\na\n#else\n#if B\nb\n#else\nc\n#endif\n";
        let written = select(source, None).unwrap();
        let [first, nested, other] = written.written_branches.as_slice() else {
            panic!()
        };
        assert_eq!(&source[first.body.clone()], "a\n");
        assert_eq!(&source[nested.body.clone()], "b\n");
        assert_eq!(&source[other.body.clone()], "c\n");
        assert_eq!(other.group, 1);
        assert_eq!(
            written.ambiguous,
            [source.find("#else").unwrap()..source.len()]
        );
    }

    #[test]
    fn hidden_alternatives_leave_the_outer_group_intact() {
        let source =
            "#if A\n#if B\n/*\n#else\n/* */ class B {}\n#endif\n#else\nclass D {}\n#endif\n";
        let written = select(source, None).unwrap();
        let [first, second] = written.written_branches.as_slice() else {
            panic!()
        };
        assert_eq!(
            &source[first.body.clone()],
            &source[written.ambiguous[0].clone()]
        );
        assert_eq!(&source[second.body.clone()], "class D {}\n");
    }

    #[test]
    fn mixed_builds_can_change_an_enclosing_arm_end() {
        let source = "#if A\n#if C\n#elif B\n/*\n#if C\n// */\n#if C\n/*\n#endif\n// */\n#endif\n#if C\n#endif\n#endif\n/*\n#endif\n// */\n#if D\nafter\n#endif";
        let written = select(source, None).unwrap();
        let disputed = source.find("#elif B").unwrap();
        let end = |symbols: &[&str]| {
            project(source, symbols)
                .unwrap()
                .branches
                .into_iter()
                .find(|arm| arm.directive.start == disputed)
                .unwrap()
                .body
                .end
        };
        assert_ne!(end(&[]), end(&["A", "B"]));
        assert!(
            written
                .written_branches
                .iter()
                .all(|arm| arm.directive.start != disputed)
        );
        assert_eq!(
            &source[written.written_branches.last().unwrap().body.clone()],
            "after\n"
        );
    }

    #[test]
    fn commented_guards_keep_visible_nested_alternatives() {
        let source =
            "#if A\n/*\n#if B\n*/\n#if C\nx\n#else\ny\n#endif\n/*\n#endif\n*/\n#else\nz\n#endif\n";
        let written = select(source, None).unwrap();
        let [outer, first, second, other] = written.written_branches.as_slice() else {
            panic!()
        };
        assert_eq!(&source[first.body.clone()], "x\n");
        assert_eq!(&source[second.body.clone()], "y\n");
        assert_eq!(second.group, first.group);
        assert_ne!(outer.group, first.group);
        assert_eq!(other.group, outer.group);
    }

    #[test]
    fn commented_nested_groups_do_not_hide_their_enclosing_arms() {
        let source = "#if A\n#elif B\n/*\n#if OLD\n#endif\n*/\n#if NEXT\nx\n#endif\n#endif\n";
        let written = select(source, None).unwrap();
        let [_, middle, nested] = written.written_branches.as_slice() else {
            panic!()
        };
        assert_eq!(
            &source[middle.body.clone()],
            "/*\n#if OLD\n#endif\n*/\n#if NEXT\nx\n#endif\n"
        );
        assert_eq!(&source[nested.body.clone()], "x\n");
        assert_eq!(&source[written.ambiguous[0].clone()], "#if OLD\n#endif\n");
    }

    #[test]
    fn written_ranges_resume_when_the_disabled_reading_closes_inside_a_comment() {
        let prefix = "#if A\n/*\n#if B\n*/\n#endif\n/*\n#endif\n// */\n";
        let source = format!("{prefix}#if C\nclass C {{}}\n#endif\n");
        let written = select(&source, None).unwrap();
        assert_eq!(written.ambiguous, [0..prefix.len()]);
        assert_eq!(
            &source[written.written_branches[0].body.clone()],
            "class C {}\n"
        );
    }

    #[test]
    fn branch_boundaries_depend_on_the_selected_lexical_context() {
        let source = "#if A\n/*\n#endif\n#if false\n*/\n#endif\nclass Following {}";
        let written = select(source, None).unwrap();
        assert!(written.written_branches.is_empty());
        assert_eq!(written.ambiguous, [0..source.find("class").unwrap()]);
        let on = project(source, &["A"]).unwrap();
        let off = project(source, &[]).unwrap();
        assert_eq!(on.branches.len(), 1);
        assert_eq!(
            &source[on.branches[0].body.clone()],
            "/*\n#endif\n#if false\n*/\n"
        );
        assert_eq!(off.branches.len(), 2);
        assert_eq!(&source[off.branches[0].body.clone()], "/*\n");
        assert_eq!(&source[off.branches[1].body.clone()], "*/\n");
        for build in [on, off] {
            let mut parser = Parser::new();
            parser.set_language(&crate::LANGUAGE.into()).unwrap();
            let tree = parser.parse(&build.view).unwrap();
            assert!(!tree.root_node().has_error());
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
                .find(|b| b.active && b.body.contains(&start))
                .unwrap();
            assert!(source[branch.directive.clone()].starts_with("#"));
            assert_eq!(projection.view.code().len(), source.len());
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
        let projection = project(source, &[]).unwrap();
        assert_eq!(projection.branches.len(), 2);
        assert!(projection.view.code().contains("#if DEBUG"));
        assert!(projection.view.code().contains("var active"));
        assert!(!projection.view.code().contains("unfinished"));
        let open = "#if DEBUG\n/*";
        let written = select(open, None).unwrap();
        assert_eq!(written.ambiguous, [0..open.len()]);
        assert_eq!(written.view.code(), open);
        assert!(written.branches.is_empty());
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
