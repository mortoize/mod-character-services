# Character Services validation — 2026-12-11

This report covers the priced English gossip interface and purchase consistency.
It uses the Playerbots companion core pinned in [the CI lock](../ci/sources.lock.json).
The production Monster stack was not deployed by these checks.

| Requirement | Evidence |
|---|---|
| Explain services without decorative service artwork | Actual 3.3.5a WorldSocket gossip packets contained four real service actions, short descriptions and optional money textures. Longer review explanations were NPC body text. |
| Keep the price visible when payment is unavailable | A level-1 appearance review displayed 62 silver 50 copper and an insufficient-funds explanation; its only action was Back. |
| Commit exactly the confirmed price and pending service | A real purchase changed 1,000,000 copper to 993,750 and persisted the appearance-change login flag in the same transaction. After logout the balance and pending flag remained. |
| Prevent a stale selection from charging twice | The replay left persisted gold and flags unchanged; `CharacterServicePolicyTest.ConfirmationPersistsExactPriceOnceAndBlocksReplay` also checks the purchase contract directly. |
| Keep simultaneous players' quotes separate | Two real socket sessions at the same NPC received different level-scaled name-change prices: 31 silver 25 copper at level 1, and 25 gold at level 80. The poor player had only Back; the funded player had Confirm and Back. |
| Reject disabled or changed saved quotes | `CharacterServicePolicyTest.ReloadLevelAndPriceChangesRequireANewConfirmation` verifies level, price, revision and global-disable rejection. Removing the global purchase guard in a private mutation was detected by this test. |

All eight `CharacterServicePolicyTest` cases passed in the integrated core test
target. The standalone CI also checks exact test multiplicity, execution status,
and the absence of skipped or failed policy cases.

The database migration adds the explanatory `npc_text` records; it does not reset
existing NPC placements. Existing base SQL remains governed by the normal updater
history and is not reapplied on every server start.

The wire-level checks exercise the actual NPC script, shared core packet format
and database adapter. HD-client appearance and the final character-selection
name/appearance/race/faction conversion remain client acceptance checks.
