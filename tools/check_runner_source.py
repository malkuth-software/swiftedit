#!/usr/bin/env python3
"""Whether a test program's source may share a runner program (cmake/TestRunners.cmake).

A runner links several programs' objects into one image, so a name with
external linkage that two programs both define either fails the link (two
ordinary definitions) or, worse, is merged silently (two inline or template
definitions with the same name and different bodies). A source may join a
runner when every namespace-scope declaration outside an anonymous namespace
is one of:

  - `main` (the runner renames it per program);
  - a `using` declaration or directive, or a namespace alias;
  - `static` or `constexpr` (internal linkage at namespace scope);
  - a `typedef` or `using` alias (no symbol).

Every other declaration (a function, class, template, variable, or
`extern "C"` block at namespace scope) keeps the program on its own.
Replacing operator new or delete also keeps it apart, since a replacement
would apply to every program in the runner.

Usage: check_runner_source.py <source>
Prints `eligible`, or `kept: <reason>` naming the first offending
declaration; exits 0 either way (the caller reads the verdict), 2 when the
source cannot be read.
"""

import re
import sys
from pathlib import Path

ALLOWED_PREFIX = re.compile(r'^(?:\[\[[^\]]*\]\]\s*)*(?:using\b|static\b|constexpr\b|typedef\b|'
                            r'namespace\s+\w+\s*=|int\s+main\s*\()')
NAMESPACE_OPENING = re.compile(r'(?:^|\s)namespace(?:\s+([A-Za-z_][\w:]*))?\s*$')
OPERATOR_REPLACEMENT = re.compile(r'\boperator\s+(?:new|delete)\b')


def strip_literals_and_comments(text: str) -> str:
    """The source with comments, string literals and character literals blanked."""
    without_raw: str = re.sub(r'R"([^(\s]*)\(.*?\)\1"', '""', text, flags=re.S)
    without_block: str = re.sub(r'/\*.*?\*/', ' ', without_raw, flags=re.S)
    without_line: str = re.sub(r'//[^\n]*', '', without_block)
    without_strings: str = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', without_line)
    without_characters: str = re.sub(r"'(?:\\.|[^'\\\n])*'", "''", without_strings)
    lines: list[str] = []
    for line in without_characters.split('\n'):
        if line.lstrip().startswith('#'):
            lines.append('')
        else:
            lines.append(line)
    return '\n'.join(lines)


def first_external_declaration(text: str) -> str | None:
    """The first namespace-scope declaration outside an anonymous namespace that is not allowed, or None.

    Scopes are tracked by brace: an anonymous namespace, a named namespace,
    or any other block (a function body, a class, an initializer). Only text
    directly in a named namespace or the global scope is examined; a
    declaration there ends at `;` or at the `{` that opens its body.
    """
    code: str = strip_literals_and_comments(text)
    # Each open scope: 'anonymous', 'named' or 'block'.
    scopes: list[str] = []
    pending: str = ''
    for character in code:
        at_namespace_scope: bool = True
        for scope in scopes:
            if scope != 'named':
                at_namespace_scope = False
        if character == '{':
            declaration: str = ' '.join(pending.split())
            opening = NAMESPACE_OPENING.search(declaration)
            if opening is not None and declaration.startswith(('namespace', 'inline namespace')):
                scopes.append('named' if opening.group(1) else 'anonymous')
            else:
                if at_namespace_scope and declaration and not ALLOWED_PREFIX.match(declaration):
                    return declaration
                scopes.append('block')
            pending = ''
        elif character == '}':
            if scopes:
                scopes.pop()
            pending = ''
        elif character == ';':
            declaration = ' '.join(pending.split())
            if at_namespace_scope and declaration and not ALLOWED_PREFIX.match(declaration):
                return declaration
            pending = ''
        elif at_namespace_scope:
            pending += character
    return None


def verdict(text: str) -> str:
    """`eligible`, or `kept: <reason>`."""
    code: str = strip_literals_and_comments(text)
    if OPERATOR_REPLACEMENT.search(code):
        return 'kept: replaces operator new or delete'
    declaration: str | None = first_external_declaration(text)
    if declaration is not None:
        return 'kept: external declaration `' + declaration[:80] + '`'
    return 'eligible'


def main() -> int:
    if len(sys.argv) != 2:
        print('usage: check_runner_source.py <source>', file=sys.stderr)
        return 2
    try:
        text: str = Path(sys.argv[1]).read_text(encoding='utf-8', errors='replace')
    except OSError as failure:
        print(f'check_runner_source: cannot read {sys.argv[1]}: {failure}', file=sys.stderr)
        return 2
    print(verdict(text))
    return 0


if __name__ == '__main__':
    sys.exit(main())
