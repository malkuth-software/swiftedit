// The highlight layer over stxlib::syntax: the language registry (SwiftEdit's
// names over STXlib's languages), the tokens SwiftEdit's theme languages get,
// and incremental re-lexing (every edit must leave exactly the line states and
// tokens a full lex of the new text gives). STXlib's own tests cover each
// language's lexing in detail.
#include "highlight/highlighter.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace hl = swiftedit::highlight;

void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}

// stxlib::syntax::TokenKind's names, in its order.
constexpr std::array<const char *, hl::token_kind_count> kind_names{
    "plain",       "comment",  "documentation", "string",   "character", "number",   "keyword",
    "control",     "type",     "constant",      "function", "macro",     "directive", "attribute",
    "property",    "label",    "operator",      "punct",    "ident",     "invalid",  "regex",
    "variable",    "tag",      "selector",      "color"};

// Every token of `text` as "kind:bytes" joined by single spaces.
std::string describe(const hl::DocumentHighlighter &highlighter, std::string_view text) {
    std::vector<hl::Token> tokens{};
    highlighter.tokens_in(text, {hl::ByteOffset{}, hl::ByteOffset{text.size()}}, tokens);
    std::string result{};
    for (const hl::Token &token : tokens) {
        if (!result.empty())
            result += ' ';
        result += kind_names[static_cast<std::size_t>(token.kind)];
        result += ':';
        result += text.substr(token.range.start.value, token.range.length());
    }
    return result;
}

std::string lex(const hl::Language &language, std::string_view text) {
    hl::DocumentHighlighter highlighter(language);
    highlighter.reset(text);
    const std::string result = describe(highlighter, text);
    return result;
}

void expect_tokens(const hl::Language &language, std::string_view text, std::string_view expected,
                   const char *message) {
    const std::string actual = lex(language, text);
    if (actual != expected) {
        std::cerr << "expected: " << expected << "\nactual:   " << actual << '\n';
        throw std::runtime_error(message);
    }
}

void registry_tests() {
    check(hl::language_for_file_name("dark.THEME.CSS").name() == "css",
          "A .css file name selects the theme sheet language regardless of case");
    check(hl::language_for_file_name("settings.form").name() == "form" &&
              hl::language_for_file_name("settings.form").syntax() == stxlib::syntax::Language::xml,
          "A .form file name selects the form document language, lexed as XML");
    check(hl::language_for_file_name("toggle-pill.CONTROL").name() == "control",
          "A .control file name selects the composite control language");
    check(hl::language_for_file_name("main.cpp").name() == "cpp" &&
              hl::language_for_file_name("icon.svg").name() == "xml",
          "Other extensions STXlib knows select its languages");
    check(hl::language_for_file_name("notes.txt").name() == "plain" &&
              hl::language_for_file_name("").name() == "plain",
          "Other file names select plain text");
    check(hl::language_named("css-inline").name() == "css-inline" &&
              hl::language_named("css-inline").syntax() == stxlib::syntax::Language::css &&
              hl::language_named("cobol").name() == "plain",
          "Languages are found by name, with plain text as the fallback");
    check(hl::language_named("c++").name() == "cpp" && hl::language_named("scss").name() == "css" &&
              hl::language_named("svg").name() == "xml",
          "STXlib's other names find the registry's language under STXlib's name");
    check(hl::language_named("form").display_name() == "Form document (XML)" &&
              hl::language_named("cpp").display_name() == "C++",
          "Display names are SwiftEdit's for its languages and STXlib's for the rest");
    check(hl::language_named("css").outlined() && hl::language_named("css-inline").outlined() &&
              !hl::language_named("form").outlined() && !hl::language_named("cpp").outlined(),
          "Only the CSS languages are outlined");
    const std::span<const hl::Language *const> languages = hl::registered_languages();
    check(languages.size() == 22U && (*languages[0]).name() == "plain" && (*languages[1]).name() == "css" &&
              (*languages[4]).name() == "css-inline" && (*languages[21]).name() == "html",
          "The registry lists plain text, the theme languages, then STXlib's");
    for (const hl::Language *language : languages)
        check(&hl::language_named((*language).name()) == language, "Every registered language is found by its name");
    expect_tokens(hl::language_named("plain"), "a { b: c; }", "", "Plain text has no tokens");
}

