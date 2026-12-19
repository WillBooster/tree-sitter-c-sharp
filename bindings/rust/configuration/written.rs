use super::{Branch, LexicalState, directive, line_at, space};
use std::ops::Range;

#[derive(Default)]
pub(super) struct Written {
    pub branches: Vec<Branch<()>>,
    pub ambiguous: Vec<Range<usize>>,
    open: Vec<usize>,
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
                    && let Some(&first) = map.open.first()
                {
                    let group = map.branches[first].group;
                    map.ambiguous
                        .push(map.branches[group].directive.start..source.len());
                    map.branches.truncate(group);
                    return map;
                }
            }
            lexical.consume(line);
            offset = end;
        }
        if let Some(&first) = map.open.first() {
            map.ambiguous
                .push(map.branches[first].directive.start..source.len());
            map.keep_completed();
        }
        map
    }

    fn boundary(&mut self, source: &str, extent: Range<usize>, command: (&str, &str)) {
        let index = self.branches.len();
        let group = if command.0 == "if" {
            index
        } else {
            let Some(previous) = self.open.pop() else {
                self.ambiguous.push(extent);
                return;
            };
            let branch = &mut self.branches[previous];
            branch.body.end = extent.start;
            if command.0 == "endif" {
                return;
            }
            branch.group
        };
        self.open.push(index);
        self.branches
            .push(Branch::new(source, group, extent, command, ()));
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
}
