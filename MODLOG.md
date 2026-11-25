# MODLOG

Journal of verified facts. Server build 25988414 (enshrouded_server.exe sha256 b627639c…, image
base 0x140000000). Decompiled output and binaries stay in `C:\claudino\enshrouded-xpshare-re`.
"Verified" means read in decompiled code or measured; guesses are marked as such.

## 2026-10-19: vanilla quest model (R1)

- Server strings: `WorldQuest`, `PlayerQuest`, `PlayerQuestProgressionMode`
  (`isInPersonalProgressionMode`, `changeCounter`), `SetPersonalQuestProgressionEvent`,
  `isCompletedPersonal`, `isMainQuest`, `QuestType`, `QuestSourceType`, `JournalQuestReward`,
  `QuestRewardResource`, "Also generate player knowledge for personal quest progression.",
  "Reference to the JournalDirectory to generate world knowledge for completed Quests".
  Client strings add `missedWorldQuestSectionLabel`, `allMissedWorldQuestsCompleted`,
  `TogglePersonalProgressionMode`.
- Public descriptions (evlbox, Steam, patchnotebook): a completed step credits characters in
  range, others get it marked missed; per character, personal progression lets a player replay
  missed quests for rewards and XP.
- No server setting for quest sharing in `enshrouded_server_readme.txt` (only
  `experienceExplorationQuestsFactor`).

## 2026-10-19: reward and knowledge code (R2/R3, static)

- ECS rows that emit `ecs.XPGainedEvent` (`.rdata` rows `{?, 0x1412b1840, 0xd, name, len, fn}`):
  `impact_simulation` 0x140191670, `trigger_item_set_rewards` 0x1401b67a0,
  `trigger_quest_rewards` 0x1401b7280, `update_knowledge_system_server` 0x1401b7530,
  `combat_experience_source` 0x1400ec5c0.
- `trigger_quest_rewards` (FUN_1401b7280) polls: for each player entity (flag 0x20), it walks
  the quest reward table (entries of 0x2c bytes, at most 50 per tick, round-robin cursor per
  entity at `[FUN_140a1f690(db)+ (entity-1)*8]`). Per entry it queries two knowledge states
  through FUN_140a20dc0 with scope `{2, 1}`: the reward key (built by FUN_140a1d640:
  `{id, 1, 0x102}`) must be not set, the condition knowledge must be set. Then it pays through
  FUN_1401b5490 (the knowledge-grants function Shared XP hooks for quest XP).
  Consequence: rewards follow the player's knowledge state; whoever has the condition
  knowledge and not the reward knowledge gets paid by the game on the next ticks.
- Knowledge state lookup FUN_140a1bd50(out, state, ctx, key, entity, scope):
  - `state+0x40` header: `+4` = number of world booleans, `+8` = number of world counters.
  - Booleans are 2 bytes per knowledge. World-scoped ones (`entry+0x11 == 0`) live in
    `state+0x110`; player-scoped ones in the player record's array (`record+0`), index
    `entry+0xc - header+4`.
  - Player records: `state+0x160`, stride 0x78, indexed by `entity-1`; `+0x74` personal mode
    flag (guess, matches `isInPersonalProgressionMode`), `+0x76` record active.
  - Scope 2 always reads the second byte of the pair; scope 1 reads it only when the player is
    in personal mode; otherwise the first byte.
  - Byte flags: bit 1 (0x02) = present, bit 2 (0x04) = value (FUN_140a20e00 returns
    `(b >> 2) & 1`).
  - Counters (`entry+0x10 > 5`) live in `state+0x138` (world) or `record[5]` (player).
- `update_knowledge_system_server` (FUN_1401b7530) collects unlock events (callback
  LAB_1401b5440), applies them (FUN_140a20250 and the FUN_1409911b0 … FUN_140995360 stages),
  adds XP through FUN_1401950f0 and emits event 0x5d5171db. The function that sets a knowledge
  bit is not identified yet.

Open: the setter, where "missed" is stored, the in-range check, the stable character id.

## 2026-10-19: probe DLL and the knowledge table (R5, measured)

- Loader: `dinput8.dll` (6 exports, not in KnownDLLs; the server imports only
  `DirectInput8Create`). Probe and Shared XP (`powrprof.dll`) load side by side on a Windows
  dedicated server; both hook and the server reaches Host_Online.
