use unicode_general_category::{GeneralCategory::*, get_general_category};

pub(super) fn symbol(text: &str) -> Result<String, String> {
    if matches!(text, "true" | "false") {
        return Err("Expected a conditional symbol".into());
    }
    decode(text)
}

fn decode(text: &str) -> Result<String, String> {
    let mut name = String::new();
    let mut chars = text.chars();
    while let Some(mut c) = chars.next() {
        if c == '\\' {
            c = unicode_escape(&mut chars)?;
        }
        match get_general_category(c) {
            UppercaseLetter | LowercaseLetter | TitlecaseLetter | ModifierLetter | OtherLetter
            | LetterNumber => (),
            _ if c == '_' => (),
            DecimalNumber | ConnectorPunctuation | NonspacingMark | SpacingMark
                if !name.is_empty() =>
            {
                ()
            }
            Format if !name.is_empty() => continue,
            _ => return Err("Invalid conditional symbol".into()),
        }
        name.push(c);
    }
    if name.is_empty() {
        return Err("Expected a conditional symbol".into());
    }
    Ok(name)
}

fn unicode_escape(chars: &mut std::str::Chars<'_>) -> Result<char, String> {
    let len = match chars.next() {
        Some('u') => 4,
        Some('U') => 8,
        _ => return Err("Invalid symbol escape".into()),
    };
    let mut value = 0;
    for _ in 0..len {
        value = value * 16
            + chars
                .next()
                .and_then(|c| c.to_digit(16))
                .ok_or("Invalid symbol escape")?;
    }
    char::from_u32(value).ok_or_else(|| "Invalid symbol character".into())
}

const INVALID: &str = "Invalid C# conditional expression";

type Value = Option<bool>;

pub(super) fn evaluate(
    mut input: &str,
    mut defined: impl FnMut(String) -> Value,
) -> Result<Value, String> {
    let mut values = Vec::new();
    let mut ops = Vec::new();
    let mut operand = true;
    while !input.is_empty() {
        if operand && !input.starts_with(['!', '(']) {
            let (value, tail) = read_operand(input, &mut defined)?;
            values.push(value);
            input = tail;
            operand = false;
        } else {
            let n = if operand || input.starts_with(')') {
                1
            } else {
                2
            };
            let op = input.get(..n).ok_or(INVALID)?;
            operator(&mut values, &mut ops, op)?;
            operand = op != ")";
            input = &input[n..];
        }
        input = input.trim_start_matches(super::space);
    }
    if operand {
        return Err(INVALID.into());
    }
    while let Some(op) = ops.pop() {
        apply(&mut values, op)?;
    }
    values.pop().ok_or(INVALID.into())
}

fn read_operand<'a>(
    input: &'a str,
    defined: impl FnOnce(String) -> Value,
) -> Result<(Value, &'a str), String> {
    let n = input
        .find(|c: char| super::separator(c) || "()!=&|".contains(c))
        .unwrap_or(input.len());
    let (name, tail) = input.split_at(n);
    let name = decode(name)?;
    let value = match name.as_str() {
        "true" => Some(true),
        "false" => Some(false),
        _ => defined(name),
    };
    Ok((value, tail))
}

fn operator<'a>(
    values: &mut Vec<Value>,
    ops: &mut Vec<&'a str>,
    op: &'a str,
) -> Result<(), String> {
    match op {
        ")" => loop {
            let top = ops.pop().ok_or(INVALID)?;
            if top == "(" {
                return Ok(());
            }
            apply(values, top)?;
        },
        "!" | "(" => (),
        "==" | "!=" | "&&" | "||" => {
            while ops
                .last()
                .is_some_and(|top| precedence(top) >= precedence(op))
            {
                apply(values, ops.pop().unwrap())?;
            }
        }
        _ => return Err(INVALID.into()),
    }
    ops.push(op);
    Ok(())
}

fn precedence(op: &str) -> u8 {
    match op {
        "!" => 4,
        "==" | "!=" => 3,
        "&&" => 2,
        "||" => 1,
        _ => 0,
    }
}

fn apply(values: &mut Vec<Value>, op: &str) -> Result<(), String> {
    let right = values.pop().ok_or(INVALID)?;
    let result = if op == "!" {
        right.map(|v| !v)
    } else {
        let left = values.pop().ok_or(INVALID)?;
        match op {
            "==" => left.zip(right).map(|(a, b)| a == b),
            "!=" => left.zip(right).map(|(a, b)| a != b),
            "&&" if [left, right].contains(&Some(false)) => Some(false),
            "||" if [left, right].contains(&Some(true)) => Some(true),
            "&&" | "||" => left.and(right),
            _ => return Err(INVALID.into()),
        }
    };
    values.push(result);
    Ok(())
}
