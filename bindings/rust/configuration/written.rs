use super::{Branch, LexicalState, directive, line_at, space};
use std::ops::Range;

#[derive(Default)]
pub(super) struct Written {
    pub branches: Vec<Branch<()>>,
    pub ambiguous: Vec<Range<usize>>,
    open: Vec<OpenArm>,
}

struct OpenArm {
    index: usize,
    extra: Option<usize>,
}

impl Written {
    pub fn scan(source: &str) -> Self {
        let mut map = Self::default();
        let mut lexical = LexicalState::default();
        let mut offset = 0;
        while offset < source.len() {
            let (line, end) = line_at(source, offset);
            if line.trim_start_matches(space).starts_with('#') {
                let command = directive(line)
                    .filter(|(kind, _)| matches!(*kind, "if" | "elif" | "else" | "endif"));
                if lexical.in_code() {
                    if let Some(command) = command {
                        map.boundary(source, offset..end, command);
                    }
                    offset = end;
                    continue;
                }
                // Disabled text can see directives inside comments or strings. A mixed
                // build may then pair later directives differently even at equal depth.
                if command.is_some()
                    && let Some(first) = map.open.first()
                {
                    let group = map.branches[first.index].group;
                    let start = map.branches[group].directive.start;
                    map.ambiguous.retain(|region| region.start < start);
                    map.ambiguous.push(start..source.len());
                    map.branches.truncate(group);
                    return map;
                }
            }
            lexical.consume(line);
            offset = end;
        }
        if !map.open.is_empty() {
            map.keep_completed(source.len());
        }
        map
    }

    fn boundary(&mut self, source: &str, extent: Range<usize>, command: (&str, &str)) {
        let index = self.branches.len();
        let group = if command.0 == "if" {
            index
        } else {
            let Some(mut previous) = self.open.pop() else {
                self.ambiguous.push(extent);
                return;
            };
            if let Some(extra) = previous.extra {
                if command.0 == "endif" {
                    self.ambiguous.truncate(extra + 1);
                    self.ambiguous[extra].end = extent.end;
                } else {
                    self.open.push(previous);
                }
                return;
            }
            let branch = &mut self.branches[previous.index];
            branch.body.end = extent.start;
            if command.0 == "endif" {
                return;
            }
            if branch.condition.is_none() {
                previous.extra = Some(self.ambiguous.len());
                self.ambiguous.push(extent.start..source.len());
                self.open.push(previous);
                return;
            }
            branch.group
        };
        self.open.push(OpenArm { index, extra: None });
        self.branches
            .push(Branch::new(source, group, extent, command, ()));
    }

    fn keep_completed(&mut self, end: usize) {
        let first = &self.open[0];
        if let Some(extra) = first.extra {
            self.ambiguous.truncate(extra + 1);
        } else {
            let start = self.branches[first.index].directive.start;
            self.ambiguous.retain(|region| region.start < start);
            self.ambiguous.push(start..end);
        }
        let mut open = self
            .open
            .drain(..)
            .filter(|arm| arm.extra.is_none())
            .map(|arm| arm.index)
            .peekable();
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
}
