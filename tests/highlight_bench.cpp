// Highlighting cost through CodeDocument, the API the editor and the theme
// editor use, so the same program measures any highlighter behind it.
//
// Cases, each on a large theme sheet (CSS) and a large form document (XML):
//   reset        opening the document: every line lexed
//   keystroke    one byte typed in the middle (update: the edit, the
//                highlighter, the outline and the layers)
//   comment      "/*" or "<!--" typed at the top: every later line changes
//   window       style runs for 60 lines in the middle (one painted screen)
//   whole        style runs for the whole document (StylePainter's pass)
//   typing       100 bytes typed one at a time in the middle, each an update;
//                the times are per byte
//
// Prints one CSV line per case:
// case,language,bytes,lines,median_us,min_us,lines_lexed, where lines_lexed
// is the highlighter's last_update_lines after the case's last update (for
// typing, the most any one typed byte lexed): an incremental highlighter
// lexes one or two lines a keystroke whatever the document's size.
// Usage: swiftedit-highlight-bench [samples.csv]; without a file, standard
// output.
#include "highlight/code_document.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace hl = swiftedit::highlight;

constexpr int rounds = 15;
constexpr std::size_t typed_bytes = 100U;

std::string make_sheet(std::size_t rules) {
    std::string text = "/* Large theme sheet for the highlighting benchmark. */\n";
    for (std::size_t rule = 0U; rule < rules; ++rule) {
        const std::string index = std::to_string(rule);
        text += "button.action-" + index + ":hover, #settings\\.item-" + index + " > label {\n";
        text += "  color: role(ink-on-paper);\n";
        text += "  background: pattern(checker, #d4d0c8, #fff);\n";
        text += "  --lift-" + index + ": 0.6;\n";
        text += "  scale: var(--lift-" + index + ", 1.02) !important;\n";
        text += "}\n";
        if (rule % 50U == 0U)
            text += "@media (prefers-color-scheme: dark) { label { opacity: 0.9 } }\n";
    }
    return text;
}

std::string make_form(std::size_t panels) {
    std::string text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    text += "<!-- Large form document for the highlighting benchmark. -->\n";
    text += "<form xmlns=\"urn:gui-forms:form:1\" id=\"bench.window\" client-size=\"420 360\">\n";
    for (std::size_t panel = 0U; panel < panels; ++panel) {
        const std::string index = std::to_string(panel);
        text += "  <panel id=\"bench.panel-" + index + "\" classes=\"wide\">\n";
        text += "    <label id=\"bench.label-" + index + "\" text=\"Item &amp; " + index + "\"/>\n";
        text += "    <check-box id='bench.check-" + index + "' checked=\"bind(shout, one_way)\"/>\n";
        text += "    <text-box id=\"bench.text-" + index + "\" text=\"multi\nline\"/>\n";
        text += "  </panel>\n";
    }
    text += "</form>\n";
    return text;
}

struct Timing final {
    double median_us{};
    double min_us{};
};

enum class BenchCase : std::uint8_t { reset, keystroke, comment, window, whole, typing };

// One case's fixture: the document, the texts and the windows it uses.
struct Fixture final {
    hl::CodeDocument *document{};
    const std::string *text{};
    const std::string *typed{};
    const std::string *commented{};
    hl::ByteRange window{};
    std::vector<hl::StyleRun> *runs{};
    // Typing: where the bytes go, the text being typed into, and the most
    // lines one typed byte lexed.
    std::size_t typing_at{};
    std::string typing{};
    std::uint64_t most_lines{};
};

// The untimed setup before one round of `which`.
void prepare(BenchCase which, Fixture &fixture) {
    hl::CodeDocument &document = *fixture.document;
    switch (which) {
    case BenchCase::reset:
        document.reset("");
        break;
    case BenchCase::keystroke:
    case BenchCase::comment:
        document.reset(*fixture.text);
        break;
    case BenchCase::typing:
        document.reset(*fixture.text);
        fixture.typing = *fixture.text;
        fixture.most_lines = 0U;
        break;
    case BenchCase::window:
    case BenchCase::whole:
        break;
    }
}