void theme_sheet_tests() {
    const hl::Language &css = hl::language_named("css");
    expect_tokens(css, ":root { ink-on-paper: #1d3557 on #ffffff; }",
                  "selector::root punct:{ property:ink-on-paper punct:: color:#1d3557 constant:on "
                  "color:#ffffff punct:; punct:}",
                  "A colour role pair reads as two colours joined by the constant on");
    expect_tokens(css, ".status { color: role(ink-on-paper); font-size: 15px; }",
                  "selector:.status punct:{ property:color punct:: function:role punct:( "
                  "ident:ink-on-paper punct:) punct:; property:font-size punct:: number:15px "
                  "punct:; punct:}",
                  "Functions, identifiers and dimensions in values");
    expect_tokens(css, "a { --lift: 0.6; scale: var(--lift, 1) !important; }",
                  "tag:a punct:{ variable:--lift punct:: number:0.6 punct:; property:scale punct:: "
                  "function:var punct:( variable:--lift punct:, number:1 punct:) keyword:!important "
                  "punct:; punct:}",
                  "Custom properties are variables; !important is a keyword");
    expect_tokens(css, "/* palette */\nlabel { /* one\nline\ntwo */ color: red }",
                  "comment:/* palette */ tag:label punct:{ comment:/* one comment:line "
                  "comment:two */ property:color punct:: ident:red punct:}",
                  "A comment spans lines through the line state");
    // An inline style lexes as CSS: at the top level a statement that ends in
    // `;` is a declaration.
    expect_tokens(hl::language_named("css-inline"), "--lift: 0.6; opacity: 0.9;",
                  "variable:--lift punct:: number:0.6 punct:; property:opacity punct:: number:0.9 punct:;",
                  "An inline style's declarations");
}

void form_document_tests() {
    const hl::Language &form = hl::language_named("form");
    expect_tokens(form, "<!-- one\ntwo -->\n<label id=\"a\" text=\"line\nnext\"/>",
                  "comment:<!-- one comment:two --> punct:< tag:label property:id operator:= selector:\"a\" "
                  "property:text operator:= string:\"line string:next\" punct:/>",
                  "Comments and quoted values continue across lines; an id's value is a stable ID");
    expect_tokens(hl::language_named("control"), "<part id='face' grid=\"id\"/>",
                  "punct:< tag:part property:id operator:= selector:'face' property:grid operator:= string:\"id\" punct:/>",
                  "A control document marks its stable IDs too");
    expect_tokens(hl::language_named("xml"), "<a id=\"x\"/>",
                  "punct:< tag:a property:id operator:= string:\"x\" punct:/>",
                  "Plain XML has no stable IDs");
    expect_tokens(hl::language_named("control"), "<description>On &#38; off</description>",
                  "punct:< tag:description punct:> constant:&#38; punct:</ tag:description punct:>",
                  "A control document's text is plain, with its references marked");
}

// The line structure and every line's entry state and tokens.
std::string snapshot(const hl::DocumentHighlighter &highlighter, std::string_view text) {
    std::string result = describe(highlighter, text);
    for (std::size_t line = 0U; line < highlighter.line_count(); ++line) {
        const hl::LineIndex index{line};
        result += '|';
        result += std::to_string(highlighter.line_start(index).value);
        result += ',';
        result += std::to_string(highlighter.line_end(text, index).value);
        result += ',';
        result += std::to_string(highlighter.line_entry_state(index).value);
    }
    return result;
}

// A deterministic generator, so a failure reproduces.
struct Generator final {
    std::uint64_t state{0x9E3779B97F4A7C15ULL};
    std::size_t below(std::size_t bound) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const std::size_t result = bound == 0U ? 0U : static_cast<std::size_t>((state >> 33U) % bound);
        return result;
    }
};

