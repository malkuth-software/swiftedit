#include "language.hpp"
#include <array>

namespace swiftedit::highlight {
namespace {
namespace sx = stxlib::syntax;

// SwiftEdit's five, then STXlib's languages but plain and CSS.
constexpr std::size_t registry_size = 5U + sx::language_count - 2U;
static_assert(registry_size == 22U, "languages() and language_pointers() list every language");

stxlib::View<char> view_of(std::string_view text) noexcept {
    const stxlib::View<char> result(text.data(), text.size());
    return result;
}

std::string_view string_of(stxlib::TextView text) noexcept {
    const std::string_view result(text.data(), text.count());
    return result;
}

// The registry's language for an STXlib language other than plain and CSS,
// under STXlib's own names (they are static strings).
Language syntax_language(sx::Language syntax) noexcept {
    return Language(string_of(sx::language_name(syntax)), string_of(sx::language_display_name(syntax)), syntax,
                    false, false);
}

const std::array<Language, registry_size> &languages() noexcept {
    // Built on first use, so the order of static initialization across files
    // never matters. STXlib's languages follow its enumeration's order.
    static const std::array<Language, registry_size> registry{
        Language("plain", "Plain text", sx::Language::plain, false, false),
        Language("css", "CSS (theme sheet)", sx::Language::css, true, false),
        Language("form", "Form document (XML)", sx::Language::xml, false, true),
        Language("control", "Composite control (XML)", sx::Language::xml, false, true),
        Language("css-inline", "CSS (inline style)", sx::Language::css, true, false),
        syntax_language(sx::Language::c),
        syntax_language(sx::Language::cpp),
        syntax_language(sx::Language::csharp),
        syntax_language(sx::Language::java),
        syntax_language(sx::Language::javascript),
        syntax_language(sx::Language::typescript),
        syntax_language(sx::Language::go),
        syntax_language(sx::Language::rust),
        syntax_language(sx::Language::swift),
        syntax_language(sx::Language::kotlin),
        syntax_language(sx::Language::python),
        syntax_language(sx::Language::sql),
        syntax_language(sx::Language::lua),
        syntax_language(sx::Language::json),
        syntax_language(sx::Language::shell),
        syntax_language(sx::Language::xml),
        syntax_language(sx::Language::html)};
    return registry;
}

const std::array<const Language *, registry_size> &language_pointers() noexcept {
    static const std::array<const Language *, registry_size> pointers{
        &languages()[0],  &languages()[1],  &languages()[2],  &languages()[3],  &languages()[4],  &languages()[5],
        &languages()[6],  &languages()[7],  &languages()[8],  &languages()[9],  &languages()[10], &languages()[11],
        &languages()[12], &languages()[13], &languages()[14], &languages()[15], &languages()[16], &languages()[17],
        &languages()[18], &languages()[19], &languages()[20], &languages()[21]};
    return pointers;
}

// The registry's language for an STXlib language: the one under that
// language's own name.
const Language &language_for_syntax(sx::Language syntax) noexcept {
    const std::string_view name = string_of(sx::language_name(syntax));
    for (const Language &language : languages()) {
        if (language.name() == name)
            return language;
    }
    return languages()[0];
}

bool ends_with_ignoring_ascii_case(std::string_view text, std::string_view suffix) noexcept {
    if (text.size() < suffix.size())
        return false;
    const std::size_t offset = text.size() - suffix.size();
    for (std::size_t index = 0U; index < suffix.size(); ++index) {
        char character = text[offset + index];
        if (character >= 'A' && character <= 'Z')
            character = static_cast<char>(character + ('a' - 'A'));
        if (character != suffix[index])
            return false;
    }
    return true;
}

} // namespace

std::span<const Language *const> registered_languages() noexcept {
    const std::array<const Language *, registry_size> &pointers = language_pointers();
    const std::span<const Language *const> result(pointers.data(), pointers.size());
    return result;
}

const Language &language_named(std::string_view name) noexcept {
    for (const Language &language : languages()) {
        if (language.name() == name)
            return language;
    }
    const sx::Language syntax = sx::language_named(view_of(name));
    return language_for_syntax(syntax);
}

const Language &language_for_file_name(std::string_view file_name) noexcept {
    if (ends_with_ignoring_ascii_case(file_name, ".form"))
        return languages()[2];
    if (ends_with_ignoring_ascii_case(file_name, ".control"))
        return languages()[3];
    const sx::Language syntax = sx::language_for_file_name(view_of(file_name));
    return language_for_syntax(syntax);
}

} // namespace swiftedit::highlight
