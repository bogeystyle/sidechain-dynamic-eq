# AU identity (FROZEN)

AU_TYPE=aufx
AU_SUBTYPE=Sdeq
AU_MANUFACTURER=Chrl

| Field | Value |
|-------|-------|
| PLUGIN_NAME | Sidechain Dynamic EQ |
| COMPANY_NAME | Charlie |
| Logic display name | Charlie: Sidechain Dynamic EQ |
| PRODUCT_NAME | SidechainDynamicEQ |
| BUNDLE_ID | com.chrl.sidechaindynamiceq |
| Minimum macOS | 12.0 |
| Frozen on | 2026-11-18 |
| Approval | Charlie: "whatever you recommend" (plan 01-02 Task 1); the orchestrator recommended and selected the `defaults` option |

**Changing any code breaks existing Logic projects. Never change these.**

## Version policy

- The version lives in `VERSION` (currently read by CMake and compiled into the plist).
- AU version integer = (major << 16) + (minor << 8) + patch, each segment below 256. `0.1.0` is 256.
- Bump the patch to force Logic to re-register a rebuilt plugin. Never change the codes above.