// The timed work of one round of `which`.
void perform(BenchCase which, Fixture &fixture) {
    hl::CodeDocument &document = *fixture.document;
    switch (which) {
    case BenchCase::reset:
        document.reset(*fixture.text);
        break;
    case BenchCase::keystroke:
        static_cast<void>(document.update(*fixture.typed));
        break;
    case BenchCase::comment:
        static_cast<void>(document.update(*fixture.commented));
        break;
    case BenchCase::window:
        document.style_runs(fixture.window, *fixture.runs);
        break;
    case BenchCase::whole: {
        const hl::ByteRange whole{hl::ByteOffset{0U}, hl::ByteOffset{(*fixture.text).size()}};
        document.style_runs(whole, *fixture.runs);
        break;
    }
    case BenchCase::typing:
        for (std::size_t typed = 0U; typed < typed_bytes; ++typed) {
            fixture.typing.insert(fixture.typing_at + typed, 1U, 'x');
            static_cast<void>(document.update(fixture.typing));
            fixture.most_lines = std::max(fixture.most_lines, document.highlighter().counters().last_update_lines);
        }
        break;
    }
}

// Runs `which` `rounds` times, timing only its work.
Timing measure(BenchCase which, Fixture &fixture) {
    std::vector<double> samples{};
    samples.reserve(static_cast<std::size_t>(rounds));
    for (int round = 0; round < rounds; ++round) {
        prepare(which, fixture);
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        perform(which, fixture);
        const std::chrono::steady_clock::time_point stop = std::chrono::steady_clock::now();
        const std::chrono::duration<double, std::micro> elapsed = stop - start;
        samples.push_back(elapsed.count());
    }
    std::sort(samples.begin(), samples.end());
    const Timing result{samples[samples.size() / 2U], samples.front()};
    return result;
}

std::size_t count_lines(const std::string &text) {
    const std::ptrdiff_t terminators = std::count(text.begin(), text.end(), '\n');
    const std::size_t result = static_cast<std::size_t>(terminators) + 1U;
    return result;
}

// The byte offset where line `line` (zero-based) starts, or the end.
std::size_t offset_of_line(const std::string &text, std::size_t line) {
    std::size_t at = 0U;
    for (std::size_t index = 0U; index < line && at < text.size(); ++index) {
        const std::size_t next = text.find('\n', at);
        if (next == std::string::npos)
            return text.size();
        at = next + 1U;
    }
    return at;
}

void run_language(std::ostream &output, const char *language_name, const std::string &text,
                  std::string_view comment_opener) {
    const std::size_t lines = count_lines(text);
    const std::size_t middle = offset_of_line(text, lines / 2U);
    std::string typed = text;
    typed.insert(middle + 2U, "x");
    std::string commented(comment_opener);
    commented += text;
    hl::CodeDocument document(hl::language_named(language_name));
    std::vector<hl::StyleRun> runs{};
    Fixture fixture{};
    fixture.document = &document;
    fixture.text = &text;
    fixture.typed = &typed;
    fixture.commented = &commented;
    fixture.window = hl::ByteRange{hl::ByteOffset{middle}, hl::ByteOffset{offset_of_line(text, lines / 2U + 60U)}};
    fixture.runs = &runs;
    fixture.typing_at = middle + 2U;

    constexpr std::array<BenchCase, 6U> cases{BenchCase::reset,  BenchCase::keystroke, BenchCase::comment,
                                              BenchCase::window, BenchCase::whole,     BenchCase::typing};
    constexpr std::array<const char *, 6U> case_names{"reset", "keystroke", "comment", "window", "whole", "typing"};
    for (std::size_t index = 0U; index < cases.size(); ++index) {
        // The style-run cases read the document as reset leaves it.
        if (cases[index] == BenchCase::window)
            document.reset(text);
        const Timing timing = measure(cases[index], fixture);
        const bool per_byte = cases[index] == BenchCase::typing;
        const double divisor = per_byte ? static_cast<double>(typed_bytes) : 1.0;
        const std::uint64_t lines_lexed =
            per_byte ? fixture.most_lines : document.highlighter().counters().last_update_lines;
        output << case_names[index] << ',' << language_name << ',' << text.size() << ',' << lines << ','
               << timing.median_us / divisor << ',' << timing.min_us / divisor << ',' << lines_lexed << '\n';
    }
}

} // namespace

int main(int argc, char **argv) {
    try {
        if (argc > 2)
            throw std::runtime_error("Usage: swiftedit-highlight-bench [samples.csv]");
        std::ofstream file{};
        if (argc == 2) {
            file.open(argv[1]);
            if (!file)
                throw std::runtime_error("Cannot create benchmark samples.");
        }
        std::ostream &output = argc == 2 ? static_cast<std::ostream &>(file) : std::cout;
        output << "case,language,bytes,lines,median_us,min_us,lines_lexed\n";
        run_language(output, "css", make_sheet(8000U), "/*");
        run_language(output, "form", make_form(12000U), "<!--");
        return 0;
    } catch (const std::exception &failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
