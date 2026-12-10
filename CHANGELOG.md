# Changelog

## 1.0.3 (2026-12-10)

- Works on server build 27235125 (the game hotfix of 9 December 2026, game version 1.0.2.4)
  as well as 27094742, 27054986, 26430253, 26083076 and 25988414. Nothing the mod reads moved
  in this build; it only did not know it yet and stayed off to be safe.
- Checked: the hook site and the code around it compared with build 27094742, start on a
  server with the new build. Not checked yet: a catch-up with a player in game on the new
  build.

## 1.0.2 (2026-12-03)

- Works on server build 27094742 (the game hotfix of 3 December 2026) as well as 27054986,
  26430253, 26083076 and 25988414. Nothing the mod reads moved in this build; it only did not
  know it yet and stayed off to be safe.

## 1.0.1 (2026-12-02)

- Works on server build 27054986 (the game update of 1 December 2026) as well as 26430253,
  26083076 and 25988414. The knowledge lookup the mod hooks and the record layout it reads are
  unchanged in that build; only the build list is new.
- Checked: the lookup function compared with build 26430253 (identical), start on a Windows
  server with build 27054986 ("knowledge table: 1901 world entries, 3406 per player"). In
  game on 2 December a player's missed entries were caught up at login on the new build.

## 1.0.0 (2026-11-25)

- First release. Every player online gets the quest steps they missed (offline or out of
  range), including those finished before the mod was installed. The game pays the quest XP
  and the rewards once per character.
- Players in personal progression mode are left alone.
- `DryRun`, `IntervalSeconds`, `MaxPerScan`, `Log`, `LogEveryGrant` in `questcatchup.ini`.
- Server builds 25988414, 26083076 and 26430253.
