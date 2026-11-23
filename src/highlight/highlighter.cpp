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

// Gives an attribute value after `id=` the kind selector: the tokens from
// `begin` to the end of `tokens` are one line's, and `line` is its bytes.
void mark_identities(std::string_view line, std::vector<LineToken> &tokens, std::size_t begin) noexcept {
    for (std::size_t index = begin + 2U; index < tokens.size(); ++index) {
        LineToken &value = tokens[index];
        const LineToken &equals = tokens[index - 1U];
        const LineToken &name = tokens[index - 2U];
        const bool after_equals = equals.kind == TokenKind::operator_symbol && equals.length == 1U;
        const bool id_name = name.kind == TokenKind::property && line.substr(name.column, name.length) == "id";
        if (value.kind == TokenKind::string && after_equals && id_name)
            value.kind = TokenKind::selector;
    }
}

} // namespace

DocumentHighlighter::DocumentHighlighter(const Language &language)
    : language_(&language), document_(make_document(language.syntax())) {
    rebuild_tokens(std::string_view{});
}

bool DocumentHighlighter::holds_text() const noexcept {
    const bool result = tokens_current_ && document_.ready();
    return result;
}

void DocumentHighlighter::lex_lines(std::string_view text, std::size_t first, std::size_t count,
                                    std::vector<LineTokens> &records, std::vector<LineToken> &tokens) const {
    const sx::Language syntax = (*language_).syntax();
    const bool marks_identity = (*language_).marks_identity();
    for (std::size_t line = first; line < first + count; ++line) {
        const sx::LineExtent extent = document_.line_extent(view_of(text), line);
        const std::string_view content = text.substr(extent.start, extent.length - extent.terminator);
        LineTokens record{};
        record.first = tokens.size();
        LineLexer lexer(syntax, content, document_.line_entry_state(line));
        while (!lexer.done()) {
            const std::span<const LineToken> batch = lexer.lex_more();
            tokens.insert(tokens.end(), batch.begin(), batch.end());
        }
        if (marks_identity)
            mark_identities(content, tokens, record.first);
        record.count = tokens.size() - record.first;
        records.push_back(record);
    }
}

void DocumentHighlighter::rebuild_tokens(std::string_view text) {
    tokens_current_ = false;
    lines_.clear();
    tokens_.clear();
    if (!document_.ready())
        return;
    lex_lines(text, 0U, static_cast<std::size_t>(document_.line_count()), lines_, tokens_);
    tokens_current_ = true;
}

std::span<const LineToken> DocumentHighlighter::kept_tokens(std::size_t line) const noexcept {
    const LineTokens &record = lines_[line];
    const std::span<const LineToken> result(tokens_.data() + record.first, record.count);
    return result;
}

void DocumentHighlighter::reset(std::string_view text) {
    if (text.size() > maximum_text_bytes)
        throw std::length_error("The text is larger than the highlighter accepts.");
    tokens_current_ = false;
    const stxlib::OperationStatus status = document_.reset(view_of(text));
    throw_if_failed(status);
    rebuild_tokens(text);
}

void DocumentHighlighter::set_language(const Language &language, std::string_view text) {
    if (text.size() > maximum_text_bytes)
        throw std::length_error("The text is larger than the highlighter accepts.");
    tokens_current_ = false;
    const stxlib::OperationStatus status = document_.set_language(language.syntax(), view_of(text));
    // The language changes even when finding the states fails: the
    // highlighter is then empty in the new language.
    language_ = &language;
    throw_if_failed(status);
    rebuild_tokens(text);
}

ByteRange DocumentHighlighter::apply_edit(std::string_view text, TextEdit edit) {
    if (text.size() > maximum_text_bytes)
        throw std::length_error("The text is larger than the highlighter accepts.");
    if (!holds_text()) {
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
    const std::size_t old_lines = lines_.size();
    // From here until the splice ends the kept tokens are not the text's.
    tokens_current_ = false;
    const sx::TextEdit change{edit.start.value, edit.removed, edit.inserted};
    stxlib::OperationResult<sx::Damage> applied = document_.apply_edit(view_of(text), change);
    const stxlib::ErrorRecord *const failure = applied.error();
    if (failure != nullptr)
        throw_failure(*failure);
    const sx::Damage damage = *applied.value();
    const std::size_t new_lines = static_cast<std::size_t>(document_.line_count());
    const std::size_t first = static_cast<std::size_t>(damage.first_line);
    const std::size_t added = static_cast<std::size_t>(damage.line_count);
    // Old lines [first, first + replaced) became the damaged lines; the lines
    // after them kept their content and entry state, so their tokens stand.
    const std::size_t replaced = old_lines + added - new_lines;

    scratch_lines_.clear();
    scratch_tokens_.clear();
    lex_lines(text, first, added, scratch_lines_, scratch_tokens_);
    const std::size_t token_begin = lines_[first].first;
    const std::size_t token_end = first + replaced < old_lines ? lines_[first + replaced].first : tokens_.size();
    const std::ptrdiff_t token_delta = static_cast<std::ptrdiff_t>(scratch_tokens_.size()) -
                                       static_cast<std::ptrdiff_t>(token_end - token_begin);
    for (LineTokens &record : scratch_lines_)
        record.first += token_begin;
    for (std::size_t index = first + replaced; index < old_lines; ++index) {
        LineTokens &record = lines_[index];
        record.first = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(record.first) + token_delta);
    }
    tokens_.erase(tokens_.begin() + static_cast<std::ptrdiff_t>(token_begin),
                  tokens_.begin() + static_cast<std::ptrdiff_t>(token_end));
    tokens_.insert(tokens_.begin() + static_cast<std::ptrdiff_t>(token_begin), scratch_tokens_.cbegin(),
                   scratch_tokens_.cend());
    lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(first),
                 lines_.begin() + static_cast<std::ptrdiff_t>(first + replaced));
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(first), scratch_lines_.cbegin(), scratch_lines_.cend());
    tokens_current_ = true;

    const std::size_t end_line = first + added;
    const std::size_t start = document_.line_start(first);
    const std::size_t end = end_line < new_lines ? document_.line_start(end_line) : text.size();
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
    if (!holds_text())
        return;
    require_current(text);
    const std::span<const LineToken> kept = kept_tokens(line.value);
    tokens.assign(kept.begin(), kept.end());
}

void DocumentHighlighter::tokens_in(std::string_view text, ByteRange window, std::vector<Token> &tokens) const {
    tokens.clear();
    if (window.start >= window.end || !holds_text())
        return;
    require_current(text);
    const std::size_t lines = lines_.size();
    for (std::size_t line = line_at(window.start).value; line < lines; ++line) {
        const std::size_t line_begin = document_.line_start(line);
        if (line_begin >= window.end.value)
            break;
        for (const LineToken &token : kept_tokens(line)) {
            const ByteOffset token_start{line_begin + token.column};
            const ByteOffset token_end{token_start.value + token.length};
            if (token_end <= window.start)
                continue;
            if (token_start >= window.end)
                break;
            const Token absolute{{token_start, token_end}, token.kind};
            tokens.push_back(absolute);
        }
    }
}

Token DocumentHighlighter::token_at(std::string_view text, ByteOffset offset) const {
    if (!holds_text()) {
        const Token empty{};
        return empty;
    }
    require_current(text);
    const LineIndex line = line_at(offset);
    const sx::LineExtent extent = document_.line_extent(view_of(text), line.value);
    const ByteOffset content_end{extent.start + extent.length - extent.terminator};
    ByteOffset gap_start{extent.start};
    for (const LineToken &token : kept_tokens(line.value)) {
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
