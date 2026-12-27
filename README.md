<p align="center"><img src="menu/docs/card.jpg" alt="Grand Theft Auto VI story mode mod menu for PS5 by XyraLScripts" width="100%"></p>

<h1 align="center">XS-GTA6-PS5</h1>

<p align="center">A <strong>GTA 6 story mode</strong> mod menu for jailbroken <strong>PS5</strong> consoles. Load into story mode, send one file from your PC with NetCat GUI, open the menu. For <strong>V2 and V3</strong> on firmware <strong>14.40 to 14.42</strong>, <strong>PKG and retail</strong>.</p>

<p align="center">
  <a href="https://github.com/XyraL/XS-GTA6-PS5/releases"><img src="https://img.shields.io/github/v/release/XyraL/XS-GTA6-PS5?include_prereleases&style=flat-square&color=ff5fa8&label=release" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/PS5%20firmware-14.40%20%7C%2014.42-55dcff?style=flat-square" alt="PS5 firmware 14.40 and 14.42">
  <img src="https://img.shields.io/badge/GTA%206-V2%20%7C%20V3-a889ff?style=flat-square" alt="GTA 6 V2 and V3">
  <img src="https://img.shields.io/badge/copy-PKG%20%2B%20retail-ff9a5f?style=flat-square" alt="PKG and retail copies">
  <img src="https://img.shields.io/badge/mode-story%20only-30d158?style=flat-square" alt="Story mode only">
  <a href="https://discord.gg/XRURAw4TM2"><img src="https://img.shields.io/badge/support-discord-5865F2?style=flat-square" alt="Support on Discord"></a>
</p>

<p align="center">
  <a href="https://github.com/XyraL/XS-GTA6-PS5/releases">Download</a> &nbsp;·&nbsp;
  <a href="#how-to-inject-it">How to inject it</a> &nbsp;·&nbsp;
  <a href="#controls">Controls</a> &nbsp;·&nbsp;
  <a href="#problems">Problems</a> &nbsp;·&nbsp;
  <a href="https://discord.gg/XRURAw4TM2">Discord</a>
</p>

---

It is built on [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) by James St-Pierre, which does the hard part
and most of the features. The look and the XyraL Menu are new.

![A drawing of the XyraL Menu and the layout settings in the Vice Dock look, and of the Vehicle Menu in the Neon Night look](menu/docs/menu.png)

<sub>This is a drawing of the menu, not a screenshot. In the game it uses the game's own fonts and icons.</sub>

> [!WARNING]
> **Story mode and offline only**, on your own console. Back up your story save first: some options, such as cash and
> stats, change things that the game saves.