- Measured on a fresh Windows server (no players): knowledge state header `+4` = 1895 world
  pairs, `+8` = 72 world counters, descriptors at `header+0x10+[header+0x10]`, count at
  `header+0x14` = 5280, 0x30 bytes each: `+0` name {int32 offset from the field, uint32
  length}, `+8` id (hash), `+0xc` index, `+0x10` type (3 bool, 4 bool, 5 counter?), `+0x11`
  player-scoped flag.
- Scopes: 1895 world entries, 3385 player entries; 1858 ids exist in both (world entry plus a
  player twin with the same id: quest steps, NPC unlocks `_WK`, hints, journal pages). World
  only: flame altar and mother flame levels, NPC placement. Player only: item sets, map
  reveals, personal outfits. Hypothesis: "missed" = world entry set, player twin not set.
  Full list: `enshrouded-xpshare-re/knowledge-25988414.txt`.
- During world load the world pairs go `00 00 -> 02 02` (present) and some `-> 06 06`
  (present + value).
- Test server prepared (stopped): `dinput8.dll` probe in `/mnt/hdd4t/enshrouded-test/server/`,
  `WINEDLLOVERRIDES=powrprof=n,b;dinput8=n,b` (backup `compose.yaml.bak-preprobe`).

## 2026-10-19 14:02: test server start with the probe (round 1 not played)

- Probe on Wine: hooks installed, same layout as on Windows (1895/72/5280); world base
  89 pairs with the value bit.
- Hook-site conflict: the probe hooked the login site first, so the Shared XP admin build
  (test server only) found its own login pattern 0 times and switched its admin functions off.
  Rule for the real mod: never hook a site another of our mods hooks (Shared XP public hooks
  commit_read 0xcf018, mining 0x226cbc, knowledge 0x1b566a, add_helper 0x1950f0); if a shared
  site is unavoidable, both must tolerate an existing jmp there.
- User stopped the server before playing; no player logged in. Log kept as
  `questcatchup-probe-r1a.log` on the test server.

## 2026-11-25: probe v2 on the test server (build 26430253), round 2 (measured)

- Probe now supports 25988414, 26083076, 26430253 (knowledge lookup code identical in all three)
  and hooks only the lookup entry; players come from its 5th argument (entity). No conflict with
  xpshare (admin login hook) or the Live Map.
- Character records: `record+0x76` = 1 while the character's knowledge is loaded; on logout all
  player pairs are cleared, on login refilled. The flag turns 1 a few seconds BEFORE the pairs
  are filled (the dump 4 s after the flag was empty once); the server's own login line comes
  later. Entity ids are reused (the same character was entity 1 in every session).
- Player pair bytes: byte 0 = what the character sees (world progress), byte 1 = what the
  character earned itself. `06 02` (byte 0 value, byte 1 present only) = "missed". User's
  character: 518 byte-0 values, 197 byte-1 values, 324 `06 02` pairs; the journal however
  lists only ONE missed quest ("Claim A Spot For Your Base", main quest, 1000 XP, "World Quest -
  Has already been completed by another character in this world"). Most `06 02` pairs are
  unlocks, hints and journal pages, not quests.
- Test grant: byte 1 of `NPC_Flame_Hint01_Base_built_Journal_completed` (player pair 3096) set
  from 02 to 06 by a plain memory write. Within 0.5 s the server paid the quest: xpshare logged
  `GAIN entity 1 +1000 XP (Quest, knowledge)`; in game the XP arrived and the journal showed the
  quest completed.
- After logout/login the pair was back at `06 02` (the raw write is not saved with the
  character) and the quest was listed under missed again; the 1000 XP stayed. A second write of
  the same byte paid no XP again (the game remembers the payout).
- Next: find the game's setter for a player knowledge value (so the change is saved and synced
  properly), or re-apply at every login; check which `06 02` pairs are quest completions.

## 2026-11-25: Quest Catch-Up 1.0.0 on the test server (build 26430253, measured)

- New character, world with progress. The character was entity 1; its pairs were all zero
  while it was in character creation (10:01), filled when it spawned (10:03).
- 10:03:04 to 10:03:32: 423 entries caught up (25 per 2 s scan). xpshare logged 8 quest gains,
  530000 XP at the test admin role's quest factor 100 (about 5300 base XP).
- Relog at 11:09 and 11:15: 377 entries set again each time (46 of the 423 were saved with the
  character), 0 XP. In game: journal, map and hints normal (user).
- Shared XP would share that catch-up XP to every other player online; Shared XP 1.1.6 adds
  `ShareQuestXp=0` for servers with both mods.
