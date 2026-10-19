# Quest Catch-Up: implementation plan

Spec: `docs/superpowers/specs/2026-10-19-quest-catchup-design.md`. Findings go into `MODLOG.md`
(verified facts only, with addresses for build 25988414). Binaries and decompiled output stay in
`C:\claudino\enshrouded-xpshare-re`, never in this repo.

## Phase R: research (static, then evening rounds)

- [x] R1 Quest vocabulary: vanilla world/personal quest model found (spec section
      "Vanilla quest model"); design switched to the game's credit path (user, 2026-10-19).
- [ ] R2 Quest state: per-character quest and missed state; quest id format; type field;
      stored completion time.
- [ ] R3 Credit path: code that credits characters in range when a step completes, the range
      check inside it; link to the Quest XP of `FUN_1401b7530`.
- [ ] R4 Login and identity: where a joining character's quest state reaches the server; the
      stable character id (player table `FUN_1407b34c0` as start point).
- [ ] R5 Loader: pick the proxy DLL (candidates `dinput8.dll`, `dbghelp.dll`), check exports,
      KnownDLLs, Wine override.
- [ ] Evening round 1 (test server): user completes 1–2 quests; a probe DLL logs the candidate
      functions from R2–R4. Confirms quest ids, types, character id.
- [ ] R6 Feasibility: probe DLL widens the range check and re-runs the credit for one missed
      quest of one character (test server only).
- [ ] Evening round 2: character A completes a quest, character B logs in and receives it.
- [ ] Go/no-go with the user: game credit path, or reward fallback for blocked types.

## Phase B: build (after go)

- [ ] B1 Repo skeleton from enshrouded-shared-xp: CMake, build.cmd, proxy for the chosen DLL,
      scan, memory, log, config, selftest.
- [ ] B2 Join record (`joins`) and missed-quest filter with unit tests: type filters,
      new-player rule, order, JSON save/load, corrupt file handling.
- [ ] B3 Range hook (`credit`).
- [ ] B4 Login catch-up (`catchup`): game-thread queue, spacing, re-checks, DryRun,
      personal progression left alone.
- [ ] B5 Reward switches and XpFactor (intercept payout during a grant).
- [ ] B6 Shared XP 1.1: `ShareQuestXp` switch, tests, release.
- [ ] Evening round 3: restart persistence, `NewPlayersCatchUp=0`, `DryRun=1`.

## Phase P: publish (after the user's go)

- [ ] README, HOW-IT-WORKS, CHANGELOG, LICENSE, THIRD_PARTY_NOTICES, package.cmd, Nexus texts
      and images.
- [ ] Live: world backup, DryRun, then on; GitHub public; Nexus upload by the user.