> [!NOTE]
> **New in v0.3: retail copies.** Support for them is new, so if you have one, please
> [tell me](https://github.com/XyraL/XS-GTA6-PS5/issues) how it goes. There are hundreds of options and not every one has been tried.

## What it supports

| Game version | Title ID | PS5 firmware | PKG | Retail (PSN) |
|---|---|---|---|---|
| **V3** (`01.003.001`) | `PPSA01547`, `PPSA38500`, `PPSA29660` | 14.40 to 14.42 | Yes | Yes, load kstuff first |
| **V2** (`01.002.001`) | `PPSA01547`, `PPSA38500` | 14.40 to 14.42 | Yes | Yes, load kstuff first |

**Confirmed by players so far:** V3 `PPSA01547` on 14.40 by me, and V2 `PPSA38500` on 14.42 by
[zodyking](https://github.com/zodyking).

- On retail copies, *Shoot anywhere* and *Hurt protected people* do nothing. Those two need to change code that a retail copy locks.
- The menu leaves other game versions alone. Other firmware is untested.
- Story mode only, not online.

To check your game version, highlight the game on the PS5 home screen, press **Options** and choose **Information**.

## What you need

- A jailbroken PS5 with an **ELF loader listening on port 9021**
- GTA 6 in a version from the table above
- With a **retail** copy on 14.40 to 14.42: [kstuff-ng 14.xx](https://github.com/Fenix46/kstuff-ng-14.xx/releases), loaded before the menu
- A PC on the same network as the PS5
- **NetCat GUI** on the PC, or any other tool that sends a file to an IP address and port. NetCat GUI is not included, as
  it is someone else's program. Be careful where you download it, since there are fake copies around.

## How to inject it

1. Back up your story save.
2. Download `xyral-gta6-v0.3.elf` from [Releases](https://github.com/XyraL/XS-GTA6-PS5/releases).
3. Jailbreak your PS5 and make sure your ELF loader is running. With a retail copy, load kstuff now.
4. Open GTA 6 and load all the way into **story mode**. If another menu is already loaded, close the game and open it again first.
5. In NetCat GUI, enter your PS5's IP address and port `9021`, drag the file in, and click **Inject Payload**.
   The IP is on the PS5 under **Settings > Network > Connection Status > View Connection Status**.
6. The game shows which buttons open the menu: **R3 + D-pad Right**.

Nothing is installed and your game files are not changed. Send it again each time you start the game.

## Only in this menu

| | What it does |
|---|---|
| One-tap modes | *Untouchable*, *Gun show*, *Street racer* and *Superhero* each switch on several mods at once |
| Chaos Roulette | A countdown on the screen, then something random: a free car, fireworks, flying cars, slow motion, three stars and more |
| Your own roulette | *Good only*, *Nothing bad*, *Bad only*, or three lists you put together yourself |
| Race & Stunt Maker | Drive around and drop gates, place ramps, containers and hay bales, then race in laps or one way against your best time. Five tracks are kept |
| Photo Mode | The world stands still while you fly around with a camera: zoom, tilt, filters, cinema bars, and your character hidden if you like |
| Performance mode | Fewer cars and people, no blur or glow, and the frame rate on the screen |
| Surprise me, Fast car, Fireworks finale | One press, and it happens |
| Menu looks | Layout, colours and fonts in one press: *Vice Dock* (the new one), *Neon Night*, *Stealth*, *Two panels*, *One panel* and *First version* |
| Live themes | Menu colours that move: *Vice sunset*, *RGB*, *Pulse* and *Police* |
| Eight new themes | *XyraL*, *XyraL Blue*, *Neon Night*, *Toxic*, *Blood Moon*, *Gold Rush*, *Ice* and *Vaporwave* |
| XyraL tag | The name of the menu in a corner, with the time and your speed |

## Everything else

| Menu | What it does |
|---|---|
| Self | God mode, health, consumables, movement, flying, abilities, forcefield, body and face shape, outfits, other characters and animals |
| Stats | Cash, bank, relationship, and the profile and fitness of Jason and Lucia |
| Wanted Level | Set, clear or freeze the wanted level, and what the police do |
| Vehicle | Spawn vehicles, also with the game's ready-made looks; customize them like in a garage, with the parts that fit, and save them; paint, your own license plate, handling, driving, protection, towing |
| Teleport | The waypoint, many places, hidden maps, and your own saved locations |
| Weapon | Give weapons, ammo, aimbot, special bullets and fun guns |
| World | Weather, time, gravity, traffic, chaos and zombies |
| Object Spooner | Place objects, people and animals |
| Bodyguard | Guards with formations and weapons, attackers and pets |
| Animations, Particles | Play animations and effects |
| Misc | HUD, camera and screen effects |
| Settings | Themes, own colours and fonts, size and position of the menu, what it shows, hotkeys, the quick wheel, all active mods in one list, and the buttons that open it |

Long lists such as vehicles and weapons show a picture of what you are about to choose.

## Controls

| Button | What it does |
|---|---|
| R3 + D-pad Right | Open or close the menu |
| R3 + D-pad Left | The quick wheel, while D-pad Left is held: point with the right stick, then let go of D-pad Left (Circle: use nothing) |
| D-pad Up / Down | Move |
| D-pad Left / Right | Change a value |
| Cross | Choose |
| Circle | Go back |
| Triangle | Put the row on the quick wheel, or take it off |
| L1 / R1 | The previous or next section. Not in the looks *One panel* and *First version* |
| R3 | Search: type a word, and see the rows with it from the shown page and those below it, long lists included |

The game keeps the sticks and all other buttons, so you can walk and drive while the menu is open.

## Problems

| What you see | What to do |
|---|---|
| NetCat GUI cannot connect | Check the IP, and that the PC and PS5 are on the same network. Make sure the ELF loader is running and the port is 9021. |
| "Already running." | It is loaded. Press **R3 + D-pad Right** in story mode. |
| "Story mode did not start. Send the menu again." | Load into story mode, then send the file again |
| "This copy of the game needs kstuff." | You have a retail copy. Load kstuff, then send the menu again. |
| "The menu could not be loaded. See loader.log." | Your game version or copy is probably not supported. The log says why. |
| You liked the old look more | *XyraL Menu > Menu looks > First version* |
| Anything else | [Open an issue](https://github.com/XyraL/XS-GTA6-PS5/issues) with your firmware, game version and `/data/xyralscripts/loader.log` |

## Build

The SDK must know the console's firmware, or the payload ends before it starts. Release v0.50 stops at 14.22; 14.40 and
14.42 came later, in its source.

You need `clang`, `ld.lld`, `llvm-objcopy` and `llvm-nm` (LLVM), Python 3.9 or newer, and for the
payload the PS5 payload SDK (the ready-made release, which has the C++ library) in `/opt/ps5-payload-sdk` or wherever `PS5_PAYLOAD_SDK` points.

```sh
make                              # build/xyralscripts.elf, with debug information
make release                      # a build to give away, in build/release/
make deploy PS5_HOST=<address>    # build it and send it to the console, port 9021
make test                         # run the tests on your computer
make check                        # everything that must pass before a commit
make help                         # the other commands
```

On macOS, put Homebrew's LLVM on the path first: `export PATH="$PATH:/opt/homebrew/opt/llvm/bin"`.
`make check` also needs `clang-format`, `clang-tidy` and `ruff`.

You can send the payload before starting the game or while playing. A notification shows that it is
running. It waits for story mode, then the game shows which buttons open the menu: **R3 + D-pad Right**
unless changed in the settings. The log and settings are in `/data/xyralscripts/` on the console.

## More

- [FORKING.md](base/docs/FORKING.md): make your own menu, with an example, and keep it up to date
- [API.md](base/docs/API.md): what a page or feature can use
- [OFFSETS.md](base/docs/OFFSETS.md): game addresses, and supporting another game version
- [LOADER.md](base/docs/LOADER.md): how the menu gets into the game
- [RENDERING.md](base/docs/RENDERING.md): how it is drawn
- [NATIVES.md](base/docs/NATIVES.md) and [HOOKS.md](base/docs/HOOKS.md): facts about the game

## Credits and license

- **James St-Pierre (jamesst20)**: OpenLeonidaMenu, which this menu is built on, and the way it loads into retail copies
- **ziernaht, ReSo72 and toshixxxx**: their work on OpenLeonidaMenu v0.5, which v0.3 includes
- **[zodyking](https://github.com/zodyking)**: testing
- **XyraLScripts**: the look, the themes and the XyraL Menu

MIT, see [LICENSE](LICENSE). The logo uses the font Yellowtail (Apache 2.0).

Unofficial fan project, not affiliated with Rockstar Games, Take-Two or Sony. Grand Theft Auto artwork and logos belong to
Rockstar Games and are not covered by the license. Use it at your own risk.
