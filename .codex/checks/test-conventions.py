#!/usr/bin/env python3
"""Meaningful scanner/baseline fixtures; no native build or source changes."""

from pathlib import Path
import tempfile
import unittest

import importlib.util
import sys

spec = importlib.util.spec_from_file_location('conventions', Path(__file__).with_name('check-conventions.py'))
checks = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = checks
spec.loader.exec_module(checks)


class ConventionTests(unittest.TestCase):
    def rules(self, text, path='src/example.cpp'):
        return [item.rule for item in checks.inspect_text(path, text)]

    def test_wrapper_enum_is_allowed(self):
        self.assertEqual([], self.rules('struct State { enum Enum { Idle, Busy, Count }; };'))
        self.assertEqual([], self.rules('struct Flags { enum : uint32_t { Dirty = 1 }; };'))

    def test_scoped_enum_both_spellings_and_whitespace(self):
        self.assertEqual(['CXX-001', 'CXX-001'], self.rules('enum\nclass A {}; enum /* note */ struct B {};'))

    def test_cpp_literals_comments_and_splicing(self):
        text = '''// enum class Fake {}; \\
throw 2;
/* try { std::vector<int> fake; } */
const char* a = "enum class Fake; \\\" catch(";
const char* b = u8R"token(enum class Fake {};\nthrow 2;)token";
const char c = '\\'';
int value = 1'000;
struct Valid { enum Enum { Good }; };
'''
        self.assertEqual([], self.rules(text))

    def test_real_code_after_raw_string_is_checked(self):
        self.assertEqual(['CXX-001'], self.rules('auto x = R"x(enum class Fake)x";\nenum class Real {};'))

    def test_native_language_rules(self):
        rules = self.rules('std::vector<int> x; std::filesystem::path y; try { throw 1; } catch (...) {}\nauto x = dynamic_cast<T*>(p); auto& t = typeid(T);')
        self.assertEqual(2, rules.count('CXX-005'))
        self.assertEqual(3, rules.count('CXX-003'))
        self.assertEqual(2, rules.count('CXX-004'))
        self.assertEqual([], self.rules('void* operator new(size_t, void*) throw();'))

    def test_include_rules_ignore_fake_directives(self):
        text = '#include <cstdio>\n#include <sstream>\n// #include <iostream>\nconst char* x = "#include <fstream>";\n#include "frost/error.h"\n'
        self.assertEqual(['CXX-006', 'CXX-002'], self.rules(text))

    def test_cmake_comments_strings_and_brackets(self):
        text = '''# add_custom_target(fake)
#[=[ add_custom_target(fake) ]=]
message("add_custom_target(fake)")
set(example [==[ add_custom_target(fake) ]==])
ADD_CUSTOM_TARGET (real)
add_custom_command(OUTPUT generated.bin)
'''
        self.assertEqual(['BUILD-001'], self.rules(text, 'CMakeLists.txt'))

    def test_baseline_is_a_counted_ratcheting_inventory(self):
        old = checks.inspect_text('src/a.cpp', 'enum class Old {};\n')
        baseline = checks.counts(old)
        moved = checks.inspect_text('src/a.cpp', '\n\nenum class Old {};\n')
        self.assertEqual([], checks.new_findings(moved, baseline))
        duplicate = checks.inspect_text('src/a.cpp', 'enum class Old {};\nenum class Old {};\n')
        self.assertEqual(1, len(checks.new_findings(duplicate, baseline)))
        renamed = checks.inspect_text('src/a.cpp', 'enum class New {};\n')
        self.assertEqual(1, len(checks.new_findings(renamed, baseline)))

    def test_scan_exclusions_and_managed_scope(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for relative in ['src/a.cpp', 'build/b.cpp', 'plugins/x/3rdparty/c.cpp', '.codex/fixture.cpp', 'ui/Test.cs', 'src/generated/d.cpp', 'shaders/program.bin.h']:
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('enum class Bad {};', encoding='utf-8')
            self.assertEqual(['src/a.cpp'], [item.path for item in checks.scan(root)])

    def test_baseline_round_trip_and_prune_cannot_add(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / 'test.cpp'
            source.write_text('enum class Old {};', encoding='utf-8')
            baseline = root / '.codex/checks/legacy-baseline.json'
            checks.write_baseline(baseline, checks.scan(root))
            self.assertEqual(0, checks.main(['--root', str(root)]))
            source.write_text('enum class New {};', encoding='utf-8')
            with self.assertRaises(ValueError):
                checks.main(['--root', str(root), '--prune-baseline'])
            source.write_text('struct Old { enum Enum { Ready }; };', encoding='utf-8')
            self.assertEqual(0, checks.main(['--root', str(root), '--prune-baseline']))
            self.assertEqual({}, checks.load_baseline(baseline))


if __name__ == '__main__':
    unittest.main()
