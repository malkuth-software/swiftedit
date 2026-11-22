#pragma once
// A document's highlighting, kept current under edits, over
// stxlib::syntax::Document.
//
// The document keeps each line's start and the lexer state the line is
// entered in; it keeps no tokens. An edit re-lexes from the line before the
// edit until a line after it is entered in the state it had before, and every
// later line only has its start shifted, so a typical keystroke lexes one or
// two lines whatever the document's size; an edit that opens a comment
// re-lexes to the comment's end. Tokens are lexed on demand from the line's
// entry state, only for the lines asked about (tokens_in, token_at,
// line_tokens): a painter lexes exactly the lines it draws.
//
// The highlighter does not keep the text. Each call that needs it borrows the
// caller's current text for the call; the caller keeps that text and the
// highlighter in step (every change of the text is one apply_edit, or a
// reset). One execution context owns a highlighter.
#include "highlight_types.hpp"
#include "language.hpp"
#include <string_view>
#include <vector>

namespace swiftedit::highlight {

// A place in a document as a person or a compiler reports it: both counting
// from 1. A diagnostic's column may count bytes or Unicode scalar values.
struct SourcePosition final {
    std::uint32_t line{1U};
    std::uint32_t column{1U};
    friend constexpr bool operator==(SourcePosition left, SourcePosition right) noexcept {
        return left.line == right.line && left.column == right.column;
    }
};

enum class ColumnUnit : std::uint8_t {
    utf8_byte,     // column 1 + n is the n-th byte of the line
    unicode_scalar // column 1 + n is the n-th scalar value of the line
};

// Work counters, for tests and the instrumentation panel.
struct HighlightCounters final {
    std::uint64_t resets{};
    std::uint64_t edits{};
    std::uint64_t lines_lexed{};          // states found, over the highlighter's life
    std::uint64_t last_update_lines{};    // states found by the last reset or edit
    friend constexpr bool operator==(const HighlightCounters &left,
                                     const HighlightCounters &right) noexcept {
        return left.resets == right.resets && left.edits == right.edits &&
               left.lines_lexed == right.lines_lexed &&
               left.last_update_lines == right.last_update_lines;
    }
};

class DocumentHighlighter final {
public:
    // The largest text a highlighter accepts. Larger texts are refused with
    // std::length_error before anything changes.
    static constexpr std::size_t maximum_text_bytes = 256U * 1024U * 1024U;

    // Starts with an empty document in `language`. The language is borrowed;
    // registered languages live for the whole program. Allocation failure is
    // std::bad_alloc.
    explicit DocumentHighlighter(const Language &language);

    // Finds every line's state in `text` from the start. A text past the
    // maximum is refused with std::length_error and changes nothing. On
    // allocation failure (std::bad_alloc) the highlighter may be left empty:
    // one empty line and no tokens, until a reset succeeds; the next
    // apply_edit then resets.
    void reset(std::string_view text);
    // Changes the language and finds every line's state in `text` in it, with
    // reset's failures.
    void set_language(const Language &language, std::string_view text);
    // Brings the highlighter in step with one edit. `text` is the whole new
    // text; `edit` says which bytes of the previous text it replaced. Returns
    // the range of the new text whose tokens may have changed (for damage). A
    // description that does not fit the previous and new sizes is refused with
    // std::invalid_argument before anything changes; allocation failure is as
    // reset's.
    ByteRange apply_edit(std::string_view text, TextEdit edit);

    [[nodiscard]] const Language &language() const noexcept { return *language_; }
    [[nodiscard]] std::size_t text_size() const noexcept;
    // Always at least 1: an empty document has one empty line.
    [[nodiscard]] std::size_t line_count() const noexcept;
    // The line's first byte. `line` must be below line_count()
    // (std::out_of_range).
    [[nodiscard]] ByteOffset line_start(LineIndex line) const;
    // The byte after the line's content in `text` (its terminator, or the
    // document's end). `line` as line_start's.
    [[nodiscard]] ByteOffset line_end(std::string_view text, LineIndex line) const;
    // The line holding `offset`; offsets past the end give the last line.
    [[nodiscard]] LineIndex line_at(ByteOffset offset) const noexcept;
    // The state the line is entered in. `line` as line_start's.
    [[nodiscard]] LexState line_entry_state(LineIndex line) const;
    // Fills `tokens` (cleared first; its capacity is reused) with the line's
    // tokens in `text`, in column order. `line` as line_start's.
    void line_tokens(std::string_view text, LineIndex line, std::vector<LineToken> &tokens) const;
    // Fills `tokens` (cleared first; its capacity is reused) with the tokens
    // of `text` that overlap `window`, in document order, unclipped. An empty
    // window overlaps nothing. Lexes the lines the window touches.
    void tokens_in(std::string_view text, ByteRange window, std::vector<Token> &tokens) const;
    // The token of `text` holding `offset`, or a plain token covering the gap
    // or the line's end when no token holds it.
    [[nodiscard]] Token token_at(std::string_view text, ByteOffset offset) const;
    // The byte offset of `position` in `text`, clamped to the line's end; a
    // line past the last gives the document's end.
    [[nodiscard]] ByteOffset offset_at(std::string_view text, SourcePosition position,
                                       ColumnUnit unit) const;
    // The 1-based line and byte column of `offset` in `text`.
    [[nodiscard]] SourcePosition position_of(std::string_view text, ByteOffset offset) const;
    [[nodiscard]] HighlightCounters counters() const noexcept;

private:
    // Each call taking `text` refuses (std::invalid_argument) a text whose
    // size is not the highlighted text's.
    void require_current(std::string_view text) const;
    void require_line(LineIndex line) const;
    // The line's content (without its terminator) in `text`.
    [[nodiscard]] std::string_view line_content(std::string_view text, LineIndex line) const noexcept;

    const Language *language_{};
    stxlib::syntax::Document document_{};
};

} // namespace swiftedit::highlight
