//! Track multiline lexical contexts only in selected text. Disabled text need not tokenize at all.

#[derive(Default)]
pub(super) struct LexicalState(Vec<Context>);

#[derive(Clone, Copy)]
enum Context {
    Comment,
    Text {
        quotes: usize,
        dollars: usize,
        verbatim: bool,
    },
    Expression(usize),
    Group,
    Format(usize),
}

impl LexicalState {
    pub(super) fn in_code(&self) -> bool {
        matches!(
            self.0.last(),
            None | Some(Context::Expression(_) | Context::Group)
        )
    }

    pub(super) fn consume(&mut self, line: &str) {
        let mut bytes = line.as_bytes();
        while !bytes.is_empty() {
            let n = match self.0.last().copied() {
                Some(Context::Comment) => {
                    let Some(end) = bytes.windows(2).position(|pair| pair == b"*/") else {
                        return;
                    };
                    self.0.pop();
                    end + 2
                }
                Some(Context::Format(n)) => {
                    if closes(bytes, n) {
                        self.0.pop();
                        n
                    } else {
                        1
                    }
                }
                Some(Context::Text {
                    quotes,
                    dollars,
                    verbatim,
                }) => self.text(bytes, quotes, dollars, verbatim),
                context => self.code(bytes, context),
            };
            bytes = &bytes[n..];
        }
    }

    fn code(&mut self, bytes: &[u8], context: Option<Context>) -> usize {
        match bytes {
            [b'/', b'/', ..] => bytes.len(),
            [b'/', b'*', ..] => {
                self.0.push(Context::Comment);
                2
            }
            [b'\'', rest @ ..] => quoted(rest, b'\'') + 1,
            [b'{' | b'(' | b'[', ..] if context.is_some() => {
                self.0.push(Context::Group);
                1
            }
            [b'}' | b')' | b']', ..] if matches!(context, Some(Context::Group)) => {
                self.0.pop();
                1
            }
            [b':', ..] => {
                if let Some(Context::Expression(n)) = context {
                    self.0.pop();
                    self.0.push(Context::Format(n));
                }
                1
            }
            [b'}', ..] => {
                if let Some(Context::Expression(n)) = context
                    && closes(bytes, n)
                {
                    self.0.pop();
                    return n;
                }
                1
            }
            [b'@' | b'$' | b'"', ..] => self.open(bytes),
            _ => 1,
        }
    }

    fn open(&mut self, bytes: &[u8]) -> usize {
        let prefix = usize::from(bytes.starts_with(b"@"));
        let dollars = run(&bytes[prefix..], b'$');
        let mut n = prefix + dollars;
        if bytes.get(n) == Some(&b'@') {
            n += 1;
        }
        let verbatim = n > dollars;
        let width = run(&bytes[n..], b'"');
        if width == 0 {
            return n;
        }
        if !verbatim && width < 3 && dollars == 0 {
            return n + 1 + quoted(&bytes[n + 1..], b'"');
        }
        let quotes = if verbatim || width < 3 { 1 } else { width };
        self.0.push(Context::Text {
            quotes,
            dollars,
            verbatim,
        });
        n + quotes
    }

    fn text(&mut self, bytes: &[u8], quotes: usize, dollars: usize, verbatim: bool) -> usize {
        match bytes[0] {
            b'"' if verbatim && bytes.starts_with(b"\"\"") => 2,
            b'"' => {
                let n = run(bytes, b'"');
                if n >= quotes {
                    self.0.pop();
                    return quotes;
                }
                n
            }
            b'\\' if quotes == 1 && !verbatim => bytes.len().min(2),
            b'{' if dollars > 0 => {
                let n = run(bytes, b'{');
                if if quotes == 1 {
                    n % 2 == 1
                } else {
                    n >= dollars
                } {
                    self.0.push(Context::Expression(dollars));
                }
                n
            }
            _ => 1,
        }
    }
}

fn closes(bytes: &[u8], width: usize) -> bool {
    bytes
        .get(..width)
        .is_some_and(|tail| tail.iter().all(|&b| b == b'}'))
}

fn run(bytes: &[u8], byte: u8) -> usize {
    bytes.iter().take_while(|&&b| b == byte).count()
}

fn quoted(bytes: &[u8], delimiter: u8) -> usize {
    let mut escape = false;
    for (i, &b) in bytes.iter().enumerate() {
        if b == delimiter && !escape {
            return i + 1;
        }
        escape = !escape && b == b'\\';
    }
    bytes.len()
}
