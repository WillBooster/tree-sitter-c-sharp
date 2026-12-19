use super::{Branch, LexicalState, directive, line_at, space};
use std::ops::Range;

#[derive(Default)]
pub(super) struct Written {
    pub branches: Vec<Branch<()>>,
    pub ambiguous: Vec<Range<usize>>,
}

#[derive(Default)]
struct Reading {
    lexical: LexicalState,
    open: Vec<usize>,
}

#[derive(Default)]
struct Arms {
    entries: Vec<Arm>,
    split: usize,
}

struct Arm {
    branch: Branch<()>,
    closing: usize,
    complete: bool,
    valid: bool,
}

impl Written {
    pub fn scan(source: &str) -> Self {
        let mut code = Reading::default();
        let mut opaque = Reading::default();
        let mut arms = Arms::default();
        let mut offset = 0;
        let mut pending = None;
        while offset < source.len() {
            let (line, end) = line_at(source, offset);
            let marker = line.trim_start_matches(space).starts_with('#');
            let visible = code.marker(line, marker, false);
            let disabled = opaque.marker(line, marker, true);
            if (visible || disabled)
                && let Some(command @ ("if" | "elif" | "else" | "endif", _)) = directive(line)
            {
                let previous = [
                    code.boundary(visible, command.0, arms.entries.len()),
                    opaque.boundary(disabled, command.0, arms.entries.len()),
                ];
                arms.record(source, offset..end, command, previous, visible && disabled);
                if code.open.is_empty() && opaque.open.is_empty() && visible != disabled {
                    pending = previous[0].or(previous[1]).or(pending);
                }
            }
            if code.lexical.at_root()
                && opaque.lexical.at_root()
                && let Some(index) = pending.take()
            {
                arms.entries[index].closing = end;
            }
            offset = end;
        }
        for index in code.open.into_iter().chain(opaque.open).chain(pending) {
            arms.entries[index].closing = source.len();
        }
        Self::collect(arms.entries)
    }

    fn collect(arms: Vec<Arm>) -> Self {
        let mut map = Self::default();
        let mut indices = Vec::with_capacity(arms.len());
        for mut arm in arms {
            let index = indices.len();
            let group = if arm.branch.group == index {
                Some(map.branches.len())
            } else {
                indices[arm.branch.group]
            };
            if let Some(group) = group.filter(|_| arm.valid && arm.complete) {
                indices.push(Some(map.branches.len()));
                arm.branch.group = group;
                map.branches.push(arm.branch);
            } else {
                indices.push(None);
                let start = arm.branch.directive.start;
                if let Some(last) = map.ambiguous.last_mut()
                    && last.end >= start
                {
                    last.end = last.end.max(arm.closing);
                } else {
                    map.ambiguous.push(start..arm.closing);
                }
            }
        }
        map
    }
}

impl Reading {
    fn marker(&mut self, line: &str, marker: bool, disabled: bool) -> bool {
        // Disabled text recognizes directives even inside comments and multiline literals.
        if disabled && !self.open.is_empty() {
            return marker;
        }
        if marker && self.lexical.in_code() {
            return true;
        }
        self.lexical.consume(line);
        false
    }

    fn boundary(&mut self, seen: bool, kind: &str, index: usize) -> Option<usize> {
        if !seen {
            return None;
        }
        let previous = if kind == "if" {
            None
        } else {
            Some(self.open.pop()?)
        };
        if kind != "endif" {
            self.open.push(index);
        }
        previous
    }
}

impl Arms {
    fn record(
        &mut self,
        source: &str,
        extent: Range<usize>,
        command: (&str, &str),
        previous: [Option<usize>; 2],
        shared: bool,
    ) {
        let arms = &mut self.entries;
        // A mixed build can pair a later marker differently even after the
        // two extreme readings regain equal depth. Invalidate open ancestors
        // with one cutoff instead of walking the stacks at each disagreement.
        let openings = previous.map(|arm| {
            arm.map(|i| arms[i].branch.group)
                .filter(|&opening| arms[opening].valid)
        });
        if command.0 == "endif" && openings[0] != openings[1] {
            self.split = arms.len();
        }
        let kind = command.0;
        let agreed = shared && previous[0] == previous[1];
        let index = arms.len();
        let mut group = index;
        let mut valid = agreed && kind == "if";
        for i in previous
            .into_iter()
            .take(if agreed { 1 } else { 2 })
            .flatten()
        {
            let prior = &mut arms[i];
            prior.branch.body.end = extent.start;
            prior.closing = if kind == "endif" {
                extent.end
            } else {
                extent.start
            };
            prior.complete = agreed && i >= self.split;
            group = prior.branch.group;
            valid = agreed && prior.branch.condition.is_some() && prior.valid;
        }
        if kind != "endif" || previous == [None; 2] {
            arms.push(Arm {
                branch: Branch::new(source, group, extent.clone(), command, ()),
                closing: extent.end,
                complete: false,
                valid,
            });
        }
    }
}
