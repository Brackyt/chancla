# Chancla

![Chancla, a mod menu for the story mode of GTA VI on PS5](pictures/banner.png)

A mod menu for the story mode of GTA VI on a jailbroken PS5.

![The menu, as a panel beside the game](pictures/panel.png)

- **Ramp car**: a solid ramp in front of your car, at the back, or both. The traffic drives up on it, and the game's own physics does the rest.
- **Huge ramp**: up to 90 m of ramp in front of you, whenever you want. And a **looping**, up to 40 m high.
- **Drone**: fly it, drop bombs or burning cars, pick up people and vehicles.
- **Flying car, UFO with a beam, gravity gun, tornado, meteor cars, car bowling.**
- **Superpowers**, one by one or as seven hero sets: fly, no clip, jetpack, wingsuit, run up walls, super punch, heat vision, a shout that clears the street.
- **Chaos**: a chaos mode with something new every few seconds, zombies, a riot, an earthquake, a hurricane, a purge night, a black hole, no gravity, raining animals, squads that come for you.
- **Portals**, with a gun for them, and **giant or tiny**: you, your car, everybody.
- **Games and jobs**: getaway driver, taxi, checkpoint race, survival in waves, drift and stunt points, top speed, with your records.
- **Toys**: rewind the last 20 seconds, stop time, keep a moment and come back to it, a snake of cars, copies of what you just drove, dominoes, a skipping stone, a parade.
- **Your people**: bodyguards who fight for you, copies of yourself, and everybody else you bring, managed one by one or all together: weapon, job, clothes, 235 animations. Or take over anybody on the street, animals too.
- **Training**: strength, cardio, focus and weight of Jason and Lucia, seen on their bodies, never hungry, and it never fades if you like.
- **Clothes shop**: 6,312 single pieces, from hats to tattoos, hair and beards, in every colour, with a camera on you while you choose.
- **Gun workshop**: sights, magazines, camos, colours and more for the gun in your hands.
- **Car workshop**: every part that fits your vehicle, seen on it at once, with paint, neon and stance.
- **Convoy**: vehicles with drivers that come along, and the police as backup.
- **Building**: 10,721 objects to put down, move, turn and copy, and up to six kept builds.
- **Autopilot**: to your waypoint or just around, calm, or reckless through the traffic. Or your own driver, with a tuner for everything it can be told.
- **Criminal profile**: from Professional to Irredeemable and back, for Jason and for Lucia, and it never gets worse if you like.
- **The usual**: god mode, unlimited focus and stamina, up to six stars with police that keep coming, jumps, 325 vehicles by class and make with search and favourites, a garage, unlimited nitro, a speedometer, doors and switches, driving under water, weapons with aimbot, rapid fire, no recoil, no spread and special shots, people seen through walls, loadouts, twelve looks of your own, 397 places, no restricted areas, doors and gates, the whole map revealed, weather, time, cameras.
- **Search** over the whole menu, and a **quick wheel** for eight things while you play.
- **Updates from inside the menu**: it says when there is a newer version, gets it from GitHub and replaces the file you start.
- **Three looks**: Panel, [List](pictures/list.png), and [Deck](pictures/deck.png) at the bottom of the screen, in five colours.

