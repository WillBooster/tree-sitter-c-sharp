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
//! The parser uses WillBooster ABI `0x57420016`, which upstream's `tree-sitter` crate and pre-`56.0.0` WillBooster runtimes reject.
//! Use `willbooster-tree-sitter` in the range `>=56.0.0, <59.0.0`. Tests and fuzzing use 57.0.1.
//!
//! [`Parser`]: https://docs.rs/willbooster-tree-sitter/57.0.1/tree_sitter/struct.Parser.html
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
            0x5742_0016,
            "Check the minimum Rust and npm runtime versions against the generated ABI"
        );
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