void incremental_tests() {
    const std::string seed =
        "/* sheet */\n:root { ink: #102030 on #ffffff; }\r\n.status { color: role(ink); }\r"
        "@media (prefers-color-scheme: dark) {\n  button::part(face) { opacity: 0.9 }\n}\n"
        "a { content: \"x\\\ny\"; }\n";
    constexpr std::array<std::string_view, 14U> pieces{
        "/*", "*/", "{", "}", "\n", "\r", "\r\n", "\"", "\\", "a: b;", "@media x {", " ",
        "#fff", "button"};
    const std::array<const hl::Language *, 4U> languages{&hl::language_named("css"), &hl::language_named("form"),
                                                         &hl::language_named("css-inline"),
                                                         &hl::language_named("cpp")};
    for (const hl::Language *language : languages) {
        Generator generator{};
        std::string text = seed;
        hl::DocumentHighlighter incremental(*language);
        incremental.reset(text);
        for (int round = 0; round < 600; ++round) {
            const std::size_t start = generator.below(text.size() + 1U);
            const std::size_t removed = generator.below(std::min<std::size_t>(6U, text.size() - start) + 1U);
            const std::string_view piece = generator.below(3U) == 0U ? std::string_view{}
                                                                     : pieces[generator.below(pieces.size())];
            text.replace(start, removed, piece);
            const hl::TextEdit edit{hl::ByteOffset{start}, removed, piece.size()};
            const hl::ByteRange changed = incremental.apply_edit(text, edit);
            check(changed.start.value <= start && changed.end.value <= text.size(),
                  "The changed range starts at or before the edit");
            hl::DocumentHighlighter full(*language);
            full.reset(text);
            if (snapshot(incremental, text) != snapshot(full, text)) {
                std::cerr << "round " << round << " language " << (*language).name() << '\n';
                throw std::runtime_error("An edit leaves the tokens a full lex gives");
            }
        }
    }

    // A keystroke in a large document lexes a line or two, not the document.
    std::string large{};
    for (int rule = 0; rule < 1000; ++rule)
        large += ".rule { color: #102030; }\n";
    hl::DocumentHighlighter highlighter(hl::language_named("css"));
    highlighter.reset(large);
    check(highlighter.line_count() == 1001U, "Each rule is a line, plus the empty last line");
    const std::size_t inside = large.find("color", 500U * 26U);
    large.insert(inside, "x");
    static_cast<void>(highlighter.apply_edit(large, hl::TextEdit{hl::ByteOffset{inside}, 0U, 1U}));
    check(highlighter.counters().last_update_lines <= 2U, "A keystroke lexes at most two lines");
    // Typing a word, one byte at a time, lexes a line or two each time and
    // keeps every line's tokens what a full lex gives.
    for (std::size_t typed = 0U; typed < 5U; ++typed) {
        large.insert(inside + typed, "y");
        static_cast<void>(highlighter.apply_edit(large, hl::TextEdit{hl::ByteOffset{inside + typed}, 0U, 1U}));
        check(highlighter.counters().last_update_lines <= 2U, "Each typed byte lexes at most two lines");
    }
    large.erase(inside, 5U);
    static_cast<void>(highlighter.apply_edit(large, hl::TextEdit{hl::ByteOffset{inside}, 5U, 0U}));
    std::vector<hl::Token> window{};
    highlighter.tokens_in(large, {hl::ByteOffset{inside}, hl::ByteOffset{inside + 6U}}, window);
    check(window.size() == 1U && window[0].kind == hl::TokenKind::property &&
              window[0].range.start.value == inside && window[0].range.length() == 7U,
          "Tokens are lexed on demand for the window asked about");
    // Opening a comment re-lexes to the end; closing it converges again.
    large.insert(inside, "/*");
    static_cast<void>(highlighter.apply_edit(large, hl::TextEdit{hl::ByteOffset{inside}, 0U, 2U}));
    check(highlighter.counters().last_update_lines > 400U, "An open comment re-lexes the rest");
    large.erase(inside, 2U);
    static_cast<void>(highlighter.apply_edit(large, hl::TextEdit{hl::ByteOffset{inside}, 2U, 0U}));
    hl::DocumentHighlighter full(hl::language_named("css"));
    full.reset(large);
    check(snapshot(highlighter, large) == snapshot(full, large), "Removing the comment restores the tokens");

    bool refused = false;
    try {
        static_cast<void>(highlighter.apply_edit(large, hl::TextEdit{hl::ByteOffset{3U}, 1U, 0U}));
    } catch (const std::invalid_argument &) {
        refused = true;
    }
    check(refused && snapshot(highlighter, large) == snapshot(full, large),
          "An edit that does not fit the sizes is refused and changes nothing");
}

void position_tests() {
    const std::string text = "a\r\nb\rc\n\xC3\xA9x { y: z }";
    hl::DocumentHighlighter highlighter(hl::language_named("css"));
    highlighter.reset(text);
    check(highlighter.line_count() == 4U, "LF, CR and CRLF each end a line");
    check(highlighter.line_start(hl::LineIndex{3U}).value == 7U &&
              highlighter.line_end(text, hl::LineIndex{0U}).value == 1U,
          "Line ends exclude terminators");
    const hl::ByteOffset by_scalar =
        highlighter.offset_at(text, hl::SourcePosition{4U, 2U}, hl::ColumnUnit::unicode_scalar);
    const hl::ByteOffset by_byte =
        highlighter.offset_at(text, hl::SourcePosition{4U, 2U}, hl::ColumnUnit::utf8_byte);
    check(by_scalar.value == 9U && by_byte.value == 8U, "Columns count scalars or bytes");
    check(highlighter.offset_at(text, hl::SourcePosition{9U, 1U}, hl::ColumnUnit::utf8_byte).value ==
              text.size(),
          "A line past the last gives the end");
    const hl::SourcePosition position = highlighter.position_of(text, hl::ByteOffset{9U});
    check(position.line == 4U && position.column == 3U, "Offsets map back to 1-based byte columns");
    const hl::Token token = highlighter.token_at(text, hl::ByteOffset{13U});
    check(token.kind == hl::TokenKind::property && token.range.start.value == 13U,
          "The token at an offset");
    const hl::Token gap = highlighter.token_at(text, hl::ByteOffset{12U});
    check(gap.kind == hl::TokenKind::plain && gap.range.start.value == 12U && gap.range.end.value == 13U,
          "A gap between tokens is a plain token");
    std::vector<hl::LineToken> line{};
    highlighter.line_tokens(text, hl::LineIndex{3U}, line);
    check(line.size() == 6U && line[2].column == 6U && line[2].length == 1U && line[2].kind == hl::TokenKind::property,
          "A line's tokens have line-relative columns");
    bool stale = false;
    try {
        static_cast<void>(highlighter.token_at("short", hl::ByteOffset{0U}));
    } catch (const std::invalid_argument &) {
        stale = true;
    }
    check(stale, "A text that is not the highlighted text is refused");
}

} // namespace

int main() {
    try {
        registry_tests();
        theme_sheet_tests();
        form_document_tests();
        incremental_tests();
        position_tests();
        std::cout << "Highlight tests passed\n";
        return 0;
    } catch (const std::exception &failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
