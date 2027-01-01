//! This crate provides C# language support for the [tree-sitter] parsing library.
//!
//! Typically, you will use the [`LANGUAGE`] constant to add this language to a
//! tree-sitter [`Parser`], and then use the parser to parse some code:
//!
//! ```
//! let code = "class Program {\n    static void Main() => System.Console.WriteLine(\"Hello\");\n}\n";
//! let mut parser = tree_sitter::Parser::new();
//! let language = tree_sitter_c_sharp::LANGUAGE;
//! parser
//!     .set_language(&language.into())
//!     .expect("Error loading C# parser");
//! let tree = parser.parse(code).unwrap();
//! assert!(!tree.root_node().has_error());
//! ```
//!
//! The parser uses WillBooster ABI `0x57420019` and requires `willbooster-tree-sitter`
//! in the range `>=63.0.0, <64.0.0`. Tests and fuzzing use 63.0.0.
//!
//! [`Parser`]: https://docs.rs/willbooster-tree-sitter/63.0.0/tree_sitter/struct.Parser.html
//! [tree-sitter]: https://tree-sitter.github.io/

pub mod configuration;

use tree_sitter_language::LanguageFn;

unsafe extern "C" {
    fn tree_sitter_c_sharp() -> *const ();
}

/// The tree-sitter [`LanguageFn`] for this grammar.
pub const LANGUAGE: LanguageFn = unsafe { LanguageFn::from_raw(tree_sitter_c_sharp) };

/// The content of the [`node-types.json`] file for this grammar.
///
/// [`node-types.json`]: https://tree-sitter.github.io/tree-sitter/using-parsers/6-static-node-types
pub const NODE_TYPES: &str = include_str!("../../src/node-types.json");

#[cfg(test)]
mod tests {
    use tree_sitter::Parser;

    #[test]
    fn generated_abi_matches_the_documented_version() {
        assert_eq!(
            tree_sitter::Language::from(super::LANGUAGE).abi_version(),
            0x5742_0019,
            "Check the minimum Rust and npm runtime versions against the generated ABI"
        );
    }

    #[test]
    fn line_comment_keeps_non_utf8_bytes_until_the_line_break() {
        let mut parser = Parser::new();
        parser.set_language(&super::LANGUAGE.into()).unwrap();
        let code = b"// don\x92t\r\nclass C {}";
        let tree = parser.parse(code).unwrap();
        let root = tree.root_node();
        assert!(!root.has_error());
        let comment = root.named_child(0).unwrap();
        assert_eq!(comment.kind(), "comment");
        assert_eq!(&code[comment.byte_range()], b"// don\x92t");
        assert_eq!(root.named_child(1).unwrap().kind(), "class_declaration");
    }

    #[test]
    fn comments_during_recovery_keep_the_next_class_at_file_scope() {
        let mut parser = Parser::new();
        parser.set_language(&super::LANGUAGE.into()).unwrap();
        for comment in ["// if (open) {", "/*\n if (open) {\n*/"] {
            let prefix = "class A { void F() { ) ";
            let code = format!("{prefix}{comment}\n}} }}\nclass B {{}}");
            let tree = parser.parse(&code).unwrap();
            let root = tree.root_node();
            let node = root
                .named_descendant_for_byte_range(prefix.len(), prefix.len() + comment.len())
                .unwrap();
            assert_eq!(node.kind(), "comment");
            let next = root.named_child(1).unwrap();
            assert_eq!(next.kind(), "class_declaration");
            assert_eq!(&code[next.byte_range()], "class B {}");
        }
    }

    // The input was captured by `tree-sitter fuzz` with TREE_SITTER_SEED=1133.
    #[test]
    fn test_parsing_var_as_an_implicit_type_after_an_error_on_a_preceding_line() {
        let code = concat!(
            "4 & \n",
            "//var a = newj9F7nu o2B7QPecedence\n",
            "var a = new object() is null as Object;\n",
            "var b = true == 1 as int? is int;\n",
        );
        let var_b = code.find("var b").unwrap();
        let mut parser = Parser::new();
        parser
            .set_language(&super::LANGUAGE.into())
            .expect("Error loading C# parser");
        let tree = parser.parse(code).unwrap();
        assert_eq!(
            tree.root_node()
                .named_descendant_for_byte_range(var_b, var_b + 3)
                .unwrap()
                .kind(),
            "implicit_type"
        );
    }
}
