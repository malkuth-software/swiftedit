#pragma once
// The highlighter's vocabulary: byte offsets into a document's UTF-8 text,
// the token kinds every language reports, and the opaque lexer state that is
// carried from one line to the next. Nothing here depends on GUI.Forms (only
// on STXlib's syntax interface), so the theme editor and the command session
// can link the highlighter alone.
#include <stxlib/syntax.hpp>
#include <cstddef>
#include <cstdint>

namespace swiftedit::highlight {

// A byte offset into a document's UTF-8 text. Character positions and line
// numbers are other types; this one only counts bytes.
struct ByteOffset final {
    std::size_t value{};
    friend constexpr bool operator==(ByteOffset left, ByteOffset right) noexcept {
        return left.value == right.value;
    }
    friend constexpr bool operator!=(ByteOffset left, ByteOffset right) noexcept {
        return left.value != right.value;
    }
    friend constexpr bool operator<(ByteOffset left, ByteOffset right) noexcept {
        return left.value < right.value;
    }
    friend constexpr bool operator<=(ByteOffset left, ByteOffset right) noexcept {
        return left.value <= right.value;
    }
    friend constexpr bool operator>(ByteOffset left, ByteOffset right) noexcept {
        return left.value > right.value;
    }
    friend constexpr bool operator>=(ByteOffset left, ByteOffset right) noexcept {
        return left.value >= right.value;
    }
};

// The half-open byte range [start, end). An empty range has start == end.
struct ByteRange final {
    ByteOffset start{};
    ByteOffset end{};
    [[nodiscard]] constexpr std::size_t length() const noexcept {
        const std::size_t result = end.value - start.value;
        return result;
    }
    [[nodiscard]] constexpr bool empty() const noexcept { return start.value == end.value; }
    [[nodiscard]] constexpr bool contains(ByteOffset offset) const noexcept {
        const bool result = start.value <= offset.value && offset.value < end.value;
        return result;
    }
    friend constexpr bool operator==(ByteRange left, ByteRange right) noexcept {
        return left.start == right.start && left.end == right.end;
    }
    friend constexpr bool operator!=(ByteRange left, ByteRange right) noexcept {
        return !(left == right);
    }
};

// A zero-based line index into a document. Line i begins after the i-th line
// terminator (LF, CR or CRLF).
struct LineIndex final {
    std::size_t value{};
    friend constexpr bool operator==(LineIndex left, LineIndex right) noexcept {
        return left.value == right.value;
    }
    friend constexpr bool operator!=(LineIndex left, LineIndex right) noexcept {
        return left.value != right.value;
    }
    friend constexpr bool operator<(LineIndex left, LineIndex right) noexcept {
        return left.value < right.value;
    }
};

// What a token is, what a line's token is, and the lexer state carried from
// one line to the next: stxlib::syntax's, so every language STXlib lexes
// reports the same kinds. A presenter maps each kind to a colour of its own
// (StylePalette in src/code_editor), so a language never names a colour, and
// may index a table of `token_kind_count` entries by the kind's value.
//
// A LineToken is the bytes [column, column + length) of one line; columns are
// line-relative. A LexState's bits belong to the language that produced it;
// the highlighter only compares states (stxlib::syntax::Document stops
// re-lexing after an edit once a line's entry state is what it was before).
using TokenKind = stxlib::syntax::TokenKind;
inline constexpr std::size_t token_kind_count = stxlib::syntax::token_kind_count;
using LineToken = stxlib::syntax::LineToken;
using LexState = stxlib::syntax::LineState;

// One token in document coordinates, as the highlighter hands it out.
struct Token final {
    ByteRange range{};
    TokenKind kind{TokenKind::plain};
    friend constexpr bool operator==(const Token &left, const Token &right) noexcept {
        return left.range == right.range && left.kind == right.kind;
    }
};

// One replacement in a document: the bytes [start, start + removed) of the old
// text became `inserted` bytes starting at `start` in the new text.
struct TextEdit final {
    ByteOffset start{};
    std::size_t removed{};
    std::size_t inserted{};
};

} // namespace swiftedit::highlight
