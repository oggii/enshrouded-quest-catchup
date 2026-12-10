Enshrouded Quest Catch-Up 1.0.3
===============================

Server-side mod for Enshrouded dedicated servers. A player who was offline or too far away
when the group finished a quest step gets it as soon as they are online: the game pays the
quest XP and the rewards as if they had been there. Players need nothing; only the server gets
the mod.

The game pays every quest once per character. After a relog the mod sets the entries again,
but no XP or reward comes twice. Known limit: after a relog the journal can list a caught-up
quest under "missed" again; the XP and rewards stay.

Players in personal progression mode are left alone.

Works with server builds 25988414, 26083076, 26430253, 27054986, 27094742 and 27235125 (Enshrouded 1.0,
October to December 2026). On
other builds the mod stays inactive and the server runs as usual.

WINDOWS SERVER
1. Stop the server.
2. Copy dinput8.dll and questcatchup.ini next to enshrouded_server.exe.
3. Start the server.

LINUX / DOCKER (WINE)
1. Stop the container.
2. Copy dinput8.dll and questcatchup.ini next to enshrouded_server.exe.
3. Set the environment variable WINEDLLOVERRIDES=dinput8=n,b for the container
   (with Shared XP and the Live Map: WINEDLLOVERRIDES=powrprof=n,b;dinput8=n,b;iphlpapi=n,b).
4. Start the container.

WITH SHARED XP
Set ShareQuestXp=0 in xpshare.ini (Shared XP 1.1.6 or later). Quest Catch-Up already gives
every player the quests they missed; with quest sharing on, the others would get that XP a
second time.

CHECK
questcatchup.log next to the server exe. When a player joins it says
"player N online: X entries to catch up", when they leave "player N left, X entries caught up".
DryRun=1 only logs what would be caught up and changes nothing.

UNINSTALL
Stop the server and delete dinput8.dll, questcatchup.ini and questcatchup.log. XP and
rewards already paid stay with the characters.

Settings, details and source code: https://github.com/oggii/enshrouded-quest-catchup
