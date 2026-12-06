#!/usr/bin/env python3
"""Check a deliberately limited subset of the shared Orthodox C++ rules."""

import argparse
from collections import Counter
from dataclasses import asdict, dataclass
from datetime import date
import hashlib
import json
import os
from pathlib import Path
import re
import sys


CPP_SUFFIXES = {'.h', '.hpp', '.hh', '.hxx', '.inl', '.cpp', '.cc', '.cxx', '.mm'}
EXCLUDED = {
    '.git', '.codex', '.agents', '.idea', '.vscode', 'build', '3rdparty',
    'thirdparty', 'third_party', '_deps', 'vendor', 'external', 'runtime',
    'offline', 'packages', 'obj', 'bin', 'generated',
}
PATTERNS = [
    ('CXX-001', re.compile(r'\benum\s+(?:class|struct)\b')),
    ('CXX-003', re.compile(r'\bthrow\b(?!\s*\()|\btry\b|\bcatch\s*\(')),
    ('CXX-004', re.compile(r'\bdynamic_cast\s*<|\btypeid\s*\(')),
    ('CXX-005', re.compile(
        r'\bstd\s*::\s*(?:vector|basic_string|string|wstring|u8string|u16string|'
        r'u32string|list|forward_list|deque|map|multimap|unordered_map|'
        r'unordered_multimap|set|multiset|unordered_set|unordered_multiset|'
        r'function|shared_ptr|unique_ptr|weak_ptr|make_shared|make_unique|'
        r'packaged_task|async|filesystem)\b')),
]
STREAM_HEADERS = {
    'iostream', 'sstream', 'fstream', 'ios', 'iosfwd', 'istream', 'ostream',
    'streambuf', 'iomanip', 'syncstream',
}
C_WRAPPER_HEADERS = {
    'cassert', 'cctype', 'cerrno', 'cfloat', 'cinttypes', 'climits', 'clocale',
    'cmath', 'csetjmp', 'csignal', 'cstdarg', 'cstddef', 'cstdint', 'cstdio',
    'cstdlib', 'cstring', 'ctime', 'cuchar', 'cwchar', 'cwctype',
}


@dataclass(frozen=True)
class Finding:
    rule: str
    path: str
    line: int
    fingerprint: str
    example: str

    def key(self):
        return self.rule, self.path, self.fingerprint


def mask_non_code(text, language='cpp'):
    """Blank comments/literals, retaining offsets/newlines for useful diagnostics.

    This is lexical checking, not a preprocessor or a C++ parser. Raw literals,
    escaped newlines, comments and CMake bracket arguments are handled here.
    """
    result = list(text)
    size = len(text)
    i = 0

    def blank(start, end):
        for offset in range(start, end):
            if result[offset] not in '\r\n':
                result[offset] = ' '

    while i < size:
        start = i
        if language == 'cmake':
            bracket_at = i + 1 if text[i] == '#' else i
            bracket = re.match(r'\[(=*)\[', text[bracket_at:bracket_at + 100])
            if bracket:
                closing = ']' + bracket.group(1) + ']'
                end = text.find(closing, bracket_at + len(bracket.group(0)))
                i = size if end < 0 else end + len(closing)
                blank(start, i)
                continue
            if text[i] == '#':
                end = text.find('\n', i)
                i = size if end < 0 else end
                blank(start, i)
                continue
        else:
            if text.startswith('//', i):
                # Backslash-newline splicing precedes C++ line-comment parsing.
                end = i
                while True:
                    end = text.find('\n', end)
                    if end < 0:
                        end = size
                        break
                    previous = end - 1
                    if previous >= 0 and text[previous] == '\r':
                        previous -= 1
                    if previous < 0 or text[previous] != '\\':
                        break
                    end += 1
                i = end
                blank(start, i)
                continue
            if text.startswith('/*', i):
                end = text.find('*/', i + 2)
                i = size if end < 0 else end + 2
                blank(start, i)
                continue
            raw = re.match(r'(?:u8|u|U|L)?R"([^\s()\\]{0,16})\(', text[i:i + 40]) if text[i] in 'RuUL' else None
            if raw:
                closing = ')' + raw.group(1) + '"'
                end = text.find(closing, i + len(raw.group(0)))
                i = size if end < 0 else end + len(closing)
                blank(start, i)
                continue
        if text[i] == '"' or (language == 'cpp' and text[i] == "'"):
            # Do not mistake C++ digit separators for character literals.
            if text[i] == "'" and i > 0 and text[i - 1].isalnum() and i + 1 < size and text[i + 1].isalnum():
                i += 1
                continue
            quote = text[i]
            i += 1
            while i < size:
                if text[i] == '\\':
                    i += 2
                elif text[i] == quote:
                    i += 1
                    break
                else:
                    i += 1
            i = min(i, size)
            blank(start, i)
            continue
        i += 1
    return ''.join(result)


