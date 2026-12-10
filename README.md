# Enshrouded Quest Catch-Up

![Enshrouded Quest Catch-Up](nexus/banner.jpg)

A server-side mod for Enshrouded dedicated servers. In Enshrouded, a quest step only counts for
the characters near it when it is finished. Everyone else gets it marked as "missed": no quest
XP, no reward. This mod gives every player the quests they missed, as soon as they are online.
The game itself pays the quest XP and the rewards, as if the player had been there.

- Players who were offline get their missed quests a few seconds after they join.
- Players who are online but far away get them at the mod's next check (every 2 seconds).
  Tested in game so far: the catch-up at login, and relogs without repeat XP.
- Quests finished before the mod was installed are caught up too.
- Players in personal progression mode are left alone.

Players need nothing. Only the server gets the mod.

Sister mods, also server-side only:
**[Shared XP](https://github.com/oggii/enshrouded-shared-xp)** shares non-combat XP with every
player online ([Nexus](https://www.nexusmods.com/enshrouded/mods/178)), and the
**[Live Map](https://github.com/oggii/enshrouded-livemap)** serves a live web map of your server
([Nexus](https://www.nexusmods.com/enshrouded/mods/209)).

## Compatibility

Enshrouded 1.0 dedicated server, Steam builds 25988414, 26083076 (October 2026), 26430253
(November 2026), 27054986, 27094742 and 27235125 (December 2026). On any other build the mod stays inactive and the
server runs as usual;
`questcatchup.log` says so. After a game update, wait for an updated version.

Windows servers, and Linux/Docker servers under Wine.

## Install

Windows server:

1. Stop the server.
2. Copy `dinput8.dll` and `questcatchup.ini` next to `enshrouded_server.exe`.
3. Start the server.

Linux / Docker (Wine):

1. Stop the container.
2. Copy `dinput8.dll` and `questcatchup.ini` next to `enshrouded_server.exe`.
3. Set `WINEDLLOVERRIDES=dinput8=n,b` for the container. With Shared XP and the Live Map:
   `WINEDLLOVERRIDES=powrprof=n,b;dinput8=n,b;iphlpapi=n,b`.
4. Start the container.

### With Shared XP

Set `ShareQuestXp=0` in `xpshare.ini` (Shared XP 1.1.6 or later). Quest Catch-Up already gives
every player the quests they missed; with quest sharing on, the other players online would get
that XP a second time.

## Check that it works

`questcatchup.log` next to the server exe:

```
questcatchup 1.0.3 starting: Enabled=1 DryRun=0 IntervalSeconds=2 MaxPerScan=25 real dinput8 loaded
active: missed quests are caught up for every player online
knowledge table: 1897 world entries, 3399 per player
player 1 online: 423 entries to catch up
player 1 left, 423 entries caught up
```

Try it first with `DryRun=1`: the log then shows how much each player would get, and nothing
changes. `LogEveryGrant=1` adds one line per entry.

## Settings (`questcatchup.ini`)

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | `1` | `0` turns the mod off; the server runs unmodded. |
| `DryRun` | `0` | `1` only logs what would be caught up and changes nothing. |
| `IntervalSeconds` | `2` | Seconds between two checks of the players online (1 to 60). |
| `MaxPerScan` | `25` | At most this many entries per player and check, so a big catch-up is spread over a few seconds (1 to 1000). |
| `Log` | `1` | Write `questcatchup.log`. |
| `LogEveryGrant` | `0` | `1` = one log line per caught-up entry. |

Restart the server after changes.

## How it works

The server keeps two bytes per knowledge entry and character: what the character sees (the
world's progress) and what the character earned itself. A quest step finished by someone else,
out of range or while the character was offline, has the first and not the second: "missed".
The game pays quest XP and rewards from the second byte. For every character online, the mod
sets the second byte of each missed entry; the game then pays the quest on its next tick, like
a completion of its own. Entries are quest steps, and also the recipe, map and hint unlocks
that come with them.

The game remembers each payout, so XP and rewards come once per character. The change itself
is not saved with the character, so the mod sets it again at every login; that pays nothing
the second time.

Known limit: after a relog, the journal can list a caught-up quest under "missed" again. The
XP and the rewards stay.

The mod reads the game's memory through one hook on the knowledge lookup, which tells it the
knowledge table and the players online. It opens no ports and sends nothing anywhere.

## Uninstall

Stop the server and delete `dinput8.dll`, `questcatchup.ini` and `questcatchup.log`. XP and
rewards already paid stay with the characters.

## Build from source

Windows, Visual Studio 2022 Build Tools (C++ and CMake), Ninja:

```
build.cmd     rem builds build\dinput8.dll and runs the tests
package.cmd   rem also writes dist\EnshroudedQuestCatchUp-<version>.zip
```

`probe/` is the research DLL used to measure the knowledge table (`MODLOG.md`); it is never
part of a release.

## Credits

- [SafetyHook](https://github.com/cursey/safetyhook) and [Zydis](https://github.com/zyantific/zydis)
  for the hooking (`THIRD_PARTY_NOTICES.md`).

## License

MIT, see `LICENSE`.