**[Download the newest build](https://github.com/Brackyt/chancla/releases/latest)**. The menu speaks English and French: Settings, Language.

## What you need

| | |
|---|---|
| Console | a PS5 with a jailbreak and something that starts payloads, such as [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager) |
| Game | GTA VI, story mode, one of the versions below. It was tried with one repackaged copy on firmware 14.23. Official copies on 14.40 and 14.42 are said to hide their code. For them Chancla needs **kstuff** and goes another way in. That way works on 14.23 with the repackaged copy, but nobody has tried it on an official one yet: please tell how it went, with the log |

| Game version | |
|---|---|
| 01.003.001 | works, seen on a console |
| 01.002.001 | **untested.** The addresses are in it and agree between several sources, but nobody has run Chancla on it. If you do, please tell how it went |
| any other | it says so and stops. Nothing is written. Everything is in another place in each version, so it could only crash. Report it with the log, and it can be added |

Chancla checks the version and that everything is in its place before it writes anything. If something is not, it stops and says why.

## Starting it

1. Start the game and load your story.
2. Start `Chancla.elf` on the console. With [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager): open it, **Upload ELF Payload**, choose the file, start it. Any other tool that sends payloads does it too, or by hand to port 9021:

   ```sh
   nc -w 1 CONSOLE-ADDRESS 9021 < Chancla.elf
   ```
   Without `nc`, Python does the same:

   ```sh
   python3 -c "import socket; s=socket.create_connection(('CONSOLE-ADDRESS',9021)); s.sendall(open('Chancla.elf','rb').read()); s.close()"
   ```
3. Go back into the game. "Chancla: Ready" comes up. Press **R1 + D-pad Down**.

**Install and update from the console itself**: in Payload Manager open Settings, Manage Sources, Add Source, and type

```
https://raw.githubusercontent.com/Brackyt/chancla/main/payloads.json
```

Chancla is in its list from then on, and a new version shows up there as an update.

**Updates from inside the menu**: a few seconds after each start Chancla asks GitHub once which version is the newest. It sends nothing about you or your console, but GitHub sees the address you come from, as with every page. When there is a newer one, hold D-pad Right in the popup, or go to Settings, Updates. The same page has the switch to turn it off. What comes is compared with its checksum before it is started, and your file is replaced only once the new menu runs. A file that you send from a PC or phone you have to replace yourself. 1.1.0 and older do not have this yet: get 1.2.0 by hand once.

- **A newer build** can be sent while an older Chancla runs. That one takes itself out first.
- **Taking it out**: Settings, Help and problems, About, Unload the menu. Or send `Chancla-leave.elf`.
- After a restart of the game, send it again. Your settings, favourites and garage stay: they are in `/data/chancla/settings.bin` on the console.
- Do not use it together with another menu. It stops when it finds one.

## Controls

| | Panel and List | Deck |
|---|---|---|
| Open, close | R1 + D-pad Down | the same |
| Another row | Up, Down | Left, Right |
| Change a value | Left, Right. Hold for faster | Up, Down. Hold for faster |
| Select | Cross | Cross |
| Back, close | Circle | Circle |
| Ten at once in a long list | Left, Right | Up, Down |
| Favourite | hold Cross in a list | the same |
| Quick button, quick wheel | hold Cross on a switch or an action | the same |
| Search everything | Up from the first row. In Panel: of the main menu | Left from the first card, or Up |

**Quick buttons** work while the menu is closed. Hold Cross on a switch or an action and it goes to R1 + D-pad Up; hold again for Right, then Left, then the quick wheel. Settings, Buttons shows them.

**Quick wheel**: hold R1 + D-pad Down, choose with the right stick, let go. In the middle nothing happens.

A row that is greyed out says what it needs when you press it.

Everything else stays with the game, also while the menu is open. With "D-pad only" in Settings, Buttons, Cross and Circle do too.

## Known problems

- **Six stars**: as many police come as at five, not more. In game version 01.002.001 nobody comes at six.
- **Reckless is not perfect.** It drives like your partner in a chase, and still gets stuck or hits somebody now and then. In game version 01.002.001 it goes to a waypoint with a plainer driver.
- **Rapid fire** does not work in game version 01.002.001 yet.
- **Giant and tiny is only for the eye**: hits, doors and roads keep their size.
- Single clothes, hair and tattoos are for Jason and Lucia only. Everybody else has whole outfits.
- One console, one player: the big things were seen working there, but not every single row. The bank vault and big gates, such as that of the impound lot, have not been reported yet. If a row does nothing, that is worth a report.
- Objects are named after what the game calls them. Some may be missing in one of the versions.

## When something goes wrong

A short message with a code comes up, such as `R2: cars do not ride up`. **Settings, Help and problems, Last problems** keeps the last ten, also after a restart. [PROBLEMS.md](PROBLEMS.md) says what each code means.

For a report, please give:
- the code and its whole line,
- the game version and what About shows,
- what you did just before.

The log is `/data/chancla/chancla.log`. Get it with FTP, or with this repository and `Chancla-log.elf` from the download page:

```sh
python3 tools/receive.py CONSOLE-ADDRESS --log --elf Chancla-log.elf
```

That puts it into `logs/`. It has your firmware and the game's title number in it. Look through it before you post it.

## Building it

Tried on macOS with Apple silicon.

```sh
brew install llvm@18 cmake
sh get-sdk.sh     # once: fetches and builds the PS5 payload SDK, a few minutes
sh get-tls.sh     # once: fetches what the connection to GitHub needs
sh build.sh       # out/Chancla.elf, out/Chancla-leave.elf, out/Chancla-dump.elf, out/Chancla-log.elf
```

Tests run in a pretended game on the computer:

```sh
sh test-native.sh                        # all of them, with checks for every access of memory
VERSION=01.002.001 sh test-native.sh     # the same in the other version of the game
sh test-receive.sh                       # the tools that fetch something. After the first one
sh test-update.sh                        # updates, against a pretended GitHub. Needs: brew install openssl@3
sh test.sh                               # the very bytes that go to the console. Needs Rosetta
sh one.sh "ramp car"                     # one test
```

They show that our own part does what it should. They cannot show what the real game does with it.

| Folder | |
|---|---|
| `host/` | the loader: finds the game, checks it, goes in, watches, saves, leaves. `session.cpp` has the order of everything, `ps5.cpp` is the console |
| `shared/` | what both sides see: `link.h`, and `saved.h` for what stays on the disk |
| `guest/core` | in the game: our turn in each frame, the controller, calls of the game's routines |
| `guest/ui` | the menu, its lists, drawing in the game's HUD, pictures, keyboard. The controls are the table at the top of `menu.cpp` |
| `guest/look` | the three looks. They get a Scene and fill a Sheet, and know nothing else |
| `guest/play` | what it does. One file for each power; `powers.h` says what a power is, `pages.cpp` has every row of the menu |
| `facts/` | the addresses, one file for each version of the game |
| `data/` | names and keys of vehicles, people, weapons, objects, places, outfits and animations |
| `lang/` | the languages, one file each. `python3 tools/words.py` lists what is missing in them |
| `sim/` | the pretended game and the tests |

**Another version of the game** needs a file in `facts/`. Natives are also looked for by their id when they are not at their place; the other addresses are not. To find those you need the code of that version, from your own console:

```sh
python3 tools/receive.py CONSOLE-ADDRESS
```

This sends `Chancla-dump.elf`, which reads the running game out of memory and sends it to this computer, into `dumps/`, with a checksum. It writes nothing to the game or the console's disk. What you get is a part of the game: keep it to yourself.

## Licence

Chancla is free software under the [GNU General Public License, version 3](LICENSE) or later. Whoever passes on an `.elf` has to give the source with it. Everybody whose work it stands on is in [CREDITS.md](CREDITS.md).

It has nothing to do with Rockstar Games, Take-Two or Sony. No file of the game is in here.