def inspect_text(relative, text):
    path = Path(relative)
    cmake = path.name.lower() == 'cmakelists.txt' or path.suffix.lower() == '.cmake'
    code = mask_non_code(text, 'cmake' if cmake else 'cpp')
    findings = []

    def record(rule, start, end):
        line = code.count('\n', 0, start) + 1
        first = code.rfind('\n', 0, start) + 1
        last = code.find('\n', end)
        if last < 0:
            last = len(code)
        context = re.sub(r'\s+', ' ', code[first:last]).strip()
        fingerprint = hashlib.sha256(context.encode('utf-8')).hexdigest()[:24]
        findings.append(Finding(rule, relative.replace('\\', '/'), line,
                                fingerprint, context[:140]))

    if cmake:
        for match in re.finditer(r'\badd_custom_target\s*\(', code, re.IGNORECASE):
            record('BUILD-001', match.start(), match.end())
        for match in re.finditer(r'\b(?:enable_testing|add_test)\s*\(|\binclude\s*\(\s*CTest\b', code, re.IGNORECASE):
            record('WORK-002', match.start(), match.end())
        return findings

    # Track namespace definitions through ordinary braces; aliases are not scopes.
    openings = {}
    stack = []
    for token in re.finditer(r'\bnamespace\b|[{}]', code):
        if token.group(0) == 'namespace':
            definition = re.match(r'\s*([A-Za-z_]\w*(?:\s*::\s*(?:inline\s+)?[A-Za-z_]\w*)*)?\s*\{', code[token.end():])
            if definition:
                brace = token.end() + definition.end() - 1
                openings[brace] = (token.start(), definition.group(1))
        elif token.group(0) == '{':
            scope = openings.get(token.start())
            if scope:
                start, name = scope
                if name is None or '::' in name or any(stack):
                    record('CXX-008', start, token.end())
            stack.append(scope is not None)
        elif stack:
            stack.pop()

    for rule, pattern in PATTERNS:
        for match in pattern.finditer(code):
            record(rule, match.start(), match.end())
    # The directive must be code; parse its original spelling to retain quotes.
    for directive in re.finditer(r'^[ \t]*#[ \t]*include\b', code, re.MULTILINE):
        include = re.match(r'\s*[<"]([^>"\n]+)[>"]', text[directive.end():])
        if include:
            header = include.group(1)
            rule = 'CXX-002' if header in STREAM_HEADERS else 'CXX-006' if header in C_WRAPPER_HEADERS else None
            if rule:
                record(rule, directive.start(), directive.end())
    return findings


def scan(root):
    findings = []
    for directory, children, files in os.walk(root, followlinks=False):
        children[:] = sorted(name for name in children if name.lower() not in EXCLUDED
                             and not name.lower().startswith('cmake-build-')
                             and not Path(directory, name).is_symlink())
        for name in sorted(files):
            path = Path(directory, name)
            if path.is_symlink() or name.startswith('amalgamated.') or name.endswith(('.bin.h', '.bin.cpp')):
                continue
            if path.suffix.lower() not in CPP_SUFFIXES | {'.cmake'} and name.lower() != 'cmakelists.txt':
                continue
            findings.extend(inspect_text(path.relative_to(root).as_posix(),
                                         path.read_text(encoding='utf-8-sig')))
    return sorted(findings, key=lambda item: (item.path, item.line, item.rule))


