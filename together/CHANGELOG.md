# Changelog

What is new in each version of OpenTTD Together. The changes of the program it stands on are in [changelog.md](../changelog.md) (OpenTTD) and [jgrpp-changelog.md](../jgrpp-changelog.md) (JGR's Patch Pack).

## 5.4

- **Repaired:** the railway bridges *Koridor 1* and *Koridor 2* hid the trains: the deck lay in front of the wagons. And on level land the track ended one square before the bridge, with bare grass between. The CZTR Bridges set has only some pictures of its stone viaduct for these two, in the wrong places. Now they have all of them, each in its place, on land, slopes and over water, in every length and both directions. Bridges that stand already are right as soon as the world is loaded.
- **Repaired:** while a tram or another vehicle drove from a ramp onto a low bridge, the first pillar was drawn across the deck, on stone bridges a whole wall. The pillars stay below now.
- A world of an earlier version can be hosted for others also when one of its graphics sets has been replaced by a newer one, as the bridges are now. The game says once that it took a compatible set.

## 5.3 — 26 December 2026

- **Any train depot on any track.** The window offers four buildings, on every kind of track: the brick depot of the original game, which is back in high resolution, the old shed, the large hall and the grey one. Each is complete on a single square. The depots that you have built already become complete too, and a depot keeps its building when you change the track under it.
- **The game places it for you.** Beside a track the depot takes over its kind, turns its gate to it and adds the curves. At the end of a track you click on the last piece, and the depot takes its place. In the middle of a track one click places two of them back to back: one long building with a gate at each end. While you move the mouse you see the building as it will stand. The four directions in the window count on open land, or while you hold **Ctrl**. Click on a depot of yours with another building chosen, and it becomes that one.
- **Trains drive through two depots back to back** from the start, in every new world. Before, a setting among the advanced ones had to be found first. A saved world keeps its own choice, and in a network game the choice of the host counts. Where it is off, two depots in the middle of a track are shown red, and a click names the setting.
- **Below ground trains turn round** in a station at the end of a line, and the engine leads them out at full speed. Before, trains whose first and last part differ in length backed out of the tunnel at 32 km/h.
- **Windows open where you left them:** the map, the building tools, the lists, the graphs and everything else that exists only once, as soon as you have moved it. The map and the viewport also keep their zoom and, in the same world, the part of it they show. The places last after a restart.
- **Orders and details open under the window of their vehicle** instead of over it, or beside it where there is no room, and both can be open at the same time. The same goes for the timetable and the refit window.
- *Open windows where they were left*, among the advanced options under *Interface*, turns both off.
- **The orders window** opens half as wide as before and can be made as narrow as the window of the train. Its buttons then go into more rows, with their whole texts.
- In the see-through view there is a track under every train depot, also under those that face away.
- **Repaired:** pasting a copied area could end a network game for everybody, if a road in it crossed the tracks of another company.
- **Repaired:** a train that was told to turn while it moved could stop with one end in a tunnel and stay there for good, with the line blocked behind it. It goes on now.
- **Repaired:** a train could drive through the depot of another company, if it stood right behind its own.
- **Repaired:** in the details of a train the text started on the picture of the wagon.
- **Repaired:** a label in *Transparency Options* promised that costs and income disappear with the loading arrows. They do not, and it no longer says so.

## 5.2 — 26 December 2026

- **Zoning with one key.** The zoning toolbar has four buttons. Each holds a choice for the outer and for the inner borders of the tiles, and shows both as small pictures. One of them is always pressed, and what you choose in the two boxes belongs to it, also when the game is closed. At the start they hold nothing; station catchment with unserved buildings; unserved industries; and the authority of the towns.
- **N** goes to the next button and after the last one to the first, also while the toolbar is closed. Then a small label at the mouse says for two seconds what the map shows. **Ctrl + N** opens the toolbar.
- **Whole train depots with one click.** Two of the CZTR depots are one half of a long building, and the other half was hidden among the objects. The old shed now comes with its tower and the large hall in its full length, on two tiles, for a gate in any of the four directions. The window shows them whole. *Depot alone* places a depot on one tile as before, for example to put two back to back. If the second tile is not free, nothing is built and the game says why.
- **Repaired:** old mouse pointers lay on the bus and lorry stations of the two motorways. The CZTR Road set has no picture for the ground there, and the game took the first pictures of its whole collection instead. OpenTTD 16 does the same.
- **Repaired:** the zip of `SEND-LOG.cmd` said that the English language file was missing. It looked for it in the folder of older versions.
- **Repaired:** in a message of a single line, such as an estimated cost, the warning sign was cut off at the top and bottom.

## 5.1 — 25 December 2026

- **Letters with accents are whole:** Š, Ž, Á, Ü and all their relatives. On Windows the foot of every capital with an accent was cut off, in names and headlines above all. No line got higher for it.
- **The local authority** of a town has a button for everything you can do there, with its picture and its price. It turns golden under the mouse, and what you cannot pay for yet is pale. The rules of the town stand apart from it, each with its own menu. The companies are listed with a face for their rating, the best first, and a town without one says so.
- **Transparency has two states,** *Normal* and *See-through*, and X only switches between them. Each remembers what you chose: solid, see-through or invisible, for every kind of thing, also when the game is closed. At the start *Normal* shows everything solid and *See-through* everything see-through. In the palette every picture looks like the thing on the map.
- **Tools show what they build.** Waypoints on roads and tramways, and the depot, the stations, the tunnel and the conversion of tramways have pictures of their own. The lorry station is a loading dock, the arrow for levelling is yellow, and land for sale carries the sign that it gets on the map.
- **The mouse pointer** shows the tool in hand everywhere: also for land area information, the picker, measuring, copying, pasting and placing houses.
- **Join Again** leads straight back into your own company, as long as it exists.
- **Ticket prices** are shown and typed in the currency you chose. They stood in pounds, whatever the options said, and ten times too high: the window said £2.5 per tile where £0.25 was meant and taken. What passengers pay has not changed.
- **The installer** asks at the end whether you want an icon on the desktop. It is called *OpenTTD Together* now. Without it, `START.cmd` in the folder of the game starts it. An update may be interrupted at any moment: the game starts, the old one or the new one.
- **Repaired:** the yellow label of a button no longer lies over its open menu.
- **Repaired:** levelling land beside a large object, or placing a row of objects, could change the ground under something that still stood there.

## 5 — 25 December 2026

- **Light windows.** Every window has a light ground, dark letters, one thin line and round corners instead of heavy frames. Its title bar has the colour of the window, or of the company it belongs to. *Game Options* brings the old look back.
- **Error messages** say in plain letters on light red what is wrong, with a warning sign.
- **Continue:** the first button of the main menu goes on with the last game, alone or together: a game that was hosted is hosted again, and one that was joined is joined again. Every game is saved when you leave it, each time in a file of its own.
- **Clear letters** in all windows, with more room between the lines.
- **The last old pictures are gone.** New are the icons in the windows of vehicles, depots, groups, orders and players, 45 small marks from the profit coins to the faces of the towns, the mouse pointer, which holds the tool in hand while you build, and an hourglass. The train, the tunnels, the loudspeaker and the bus station are drawn once more.
- **Graphs** have smooth lines on white paper.
- **The names of towns and stations** stand on light glass with a stripe in the colour of the company, and the vehicles of a station behind its name.
- **The ribbon** shows its groups, each on a light field, and its menus are light too.
- **If the game ever crashes:** it writes a log of every session, and the crash report ends with the last windows and buttons that were used. `SEND-LOG.cmd` in the folder of the game packs all of it into one zip on the desktop, without passwords and addresses. A window that finds a fault in itself no longer ends the game; the fault goes into the log.
- **A new world:** the four landscapes to choose from are drawn new, with their names.
- **The big title** has the plates of the road sign where the OpenTTD community has them.
- **Repaired:** whoever cleared tram track in a town after road works there could end a network game for everybody. The fault is in OpenTTD itself.
- **Repaired:** a copied area that was pasted over a large object could lose a track again, and whoever joined the network game later was thrown out.

## 4.1 — 24 December 2026

- **The start screen shows the game as it is:** behind the main menu lives a city of 20,000 in the graphics you play with, with trams, trains on a double ring, trucks, ships, and planes between two airports, and the view glides slowly around it. If one of the sets is missing, the old start screen comes back.
- The shortcut on the desktop is called `OpenTTD-Together`, with a dash like everything else.

## 4 — 24 December 2026

Built on the PX patch `pxp-2612.1-p4`, like all versions before it.

- **A new look:** 154 icons for the ribbon, its menus, the building tools and the main menu, drawn for every size of screen, with some air around them. The main menu has clear letters, and a golden sign stands over it.
- **Bomb and bulldozer** are drawn after the ones of the original game.
- **New worlds are complete.** Shops, schools and other houses that need much room find their places in the towns, and no red window opens about them.
- **A quiet start:** the music is off, and so is the rain, with the dark sky that comes with it, until you switch them on. An update asks once whether to change this in your game.
- **The name:** the program is `openttd-together.exe` and its folder `OpenTTD-Together`. An update renames both, if you like. *About OpenTTD* says on whose work it stands.

## 3.1 — 23 December 2026

- The installer asks where the game shall go, on any drive.
- It finds an earlier version wherever it lies, adds only what is new, and can move the whole game to another place.

## 3 — 23 December 2026

- The ribbon at the top takes the width of the screen, with icons drawn for every size.

## 2 — 23 December 2026

- Parts added to an airport, and turned airports, have pictures in full detail.
- Pasting a copied area over a level crossing no longer throws out the players who join later.
- A tool that removes every older OpenTTD.

## 1 — 23 December 2026

- The same game on every computer, by one installer: the PX patch with 28 sets of graphics, sounds and music.
- In a network game, a newly bought aircraft flies the same way for everybody, and pasting, or a road bridge over an underground entrance, no longer ends the game.
- Building airports tile by tile keeps the looks of the graphics set.
- A game saved while a helicopter lands loads again.
