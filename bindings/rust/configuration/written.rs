use super::{Branch, LexicalState, directive, line_at, space};
use std::ops::Range;

#[derive(Default)]
pub(super) struct Written {
    pub branches: Vec<Branch<()>>,
    pub ambiguous: Vec<Range<usize>>,
    open: Vec<usize>,
    lexical: LexicalState,
    opaque: LexicalState,
    opaque_depth: usize,
    hidden: Option<usize>,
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
        if let Some(start) = map.hidden {
            map.ambiguous.push(start..source.len());
        }
        if map.uncertain.is_some() {
            map.finish_region(source.len());
        } else if let Some(&first) = map.open.first() {
            map.mark_region(map.branches[first].directive.start..source.len());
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
        let marker = line.trim_start_matches(space).starts_with('#');
        let command =
            directive(line).filter(|(kind, _)| matches!(*kind, "if" | "elif" | "else" | "endif"));

        self.scan_opaque(line, marker, command.map(|(kind, _)| kind));
        if marker && self.lexical.in_code() {
            if let Some((kind, argument)) = command {
                if self.hidden.take().is_some() {
                    self.uncertain = self.open.first().copied();
                }
                self.boundary(source, extent.clone(), kind, argument);
            }
        } else {
            if let Some((kind, _)) = command {
                self.hidden_directive(kind, extent.clone());
            }
            self.lexical.consume(line);
        }
        if self.open.is_empty()
            && self.opaque_depth == 0
            && self.lexical.at_root()
            && self.opaque.at_root()
        {
            self.finish_region(extent.end);
        }
    }

    fn scan_opaque(&mut self, line: &str, marker: bool, kind: Option<&str>) {
        // Inside disabled text, comment and literal delimiters have no effect.
        if self.opaque_depth > 0 || (marker && self.opaque.in_code()) {
            match kind {
                Some("if") => self.opaque_depth += 1,
                Some("endif") => self.opaque_depth = self.opaque_depth.saturating_sub(1),
                _ => {}
            }
        } else {
            self.opaque.consume(line);
        }
    }

    fn hidden_directive(&mut self, kind: &str, extent: Range<usize>) {
        let Some(&outer) = self.open.first() else {
            return;
        };
        if self.uncertain.is_some() {
            return;
        }
        // A balanced hidden group does not change the surrounding arm's boundaries.
        if let Some(start) = self.hidden {
            if self.opaque_depth == self.open.len() {
                self.ambiguous.push(start..extent.end);
                self.hidden = None;
            }
        } else if kind == "if" {
            self.hidden = Some(extent.start);
        } else {
            self.uncertain = Some(outer);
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
            self.mark_region(self.branches[group].directive.start..end);
            self.branches.truncate(group);
        }
    }

    fn mark_region(&mut self, region: Range<usize>) {
        while self
            .ambiguous
            .last()
            .is_some_and(|span| span.start >= region.start)
        {
            self.ambiguous.pop();
        }
        self.ambiguous.push(region);
    }
}
