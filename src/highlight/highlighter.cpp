#include "highlighter.hpp"
#include <algorithm>
#include <array>
#include <new>
#include <span>
#include <stdexcept>
#include <utility>

namespace swiftedit::highlight {
namespace {
namespace sx = stxlib::syntax;

stxlib::View<char> view_of(std::string_view text) noexcept {
    const stxlib::View<char> result(text.data(), text.size());
    return result;
}

// The exception for a failure stxlib::syntax reports.
[[noreturn]] void throw_failure(const stxlib::ErrorRecord &record) {
    switch (record.kind()) {
    case stxlib::ErrorKind::out_of_memory:
        throw std::bad_alloc();
    case stxlib::ErrorKind::limit_exceeded:
        throw std::length_error("The text is larger than the highlighter accepts.");
    case stxlib::ErrorKind::invalid_argument:
        throw std::invalid_argument("The edit does not fit the highlighted text.");
    default:
        break;
    }
    throw std::runtime_error("The highlighter failed.");
}

void throw_if_failed(const stxlib::OperationStatus &status) {
    const stxlib::ErrorRecord *const failure = status.error();
    if (failure != nullptr)
        throw_failure(*failure);
}

sx::Document make_document(sx::Language language) {
    stxlib::OperationResult<sx::Document> created = sx::Document::create(language);
    const stxlib::ErrorRecord *const failure = created.error();
    if (failure != nullptr)
        throw_failure(*failure);
    sx::Document result = std::move(created).take_value();
    return result;
}

std::size_t utf8_sequence_length(unsigned char lead) noexcept {
    if (lead < 0x80U)
        return 1U;
    if ((lead & 0xE0U) == 0xC0U)
        return 2U;
    if ((lead & 0xF0U) == 0xE0U)
        return 3U;
    if ((lead & 0xF8U) == 0xF0U)
        return 4U;
    return 1U;
}

// Lexes one line in batches: lex_more until done.
class LineLexer final {
public:
    LineLexer(sx::Language language, std::string_view line, LexState entry) noexcept
        : language_(language), line_(line), cursor_(sx::LineCursor::at_line_start(entry)) {}

