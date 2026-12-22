# Sideman (by bass1st): agent instructions

Plan: docs/DEVELOPMENT_PLAN.md (owner-controlled). Status: docs/PROGRESS.md. Decisions: docs/DECISIONS.md.
Start every session by reading docs/PROGRESS.md, then the plan sections cited by the next open task.

## Identity

Plugin "Sideman", vendor "bass1st", bundle com.bass1st.sideman, manufacturer code B1st, plugin code Sdmn,
AU aufx/Sdmn/B1st, CLAP ID com.bass1st.sideman, engine "sideman-engine" (protocol 1). Formats VST3, AU, CLAP.
All names come from cmake/Product.cmake.

## Non-negotiable rules

- Production code only: no placeholders, stubs, mocks, fakes, TODO/FIXME/XXX, "not implemented" paths, dummy UI.
- Real tests only (plan §10). Never weaken a CI gate; fix the cause or ask the owner.
- Follow phases and task IDs in order (plan §12); update PROGRESS.md, DECISIONS.md (ADRs) and CHANGELOG.md per task.
- Commit directly to main; never create working, feature or phase branches (owner decision, ADR-023;
  overrides plan §0.2 rule 8).
- Ask the owner for credentials, recordings, approvals, identifiers, or when the plan/UX spec does not cover something.
- Licence: proprietary; JUCE under the JUCE 9 Starter licence. Never add GPL/AGPL code to shipped targets.
- UI language is Sideman-only (plan §5.8): never name the models, libraries or techniques in UI copy, tooltips,
  content JSON or user documents. Gate: python3 tools/ci/check_ui_terms.py
- Python tools: standard library only (sole exception: tools/transcribe/make_reference.py, run only by its CI workflow).

## Commands (Ubuntu 26.04 dev machine)

- Prerequisites: tools/dev/check_prereqs.sh
- Configure/build: cmake --preset dev-linux && cmake --build --preset dev-linux
- Tests: ctest --preset dev-linux -L unit | -L integration | -L hostload | -L visual | -L realmodel | -L accuracy
- Score/MIDI checks: python3 tools/ci/validate_musicxml.py && python3 tools/ci/check_smf.py (after the tests)
- Models for development: python3 tools/models/fetch_models.py --set ace-core --set ace-lm-0.6B --set ace-dit-base-Q8_0
- Plugin validation: pluginval --strictness-level 10 --validate ~/.vst3/Sideman.vst3
- CLAP validation: python3 tools/ci/run_clap_validator.py ~/.clap/Sideman/Sideman.clap
- REAPER acceptance: tools/reaper/run_acceptance.sh   (uses $SIDEMAN_REAPER_BIN)
- Before a PR: clang-format, python3 tools/ci/check_no_placeholders.py, python3 tools/ci/verify_pins.py,
  python3 tools/ci/check_ui_terms.py, python3 tools/licenses/generate_notices.py --check,
  python3 tools/design/generate_tokens.py --check, full local tests.

## Where things are

engine/ (HTTP API, jobs, ACE-Step adapter, audio post and key estimator, prompts, transcribe/) · notation/ (notes JSON, quantiser, MIDI/MusicXML)
plugins/common/ · plugins/sideman/ (processor, core, editor, ui/)
design/ (UX_SPEC.md, tokens.json, prototype/, reference/, baselines/) · tools/ · fixtures/ · installers/ · .github/workflows/
