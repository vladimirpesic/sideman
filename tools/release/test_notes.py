#!/usr/bin/env python3
"""T1 tests of tools/release/notes.py (task P9.1). Standard library only."""

from __future__ import annotations

import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import notes  # noqa: E402

CHANGELOG = """# Changelog

## [Unreleased]

### Added

- Listen while playing.

## [1.0.0] - 2027-01-15

### Added

- The first release.

## [0.9.0] - 2026-12-30

- A pre-release.
"""


class NotesTests(unittest.TestCase):
    def test_a_release_gets_its_own_section(self) -> None:
        self.assertEqual(notes.notes("1.0.0", CHANGELOG), "### Added\n\n- The first release.\n")

    def test_a_release_candidate_falls_back_to_its_release_then_unreleased(self) -> None:
        self.assertIn("The first release", notes.notes("1.0.0-rc.2", CHANGELOG))
        self.assertIn("Listen while playing", notes.notes("1.1.0-rc.1", CHANGELOG))

    def test_a_release_without_notes_is_refused(self) -> None:
        with self.assertRaises(SystemExit):
            notes.notes("1.1.0", CHANGELOG)

    def test_the_project_changelog_has_an_unreleased_section(self) -> None:
        text = (notes.ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("Unreleased", notes.sections(text))


if __name__ == "__main__":
    unittest.main()