    [[nodiscard]] bool done() const noexcept { return cursor_.done; }
    // The next tokens of the line, in column order; valid until the next call.
    // A batch may be empty before the line is done.
    [[nodiscard]] std::span<const LineToken> lex_more() noexcept {
        const stxlib::MutableView<LineToken> buffer(buffer_.data(), buffer_.size());
        const std::size_t count = sx::lex_line(language_, view_of(line_), cursor_, buffer);
        const std::span<const LineToken> result(buffer_.data(), count);
        return result;
    }

private:
    sx::Language language_;
    std::string_view line_;
    sx::LineCursor cursor_;
    std::array<LineToken, 64U> buffer_{};
};

} // namespace

DocumentHighlighter::DocumentHighlighter(const Language &language)
    : language_(&language), document_(make_document(language.syntax())) {}

void DocumentHighlighter::reset(std::string_view text) {
    if (text.size() > maximum_text_bytes)
        throw std::length_error("The text is larger than the highlighter accepts.");
    const stxlib::OperationStatus status = document_.reset(view_of(text));
    throw_if_failed(status);
}

void DocumentHighlighter::set_language(const Language &language, std::string_view text) {
    if (text.size() > maximum_text_bytes)
        throw std::length_error("The text is larger than the highlighter accepts.");
    const stxlib::OperationStatus status = document_.set_language(language.syntax(), view_of(text));
    // The language changes even when finding the states fails: the
    // highlighter is then empty in the new language.
    language_ = &language;
    throw_if_failed(status);
}

ByteRange DocumentHighlighter::apply_edit(std::string_view text, TextEdit edit) {
    if (text.size() > maximum_text_bytes)
        throw std::length_error("The text is larger than the highlighter accepts.");
    if (!document_.ready()) {
        // Left empty by an allocation failure: start over from this text.
        reset(text);
        const ByteRange everything{ByteOffset{}, ByteOffset{text.size()}};
        return everything;
    }
    const std::size_t old_size = document_.text_size();
    const bool fits = edit.start.value <= old_size && edit.removed <= old_size - edit.start.value &&
                      text.size() == old_size - edit.removed + edit.inserted;
    if (!fits)
        throw std::invalid_argument("The edit does not fit the highlighted text.");
    const sx::TextEdit change{edit.start.value, edit.removed, edit.inserted};
    stxlib::OperationResult<sx::Damage> applied = document_.apply_edit(view_of(text), change);
    const stxlib::ErrorRecord *const failure = applied.error();
    if (failure != nullptr)
        throw_failure(*failure);
    const sx::Damage damage = *applied.value();
    const std::uint64_t end_line = damage.first_line + damage.line_count;
    const std::size_t start = document_.line_start(damage.first_line);
    const std::size_t end = end_line < document_.line_count() ? document_.line_start(end_line) : text.size();
    const ByteRange changed{ByteOffset{start}, ByteOffset{std::max(start, end)}};
    return changed;
}

std::size_t DocumentHighlighter::text_size() const noexcept {
    const std::size_t result = document_.text_size();
    return result;
}

std::size_t DocumentHighlighter::line_count() const noexcept {
    const std::uint64_t count = document_.line_count();
    const std::size_t result = count == 0U ? 1U : static_cast<std::size_t>(count);
    return result;
}

void DocumentHighlighter::require_current(std::string_view text) const {
    if (text.size() != document_.text_size())
        throw std::invalid_argument("The text is not the highlighted text.");
}

void DocumentHighlighter::require_line(LineIndex line) const {
    if (line.value >= line_count())
        throw std::out_of_range("The document has no such line.");
}

std::string_view DocumentHighlighter::line_content(std::string_view text, LineIndex line) const noexcept {
    const sx::LineExtent extent = document_.line_extent(view_of(text), line.value);
    const std::string_view result = text.substr(extent.start, extent.length - extent.terminator);
    return result;
}

ByteOffset DocumentHighlighter::line_start(LineIndex line) const {
    require_line(line);
    const ByteOffset result{document_.line_start(line.value)};
    return result;
}

ByteOffset DocumentHighlighter::line_end(std::string_view text, LineIndex line) const {
    require_line(line);
    if (!document_.ready())
        return ByteOffset{};
    require_current(text);
    const sx::LineExtent extent = document_.line_extent(view_of(text), line.value);
    const ByteOffset result{extent.start + extent.length - extent.terminator};
    return result;
}

LineIndex DocumentHighlighter::line_at(ByteOffset offset) const noexcept {
    const LineIndex result{static_cast<std::size_t>(document_.line_at(offset.value))};
    return result;
}

LexState DocumentHighlighter::line_entry_state(LineIndex line) const {
    require_line(line);
    const LexState result = document_.line_entry_state(line.value);
    return result;
}

void DocumentHighlighter::line_tokens(std::string_view text, LineIndex line, std::vector<LineToken> &tokens) const {
    tokens.clear();
    require_line(line);
    if (!document_.ready())
        return;
    require_current(text);
    LineLexer lexer((*language_).syntax(), line_content(text, line), document_.line_entry_state(line.value));
    while (!lexer.done()) {
        const std::span<const LineToken> batch = lexer.lex_more();
        tokens.insert(tokens.end(), batch.begin(), batch.end());
    }
}

void DocumentHighlighter::tokens_in(std::string_view text, ByteRange window, std::vector<Token> &tokens) const {
    tokens.clear();
    if (window.start >= window.end || !document_.ready())
        return;
    require_current(text);
    const sx::Language syntax = (*language_).syntax();
    const std::size_t lines = line_count();
    bool past_window = false;
    for (std::size_t line = line_at(window.start).value; line < lines && !past_window; ++line) {
        const sx::LineExtent extent = document_.line_extent(view_of(text), line);
        if (extent.start >= window.end.value)
            break;
        const std::string_view content = text.substr(extent.start, extent.length - extent.terminator);
        LineLexer lexer(syntax, content, document_.line_entry_state(line));
        while (!lexer.done() && !past_window) {
            const std::span<const LineToken> batch = lexer.lex_more();
            for (const LineToken &token : batch) {
                const ByteOffset token_start{extent.start + token.column};
                const ByteOffset token_end{token_start.value + token.length};
                if (token_end <= window.start)
                    continue;
                if (token_start >= window.end) {
                    past_window = true;
                    break;
                }
                const Token absolute{{token_start, token_end}, token.kind};
                tokens.push_back(absolute);
            }
        }
    }
}

Token DocumentHighlighter::token_at(std::string_view text, ByteOffset offset) const {
    if (!document_.ready()) {
        const Token empty{};
        return empty;
    }
    require_current(text);
    const LineIndex line = line_at(offset);
    const sx::LineExtent extent = document_.line_extent(view_of(text), line.value);
    const std::size_t content_length = extent.length - extent.terminator;
    const ByteOffset line_begin{extent.start};
    const ByteOffset content_end{extent.start + content_length};
    ByteOffset gap_start = line_begin;
    LineLexer lexer((*language_).syntax(), text.substr(extent.start, content_length),
                    document_.line_entry_state(line.value));
    while (!lexer.done()) {
        const std::span<const LineToken> batch = lexer.lex_more();
        for (const LineToken &token : batch) {
            const ByteOffset token_start{extent.start + token.column};
            const ByteOffset token_end{token_start.value + token.length};
            if (offset < token_start) {
                const Token gap{{gap_start, token_start}, TokenKind::plain};
                return gap;
            }
            if (offset < token_end) {
                const Token found{{token_start, token_end}, token.kind};
                return found;
            }
            gap_start = token_end;
        }
    }
    const Token tail{{gap_start, std::max(gap_start, content_end)}, TokenKind::plain};
    return tail;
}

ByteOffset DocumentHighlighter::offset_at(std::string_view text, SourcePosition position,
                                          ColumnUnit unit) const {
    if (!document_.ready())
        return ByteOffset{};
    require_current(text);
    if (position.line == 0U)
        return ByteOffset{};
    const std::size_t line = static_cast<std::size_t>(position.line) - 1U;
    if (line >= line_count())
        return ByteOffset{text.size()};
    const sx::LineExtent extent = document_.line_extent(view_of(text), line);
    const std::size_t length = extent.length - extent.terminator;
    const std::size_t column = position.column == 0U ? 0U : static_cast<std::size_t>(position.column) - 1U;
    if (unit == ColumnUnit::utf8_byte) {
        const ByteOffset result{extent.start + std::min(column, length)};
        return result;
    }
    std::size_t byte = 0U;
    std::size_t scalars = 0U;
    while (scalars < column && byte < length) {
        const unsigned char lead = static_cast<unsigned char>(text[extent.start + byte]);
        byte = std::min(byte + utf8_sequence_length(lead), length);
        ++scalars;
    }
    const ByteOffset result{extent.start + byte};
    return result;
}

SourcePosition DocumentHighlighter::position_of(std::string_view text, ByteOffset offset) const {
    SourcePosition result{};
    if (!document_.ready())
        return result;
    require_current(text);
    const LineIndex line = line_at(offset);
    const sx::LineExtent extent = document_.line_extent(view_of(text), line.value);
    const std::size_t content_end = extent.start + extent.length - extent.terminator;
    const std::size_t clamped = std::clamp(offset.value, extent.start, content_end);
    result.line = static_cast<std::uint32_t>(line.value + 1U);
    result.column = static_cast<std::uint32_t>(clamped - extent.start + 1U);
    return result;
}

HighlightCounters DocumentHighlighter::counters() const noexcept {
    const sx::DocumentCounters counted = document_.counters();
    HighlightCounters result{};
    result.resets = counted.resets;
    result.edits = counted.edits;
    result.lines_lexed = counted.lines_lexed;
    result.last_update_lines = counted.last_update_lines;
    return result;
}

} // namespace swiftedit::highlight
