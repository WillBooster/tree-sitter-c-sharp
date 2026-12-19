use super::{Branch, LexicalState, directive, line_at, space};
use std::ops::Range;

#[derive(Default)]
pub(super) struct Written {
    pub branches: Vec<Branch<()>>,
    pub ambiguous: Vec<Range<usize>>,
    open: Vec<usize>,
    lexical: LexicalState,
    opaque_depth: usize,
    uncertain: Option<usize>,
}

impl Written {
    pub fn scan(source: &str) -> Self {
        let mut map = Self::default();
        let mut offset = 0;
        while offset < source.len() {
            let (line, end) = line_at(source, offset);
            map.line(source, line, offset..end);
            offset = end;
        }
        if map.uncertain.is_some() {
            map.finish_region(source.len());
        } else if let Some(&first) = map.open.first() {
            map.ambiguous
                .push(map.branches[first].directive.start..source.len());
            map.keep_completed();
        }
        map
    }

    fn keep_completed(&mut self) {
        let mut open = self.open.drain(..).peekable();
        let mut indices = Vec::with_capacity(self.branches.len());
        let mut kept = 0;
        self.branches.retain_mut(|branch| {
            let index = indices.len();
            indices.push(kept);
            if open.next_if_eq(&index).is_some() {
                return false;
            }
            branch.group = indices[branch.group];
            kept += 1;
            true
        });
    }

    fn line(&mut self, source: &str, line: &str, extent: Range<usize>) {
        let code = self.lexical.in_code();
        if !line.trim_start_matches(space).starts_with('#')
            || (!code && self.open.is_empty() && self.uncertain.is_none())
        {
            self.lexical.consume(line);
            return;
        }
        if let Some((kind @ ("if" | "elif" | "else" | "endif"), argument)) = directive(line) {
            // Disabled text recognizes directives even inside a comment or multiline literal.
            match kind {
                "if" => self.opaque_depth += 1,
                "endif" => self.opaque_depth = self.opaque_depth.saturating_sub(1),
                _ => {}
            }
            if code {
                let end = extent.end;
                self.boundary(source, extent, kind, argument);
                if self.open.is_empty() && self.opaque_depth == 0 {
                    self.finish_region(end);
                }
            } else if let Some(&first) = self.open.first() {
                self.uncertain.get_or_insert(first);
            }
        }
        if !code {
            self.lexical.consume(line);
        }
    }

    fn boundary(&mut self, source: &str, extent: Range<usize>, kind: &str, argument: &str) {
        let index = self.branches.len();
        let mut group = index;
        if kind != "if" {
            let Some(previous) = self.open.pop() else {
                if self.uncertain.is_none() {
                    self.ambiguous.push(extent);
                }
                return;
            };
            let branch = &mut self.branches[previous];
            branch.body.end = extent.start;
            group = branch.group;
            if kind == "endif" {
                return;
            }
            if branch.condition.is_none() {
                self.uncertain
                    .get_or_insert(self.open.first().copied().unwrap_or(group));
            }
        }
        self.open.push(index);
        self.branches
            .push(Branch::new(source, group, extent, (kind, argument), ()));
    }

    fn finish_region(&mut self, end: usize) {
        if let Some(index) = self.uncertain.take() {
            let group = self.branches[index].group;
            self.ambiguous
                .push(self.branches[group].directive.start..end);
            self.branches.truncate(group);
        }
    }
}
