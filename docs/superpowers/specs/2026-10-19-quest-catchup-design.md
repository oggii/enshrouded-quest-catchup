# Enshrouded Quest Catch-Up: design

Date: 2026-10-19. Status: approved; revised 2026-10-19 after research step R1 (see
"Vanilla quest model").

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

## Vanilla quest model (research R1, 2026-10-19)

Enshrouded 1.0 already has world quests with per-character credit:

- A completed quest step credits every character **in range** of the player who completed it
  (roughly nameplate range): quest log, XP, rewards.
- Characters out of range or offline get the step marked **missed** in their journal.
- Per character, the journal's missed section can switch on **personal progression**, which
  lets that player replay missed quests and earn their rewards and XP.

Names in the server exe that match: `WorldQuest`, `PlayerQuest`, `PlayerQuestProgressionMode`,
`SetPersonalQuestProgressionEvent`, `isCompletedPersonal`, `trigger_quest_rewards`, "Also
generate player knowledge for personal quest progression.", "Reference to the JournalDirectory
to generate world knowledge for completed Quests". Quest completion runs through the knowledge
system (quest XP arrives as ExperienceSourceType 3 from `FUN_1401b7530`, see Shared XP).

Sources: evlbox.com/docs/game-servers/enshrouded/quest-progression, Steam discussion
4353373056338902325, patchnotebook.com/enshrouded/quest-progression-multiplayer.

## Approach

Use the game's own credit path (user decision 2026-10-19, replaces the earlier own world list):

1. **Online players:** widen the game's "credit characters in range" step so it credits every
   online character, wherever they are.
2. **At login:** for the joining character's quests the game has marked missed, run the same
   credit path, so the game pays XP, items, recipes, unlocks and updates the journal.

The game itself decides what a character lacks, so quests completed before the mod was
installed are caught up automatically.

Fallback, only if research shows the credit path cannot be widened or re-run for some reward
type: record the concrete reward of a completion (XP amount, item ids and counts, recipe ids)
and pay it through the matching primitive. Decided with the user after research step R6.

## Components

Each unit has one job and its own file(s). Same layout and idioms as enshrouded-shared-xp.

1. **Loader** (`proxy`): the DLL poses as a system DLL the server imports, but not
   `powrprof.dll` (taken by Shared XP). Candidates: `dinput8.dll` (server imports only
   `DirectInput8Create`), `dbghelp.dll` (only `MiniDumpWriteDump`); chosen in research R5.
   It forwards every export to the real library in System32. Wine needs `WINEDLLOVERRIDES`.
2. **Scanner** (`scan`): build check and byte-pattern search; every pattern must match exactly
   once, else nothing is hooked. Shared with the selftest exe.
3. **Range hook** (`credit`): at the game's in-range check during quest credit, treats every
   online character as in range, filtered by the quest-type switches.
4. **Login catch-up** (`catchup`): when a character joins, reads its missed quests and queues
   them; the queue runs on the game thread from a per-tick hook, one quest per
   `GrantDelaySeconds`, through the game's credit path.
5. **Join record** (`joins`): pure logic, unit-tested. Remembers when the mod first saw each
   character (stable id) for `NewPlayersCatchUp=0`; persisted to `questcatchup-joins.json`
   next to the server exe.
6. **Config and log** (`config`, `log`): `questcatchup.ini`, `questcatchup.log`.

## Data flow

**A quest step is completed by character X.**
1. The game credits characters in range. The range hook makes every online character count
   as in range, if the quest's type is switched on.
2. The game pays each of them as usual: journal, XP, items, recipes, unlocks, sync.

**Character Y logs in.**
1. The mod reads which quests the game has marked missed for Y.
2. It filters them by the switches and by the new-player rule.
3. It credits them in journal order (quest chains arrive in order) through the game's credit
   path, spaced by `GrantDelaySeconds`.

**New characters.** The join record stores when the mod first sees a character. With
`NewPlayersCatchUp=0` a character is only caught up on quests completed after that time; with
`1` it is caught up on everything it has missed. If the game does not store when a quest was
completed, `NewPlayersCatchUp=0` means: no login catch-up on the first login, only on later
logins for quests missed since. Research R2 settles which one applies.

**Personal progression.** A character in personal progression mode is left alone: no range
widening, no login catch-up. The player chose to play the quests themselves.

**Identity.** The entity id Shared XP uses is per session. The join record keys characters by
a stable id found in research (character id preferred over Steam id).

**Together with Shared XP.** Shared XP 1.1 gets a `ShareQuestXp` switch (default 1, current
behaviour). The Quest Catch-Up README tells admins to set it to 0, so quest XP comes once,
through the quest credit. Mining, exploration and lore XP keep being shared by Shared XP.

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
- The game rejects a credit: logged once, not retried until the next login.
- Game memory is read through SEH-guarded helpers; a bad pointer skips one event.
- Join record file: written to a temp file, then renamed. A file that does not parse is moved
  to `questcatchup-joins.json.bad` and the mod starts with an empty record without
  overwriting it.
- First use on a live world: world backup, then `DryRun=1`, then on.

## Research phase

Static work on the server exe (Ghidra headless, as for Shared XP), then evening rounds with the
user on the test server `enshrouded-test` (oggi, port 15638), which is started for each round
and stopped afterwards.

1. R1 Vocabulary (done 2026-10-19): vanilla world/personal quest model, see above.
2. R2 Quest state: per-character quest and missed state, quest id format, quest type, whether
   a completion time is stored.
3. R3 Credit path: the code that credits characters in range when a step completes, and the
   range check inside it.
4. R4 Login and identity: where a joining character's quest state arrives, the stable id.
5. R5 Loader DLL choice.
6. R6 Feasibility: widening the range check, and re-running the credit for one missed quest of
   one character (probe DLL, test server only).

Go/no-go after R6 with the user: game credit path, or the reward fallback for blocked types.

## Testing

- Unit tests for the join record and the missed-quest filter: type filters, new-player rule,
  ordering, save/load round trip, corrupt file.
- Selftest exe: maps a server exe from disk and checks the build and all patterns.
- Evening round 1: user completes 1–2 quests; a probe DLL logs the credit path and the range
  check (R2–R4).
- Evening round 2 (no second person needed): character A completes a quest, character B logs
  in and must get it from its missed list.
- Evening round 3: restart, `NewPlayersCatchUp=0`, `DryRun=1`, personal progression left alone.
- Later, with a second person: range widening for an online player far away.
- Live only after these rounds and the user's go: world backup, `DryRun=1`, then on.

## Out of scope

- Undoing grants.
- Catching up world state (NPC rescues, flame level); the world already shares it.
- Combat XP and non-quest XP (Shared XP covers sharing those).
