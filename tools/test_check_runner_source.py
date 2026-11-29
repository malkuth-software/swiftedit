#!/usr/bin/env python3
"""Tests for tools/check_runner_source.py, the shared-runner eligibility check (cmake/TestRunners.cmake)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import check_runner_source  # noqa: E402


class RunnerSourceVerdict(unittest.TestCase):
    def assert_eligible(self, source: str) -> None:
        self.assertEqual(check_runner_source.verdict(source), 'eligible')

    def assert_kept(self, source: str, fragment: str) -> None:
        result: str = check_runner_source.verdict(source)
        self.assertTrue(result.startswith('kept: '), result)
        self.assertIn(fragment, result)

    def test_helpers_in_an_anonymous_namespace_are_eligible(self) -> None:
        self.assert_eligible('#include <string>\nnamespace {\nvoid check(bool b) {\n    if (!b) throw 1;\n}\n'
                             'class Probe final {\npublic:\n    int value() const { return 1; }\n};\n'
                             '} // namespace\nint main() {\n    check(true);\n    return 0;\n}\n')

    def test_main_with_arguments_aliases_and_internal_names_are_eligible(self) -> None:
        self.assert_eligible('namespace gf = gui_forms;\nusing namespace notepad;\nusing Text = std::string;\n'
                             'static int counter = 0;\nconstexpr int limit = 4;\ntypedef int Count;\n'
                             'static void helper() {}\nint main(const int argc, char *argv[]) {\n'
                             '    struct Local { int f() { return 0; } };\n    return Local{}.f();\n}\n')

    def test_an_external_function_is_kept(self) -> None:
        self.assert_kept('void check(bool b) {}\nint main() { return 0; }\n', 'void check(bool b)')

    def test_an_external_class_is_kept(self) -> None:
        self.assert_kept('class Probe final {\npublic:\n    int f() { return 1; }\n};\nint main() { return 0; }\n',
                         'class Probe final')

    def test_a_template_is_kept(self) -> None:
        self.assert_kept('template <typename T>\nT twice(T v) { return v + v; }\nint main() { return 0; }\n',
                         'template')

    def test_an_external_variable_is_kept(self) -> None:
        self.assert_kept('bool inject_race = false;\nint main() { return 0; }\n', 'inject_race')

    def test_a_function_in_a_named_namespace_is_kept(self) -> None:
        self.assert_kept('namespace swiftedit {\nvoid hook() {}\n}\nint main() { return 0; }\n', 'void hook()')

    def test_a_c_linkage_block_is_kept(self) -> None:
        self.assert_kept('extern "C" {\nint hook(void);\n}\nint main() { return 0; }\n', 'extern')

    def test_names_after_an_anonymous_namespace_closes_are_kept(self) -> None:
        self.assert_kept('namespace {\nvoid check() {}\n} // namespace\nvoid verify_view() {}\n'
                         'int main() { return 0; }\n', 'void verify_view()')

    def test_comments_and_literals_do_not_count(self) -> None:
        self.assert_eligible('// void check() {\n/* class Probe { */\nint main() {\n'
                             '    const char *text = "void check() { }";\n    const char brace = \'{\';\n'
                             '    const char *raw = R"(class X {)";\n    return text[0] + brace + raw[0];\n}\n')

    def test_a_replaced_operator_new_is_kept(self) -> None:
        self.assert_kept('#include <new>\nnamespace {\n} // namespace\nvoid *operator new(std::size_t size);\n'
                         'int main() { return 0; }\n', 'operator new or delete')


if __name__ == '__main__':
    unittest.main()