def source_test_files(root):
    paths = []
    excluded = EXCLUDED - {'.codex', '.agents'}
    for directory, children, files in os.walk(root, followlinks=False):
        children[:] = sorted(name for name in children if name.lower() not in excluded
                             and not name.lower().startswith('cmake-build-')
                             and not Path(directory, name).is_symlink())
        for name in files:
            path = Path(directory, name)
            relative = path.relative_to(root)
            in_tests = any(part.lower() in {'test', 'tests'} for part in relative.parts[:-1])
            test_name = (re.match(r'(?i)(?:tests?|test[-_].*|.*[-_.]tests?)$', path.stem)
                         or re.search(r'(?:Tests?|Test[A-Z]\w*)$', path.stem))
            if in_tests or (test_name and path.suffix.lower() in CPP_SUFFIXES | {'.py', '.ps1', '.cs', '.cmake'}):
                paths.append(relative.as_posix())
    return sorted(paths)


def counts(findings):
    return Counter(item.key() for item in findings)


def load_baseline(path):
    data = json.loads(path.read_text(encoding='utf-8-sig'))
    if data.get('version') != 1:
        raise ValueError('Unsupported baseline version')
    result = Counter()
    for item in data['entries']:
        if int(item['count']) < 1:
            raise ValueError('Baseline counts must be positive')
        result[(item['rule'], item['path'], item['fingerprint'])] += int(item['count'])
    return result


def new_findings(findings, baseline):
    available = baseline.copy()
    new = []
    for item in findings:
        if available[item.key()] > 0:
            available[item.key()] -= 1
        else:
            new.append(item)
    return new


def write_baseline(path, findings):
    grouped = counts(findings)
    examples = {item.key(): item for item in findings}
    entries = []
    for key, count in sorted(grouped.items()):
        item = asdict(examples[key])
        item['count'] = count
        entries.append(item)
    data = {'version': 1, 'created': date.today().isoformat(),
            'purpose': 'Existing cleanup debt; not permission for new violations.',
            'entries': entries}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--strict', action='store_true')
    parser.add_argument('--report', type=Path)
    parser.add_argument('--write-baseline', type=Path,
                        help='Initial inventory only; refuses to overwrite an existing baseline.')
    parser.add_argument('--prune-baseline', action='store_true',
                        help='Remove resolved debt only; fails if new violations exist.')
    args = parser.parse_args(argv)
    root = args.root.resolve(strict=True)
    if not root.is_dir():
        raise ValueError('Root must be a directory')
    findings = scan(root)
    forbidden = source_test_files(root)
    if forbidden:
        for relative in forbidden:
            print(f'{relative}: WORK-002: Tests belong only under the build directory.')
        return 1
    current = counts(findings)
    if args.write_baseline:
        if args.prune_baseline or args.strict:
            raise ValueError('Initial inventory cannot be combined with strict/prune')
        if args.write_baseline.exists():
            raise ValueError('Refusing to overwrite a baseline; use authorized pruning for cleanup.')
        write_baseline(args.write_baseline, findings)
        print(f'Initial inventory: {len(findings)} findings in {len({item.path for item in findings})} files.')
        return 0
    baseline_path = args.baseline or root / '.codex/checks/legacy-baseline.json'
    if not args.strict and not baseline_path.is_file():
        raise ValueError(f'Missing baseline: {baseline_path}. No implicit baseline creation.')
    baseline = Counter() if args.strict else load_baseline(baseline_path)
    new = new_findings(findings, baseline)
    resolved = baseline - current
    if args.prune_baseline:
        if args.strict or new:
            raise ValueError('Pruning requires baseline mode with zero new violations.')
        write_baseline(baseline_path, findings)
    for item in new[:40]:
        print(f'{item.path}:{item.line}: {item.rule}: {item.example}')
    if len(new) > 40:
        print(f'... {len(new) - 40} more; use --report for the full list.')
    summary = Counter(item.rule for item in findings)
    print(f'{root.name}: {len(findings)} existing/current findings; {len(new)} new; '
          f'{sum(resolved.values())} resolved baseline occurrences.')
    print('Rule counts: ' + ', '.join(f'{rule}={count}' for rule, count in sorted(summary.items())))
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps({'root': str(root), 'new': [asdict(item) for item in new],
                                          'counts': dict(summary), 'resolved': sum(resolved.values())},
                                         indent=2) + '\n', encoding='utf-8')
    return 1 if new else 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError) as error:
        print(f'Convention check failed: {error}', file=sys.stderr)
        sys.exit(2)
