#pragma once
// A highlighting language and the fixed registry that finds one by name or
// by file name. The lexing is stxlib::syntax's; a Language here is SwiftEdit's
// name for one of its languages, with the name settings and the theme editor
// store and the words a menu shows. Several SwiftEdit languages may lex as
// one STXlib language ("form" and "control" both lex as XML). Each language
// is an object with static storage duration, and the registry hands out
// borrowed references that stay valid for the whole program.
#include "highlight_types.hpp"
#include <span>
#include <string_view>

namespace swiftedit::highlight {

class Language final {
public:
    // `name` and `display_name` must have static storage duration.
    constexpr Language(std::string_view name, std::string_view display_name,
                       stxlib::syntax::Language syntax, bool outlined, bool marks_identity) noexcept
        : name_(name), display_name_(display_name), syntax_(syntax), outlined_(outlined),
          marks_identity_(marks_identity) {}
    Language(const Language &) = delete;
    Language &operator=(const Language &) = delete;

    // The language's registry name, as "css" or "form". Stable: settings and
    // the theme editor store it.
    [[nodiscard]] std::string_view name() const noexcept { return name_; }
    // What a person reads in a menu, as "CSS (theme sheet)".
    [[nodiscard]] std::string_view display_name() const noexcept { return display_name_; }
    // The STXlib language that lexes it.
    [[nodiscard]] stxlib::syntax::Language syntax() const noexcept { return syntax_; }
    // Whether a CodeDocument builds a CSS outline for it (css, css-inline).
    [[nodiscard]] bool outlined() const noexcept { return outlined_; }
    // Whether an attribute value after `id=` is a stable ID (the kind
    // selector) rather than a string (form, control).
    [[nodiscard]] bool marks_identity() const noexcept { return marks_identity_; }

private:
    std::string_view name_;
    std::string_view display_name_;
    stxlib::syntax::Language syntax_;
    bool outlined_;
    bool marks_identity_;
};

// The languages built in, in menu order: plain text, SwiftEdit's theme
// languages (css, form, control, css-inline), then every other language
// stxlib::syntax lexes, under its own name ("cpp", "xml", "python").
[[nodiscard]] std::span<const Language *const> registered_languages() noexcept;
// The language named `name`: a registry name exactly, or else any name
// stxlib::syntax::language_named accepts ("c++", "js", "svg"), as the
// registry's language under that STXlib language's own name. Plain text when
// nothing has that name.
[[nodiscard]] const Language &language_named(std::string_view name) noexcept;
// The language a file name selects by its extension, compared without regard
// to ASCII case: .form selects the form document and .control the composite
// control document, any other extension stxlib::syntax knows its language
// (.css and .theme.css the theme sheet, .cpp C++), everything else plain
// text. `file_name` is UTF-8.
[[nodiscard]] const Language &language_for_file_name(std::string_view file_name) noexcept;

} // namespace swiftedit::highlight
