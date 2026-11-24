---
phase: 03-dynamics-engine
review: 03-REVIEW.md
updated: 2026-11-24T12:00:00Z
---

# Phase 3 Review Disposition

| Finding | Severity | Disposition | Note |
|---------|----------|-------------|------|
| WR-01 | warning | fixed | 7c83c3f: the snap to 0 applies only on the way to rest, so a slow attack toward a tiny target now engages. Attack/release are clamped to [0, 10000] ms (`kMaxTimeMs`), so no coefficient reaches exactly 1.0. Tests are in 654aba5. |
| WR-02 | warning | fixed | 7c83c3f: threshold is clamped to [-100, +24] dB, keeping the knee well above the -120 dB detector floor, so silence never reads as over threshold. Test in 654aba5. |
| WR-03 | warning | fixed | 7c83c3f: `Band::setTuning` sanitizes once and does nothing when the tuning is unchanged, which matches D-18. `DetectorTuning` gains `operator==`. Test in 654aba5; it passed before the fix too, since this was a consistency fix, not a live bug. |
| IN-01 | info | deferred | The dead `DynamicEqEngine::sampleRate_` is tidied in Phase 4, when `prepare` is wired to the host rate. |
| IN-02 | info | deferred | Phase 4 adds a `static_assert` that the channel-count constants agree when the plugin bus layout is fixed, plus the `<cstddef>` include. |
| IN-03 | info | deferred | Stale detector state when key presence changes without an `externalKey` flip belongs to the Phase 4 DYN-05 no-sidechain fallback work. |
| IN-04 | info | deferred | The engine API contract (index clamping, `grTrace` length, null key channel) gets documented in Phase 4, when `processBlock` becomes its first real caller. |
| IN-05 | info | open | Test-side low risks (`crossingTime` returns 0 when the trace already starts past the level; a redundant initialiser). Revisit in the Phase 7 test hardening, or earlier if a timing test misbehaves. |
