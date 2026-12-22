# Changelog

## v1.7.7 — Unique weapon ownership & relog persistence

- Unique weapons (`cat 8`) are now bound to upstream weapon-kit hashes (`kitHash`): 113 of 115 mapped directly from `Matotoru/LootGoblinTracker` `unique_weapons.json`, and the remaining two (`unique-weapon-017` Cockroach Xtreme 556, `unique-weapon-082` Candy Suxxx Bat) matched manually.
- Added live ownership polling every 2 seconds: `IsDiscovered(0, 5, kitHash)` (`PROG_WEAPONS_UNIQUE`) plus Jason/Lucia inventory counts (`_INVENTORY_GET_INVENTORY_ID_FROM_PED` / `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID`), following the same approach as `HiddenMapBlips`' `syncDiscoveryAndBag`.
- All placements sharing the same weapon kit now hide together, including weapons previously hidden with `F3`; they stay hidden after relogging.

## v1.7.6 — Pause-map F3 fix

- `F3` on the Pause Map now rewrites the game's authoritative blip record (heap record matching the blip's position) instead of only editing the `CBlip` pool entry, which the game overwrote every frame.
- Hovered marker disappears immediately from the map and hover card; a readback verifies the target and restores non-matching candidates. The native `REMOVE_BLIP` cleanup runs when the map closes.

## v1.7.5 — F3 initial memory-hide attempt

- First attempt to hide the hovered blip by editing `CBlip` pool coordinates; verified ineffective because pool entries are rewritten from the authoritative record.

## v1.7.4 — Script-fiber native calls

- Moved all native calls (blip creation/removal, discovery queries, ground z) into a ViceHook script fiber; background thread now only reads memory/files and sets triggers.
- Fixed `F3` and collected-marker removal not taking effect when native functions were called from a custom thread.

## v1.7.3 — Rare vehicles native discovery

- The 214 rare-vehicle entries from `HiddenMapBlips` `native_guides.inc` are bound to their preset hashes and hidden via `IsDiscovered(0, 3, key)`.
- Markers without native Z use ground-height lookup.

## v1.7.2 — Rare vehicle data

- Replaced 319 community standout-vehicle markers with the original author's 214 natively verified rare-vehicle slots.

## v1.7.1 — Immediate removal on pickup

- Hide with `SET_BLIP_SCALE(0)` + `REMOVE_BLIP`, with thread retry while a marker is still present.

## v1.7.0 — Live collectible state

- Added per-row collectible hashes and direct reading of the game's `CCollectableManager` memory state, removing the dependency on `progress.json` for collected items.
- Lock boxes are bound to their possible card/series hashes and hide when fully collected.

## v1.6.x — Catalog expansion

- Added 118 loot boxes, magazine copy grouping (one collected copy hides all copies of the same book), `trustZ` handling for native Z values, F2 presets, and 12-category catalog layout (1,240 markers after dropping hidden packages and SCOOP containers).

## v1.0–v1.5 — Initial plugin

- Built from `HiddenMapBlips` native blip code to show all collectibles with Chinese labels, manual hover-hide (`F3`), and early progress-based auto-hide.
