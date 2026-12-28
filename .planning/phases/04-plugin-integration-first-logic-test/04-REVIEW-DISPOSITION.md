---
phase: 04-plugin-integration-first-logic-test
review: 04-REVIEW.md
updated: 2026-12-27
---

# Phase 4 Review Disposition

| Finding | Severity | Disposition | Note |
|---------|----------|-------------|------|
| WR-01 | warning | fixed | b9daf2f: locale-independent parse (readDoubleValue). Test e87e56a round-trips under de_DE. |
| WR-02 | warning | fixed | 94605fc: probe shared, logger destroyed on the message thread when the processor dies elsewhere. Contract test e41f5c1 (a crash cannot be forced deterministically). |
| WR-03 | warning | fixed | 4712ec8: only PARAM children count; others are removed. Test 5748f8a. |
| WR-04 | warning | accepted | reset() clears band state and the reduction at once. That is what AU Reset means, and hosts call it at transport discontinuities where the audio already jumps. Revisit only if Charlie hears a click in Logic (protocol steps 3 and 6). |
| IN-01 | info | fixed | 4855e2f: non-finite key samples are silence in the monitor. The bypass test's NaN-wet case (803d3d9) now has no NaN source; the exact-dry branch stays as defence in depth and settled bypass is still checked bit for bit. |
| IN-02 | info | fixed | 2151a99: invalid sample rates fall back to 48 kHz. Test 36061a0 checks the 10 ms bypass ramp at 0, -48000 and NaN. |
| IN-03 | info | accepted | The allocation counter sees operator new only. Documented in tests/alloc_counter.cpp; the processor uses fixed arrays and cached atomics by construction. |
| R3 (orchestrator) | info | deferred | tests/golden/params.golden compares libm-derived defaults and skews at 9 digits. Same machine is exact; check on the first CI run (Phase 8) and compare numerically if a runner differs. |

## Second review (04-REVIEW-2.md: editor and diagnostics)

| Finding | Severity | Disposition | Note |
|---------|----------|-------------|------|
| WR-01 | warning | fixed | Shelf markers sit at half gain, on the curve. Test: "a band's marker sits on its own curve". |
| WR-02 | warning | fixed | "12,000" in a frequency field is 12 kHz. Decimal commas still work elsewhere. |
| WR-03 | warning | fixed | The extracted pluginval.app must be intact and signed by Tracktion. A tampered and a re-signed copy were both rejected. |
| IN-01 | info | fixed | The curve repaints on a sample-rate change. No automated test for the repaint itself. |
| IN-02 | info | fixed | "1.5 sec" is 1500 ms. |
| IN-03 | info | fixed | A missing build now prints a FAIL line. |
