# Enshrouded Quest Catch-Up: design

Date: 2026-10-19. Status: approved in brainstorming, waiting for spec review.

## Goal

A server-side mod for Enshrouded 1.0 dedicated servers. When any player completes a quest,
every other player gets that quest too: its XP, item rewards, recipes and knowledge, unlocks and
the quest log entry. Players who are online get it at once; players who are offline get it the
next time they log in. Nobody misses quest content because they were not online.

Separate mod, separate public repository and Nexus page, next to Enshrouded Shared XP
(`oggii/enshrouded-shared-xp`). Both run on the same server.

## Known constraints

- Characters are stored on the players' PCs, not on the server. The server can only change a
  character while that player is online, so offline players are served at their next login.
- Target: server build 25988414 (TimeDateStamp 1792148062). On any other build the mod does
  nothing and the server runs unmodded.
- Unknown at design time, answered by the research phase: where the server keeps a player's
  quest state, the quest id format, how main and side quests differ, which function completes
  a quest and pays its rewards, when a character's quest state reaches the server at login, and
  which stable id identifies a character across sessions.

## Approach

Primary (approach 1): call the game's own "complete quest" function for each player who lacks
the quest. The game then pays XP, items, recipes and unlocks, updates the quest log and syncs
the character, exactly as for a normal completion. A player who already has the quest is
recognised by the game's own quest state.

Fallback (approach 3), only if research shows approach 1 is blocked for some reward type:
approach 1 where it works, and for the blocked reward type the mod records the concrete reward
of a completion (XP amount, item ids and counts, recipe ids) and grants it through the matching
primitive. Rejected as the sole approach (approach 2): rewards alone leave the quest open, so a
player who later does the quest would be rewarded twice.

Decision point: after research step 4 the user decides between approach 1 and approach 3.

## Components

Each unit has one job and its own file(s). Same layout and idioms as enshrouded-shared-xp.

1. **Loader** (`proxy`): the DLL poses as a system DLL the server imports, but not
   `powrprof.dll` (taken by Shared XP). Candidate: `dbghelp.dll` (server imports only
   `MiniDumpWriteDump`, not a KnownDLL). It forwards every export to the real library in
   System32. Wine needs `WINEDLLOVERRIDES` for that name.
2. **Scanner** (`scan`): build check and byte-pattern search; every pattern must match exactly
   once, else nothing is hooked. Shared with the selftest exe.
3. **Quest observer** (`hooks`): reports "character C completed quest Q (type T)" and, at login,
   "character C has completed quests {…}".
4. **World list** (`registry`): pure logic, no game code, unit-tested. Holds every quest
   completed on this world (quest id, type, first completion time, order) and every known
   character (stable id, first seen time). Persisted to `questcatchup-world.json` next to the
   server exe.
5. **Granter** (`granter`): a queue of (character, quest). Runs only on the game thread, from a
   hook in the per-tick player update, one grant per `GrantDelaySeconds`.
6. **Config and log** (`config`, `log`): `questcatchup.ini`, `questcatchup.log` next to the
   server exe.

## Data flow

**A quest is completed by character X.**
1. Observer reports (X, Q, type).
2. World list adds Q if new and saves.
3. Every other online character that lacks Q and passes the filters is queued; the granter
   completes Q for it on the next eligible tick.

**Character Y logs in.**
1. Observer reads Y's completed quests; quests the world list does not know yet are added
   (this collects quests completed before the mod was installed, one login at a time).
2. Missing = world list minus Y's completed quests, filtered by the settings and by the
   new-player rule.
3. Missing quests are queued in the order they were first completed, so quest chains arrive in
   order, spaced by `GrantDelaySeconds`.

**New characters.** The world list records when it first sees a character. With
`NewPlayersCatchUp=0` a character only receives quests first completed after that time; with
`1` it receives everything.

**Identity.** Shared XP's entity id is per session and cannot be used. The world list keys
characters by a stable id found in research (character id preferred over Steam id, so two
characters on one Steam account are told apart).

**Together with Shared XP.** Shared XP 1.1 gets a `ShareQuestXp` switch (default 1, current
behaviour). The Quest Catch-Up README tells admins to set it to 0, so quest XP comes once,
through the quest itself. Mining, exploration and lore XP keep being shared by Shared XP.

## Settings (`questcatchup.ini`)

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | 1 | 0 = mod off |
| `MainQuests` | 1 | catch up main quests |
| `SideQuests` | 1 | catch up side quests |
| further quest types | 1 | one key per type the game distinguishes, named after research |
| `GrantXp` | 1 | pay the quest XP |
| `GrantItems` | 1 | pay item rewards |
| `GrantRecipes` | 1 | pay recipes and knowledge |
| `XpFactor` | 1.0 | factor on caught-up quest XP, 0 to 10 |
| `NewPlayersCatchUp` | 1 | 1 = new characters receive everything, 0 = only what is completed after they first joined |
| `GrantDelaySeconds` | 2 | gap between two grants to one character |
| `DryRun` | 0 | 1 = log what would be granted, grant nothing |
| `Log` | 1 | write the log |
| `LogEveryGrant` | 0 | 1 = one log line per grant |

The reward-type switches and `XpFactor` work by intercepting the reward payout while a grant
runs. If research shows a reward type cannot be intercepted, its switch is dropped and the
README says so.

## Error handling

- Unknown build or a pattern that does not match exactly once: nothing is hooked, the log says
  why, the server runs unmodded.
- Right before each grant: the character must still be online and still lack the quest.
- The game rejects a grant: logged once, marked as failed for that character, not retried
  until the next login.
- Game memory is read through SEH-guarded helpers; a bad pointer skips one event.
- World list file: written to a temp file, then renamed. A file that does not parse is moved to
  `questcatchup-world.json.bad` and the mod starts with an empty list without overwriting it.
- First use on a live world: world backup, then `DryRun=1`, then on.

## Research phase

Static work on the server exe (Ghidra headless, as for Shared XP), then evening rounds with the
user on the test server `enshrouded-test` (oggi, port 15638), which is started for each round
and stopped afterwards.

1. Quest state: where it lives per player, quest id format, quest type field.
2. Completion: the function that completes a quest and pays rewards; hook site for the
   observer.
3. Login and identity: when a character's quest state arrives, the stable character id.
4. Grant: can the completion function be called for another character safely.

Go/no-go after step 4: approach 1 or approach 3, decided with the user.

## Testing

- Unit tests for the world list: missing-quest computation, ordering, type filters, new-player
  cutoff, save/load round trip, corrupt file.
- Selftest exe: maps a server exe from disk and checks the build and all patterns.
- Evening round 1: user completes 1–2 quests, the mod logs candidate functions (research 1–3).
- Evening round 2: catch-up at login without a second person: character A completes a quest,
  logs out, character B logs in and must receive it.
- Evening round 3: server restart keeps the world list; `NewPlayersCatchUp=0` and `DryRun=1`
  behave as specified.
- Later, with a second person: immediate grant to an online player.
- Live only after these rounds and the user's go: world backup, `DryRun=1`, then on.

## Out of scope

- Undoing grants.
- Catching up world state (NPC rescues, flame level); the world already shares it.
- Combat XP and non-quest XP (Shared XP covers sharing those).
