---
paths:
  - "plugins/sideman/ui/**"
  - "design/**"
---
# UI rules

- Follow design/UX_SPEC.md and design/tokens.json exactly; DesignTokens.h is generated (tools/design/generate_tokens.py).
- Motion only through Motion.h (token durations, Reduce motion respected); blur only on cached layers.
- UI copy lives in Strings.h (content-library text in engine/prompts/*.json); plain language; every error has what/why/fix.
- Sideman-only language (plan §5.8): no model, library or technique names anywhere in the UI; never show engine
  error text verbatim; run tools/ci/check_ui_terms.py.
- Every interactive control gets a tooltip from the catalogue (plan §6.8, Appendix J; `tip.<area>.<control>` IDs),
  also used as its accessible description. Guidance never blocks Generate and never shifts the layout.
- Keyboard order follows the visual flow.
- Any visual change updates T7 baselines only after owner approval.
