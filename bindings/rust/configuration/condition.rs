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
    let value = (0..len)
        .try_fold(0, |n, _| {
            let digit = chars.next()?.to_digit(16)?;
            Some(n * 16 + digit)
        })
        .ok_or("Invalid symbol escape")?;
    char::from_u32(value).ok_or_else(|| "Invalid symbol character".into())
}

const INVALID: &str = "Invalid C# conditional expression";

// A word covers all assignments to six independent symbols per expression. Wider
// unresolved expressions stay possible in written views. Explicit selections use only constants.
pub(super) type Value = Option<(u64, [u32; 6])>;
pub(super) const ALL: Value = Some((u64::MAX, [0; 6]));
pub(super) const NONE: Value = Some((0, [0; 6]));

pub(super) fn invert(a: Value) -> Value {
    a.map(|(bits, ids)| (!bits, ids))
}

pub(super) fn intersect(a: Value, b: Value) -> Value {
    let ((mut bits, mut ids), (other_bits, other_ids)) = match (a, b) {
        (ALL, x) | (x, ALL) => return x,
        (NONE, _) | (_, NONE) => return NONE,
        _ => (a?, b?),
    };
    let mut columns = Vec::new();
    for id in other_ids.into_iter().take_while(|id| *id != 0) {
        let column = ids.iter().position(|&v| v == id || v == 0)?;
        ids[column] = id;
        columns.push(column);
    }
    for row in 0..64 {
        let other = columns
            .iter()
            .rev()
            .fold(0, |n, i| (n << 1) | ((row >> i) & 1));
        if other_bits & (1u64 << other) == 0 {
            bits &= !(1u64 << row);
        }
    }
    if bits == 0 { NONE } else { Some((bits, ids)) }
}

pub(super) fn union(a: Value, b: Value) -> Value {
    invert(intersect(invert(a), invert(b)))
}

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
            let n = 1 + usize::from(!operand && !input.starts_with(')'));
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
        "true" => ALL,
        "false" => NONE,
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
            let level = precedence(op);
            while ops.last().is_some_and(|top| precedence(top) >= level) {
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
    if op == "!" {
        values.push(invert(right));
        return Ok(());
    }
    let left = values.pop().ok_or(INVALID)?;
    let result = match op {
        "&&" => intersect(left, right),
        "||" => union(left, right),
        "==" | "!=" => {
            let same = union(
                intersect(left, right),
                intersect(invert(left), invert(right)),
            );
            if op == "==" { same } else { invert(same) }
        }
        _ => return Err(INVALID.into()),
    };
    values.push(result);
    Ok(())
}
