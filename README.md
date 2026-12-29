<p align="center"><img src="menu/docs/card.jpg" alt="Vexx, a GTA 6 mod menu for PS5 by XyraLScripts" width="100%"></p>

<h1 align="center">Vexx GTA 6 Mod Menu for PS5</h1>

<p align="center"><strong>Vexx</strong> by XyraLScripts is a free <strong>GTA 6 mod menu</strong> for jailbroken <strong>PS5</strong> consoles. Load into the game, send one file from your PC, open the menu. For <strong>V2 and V3</strong> on firmware <strong>14.40 to 14.42</strong>, <strong>PKG and retail</strong>.</p>

<p align="center">
  <a href="https://github.com/XyraL/XS-GTA6-PS5/releases"><img src="https://img.shields.io/github/v/release/XyraL/XS-GTA6-PS5?include_prereleases&style=flat-square&color=e8a92a&label=release" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/PS5%20firmware-14.40%20%7C%2014.42-55dcff?style=flat-square" alt="PS5 firmware 14.40 and 14.42">
  <img src="https://img.shields.io/badge/GTA%206-V2%20%7C%20V3-a889ff?style=flat-square" alt="GTA 6 V2 and V3">
  <img src="https://img.shields.io/badge/copy-PKG%20%2B%20retail-ff9a5f?style=flat-square" alt="PKG and retail copies">
  <img src="https://img.shields.io/badge/price-free-30d158?style=flat-square" alt="Free">
  <a href="https://discord.gg/XRURAw4TM2"><img src="https://img.shields.io/badge/support-discord-5865F2?style=flat-square" alt="Support on Discord"></a>
</p>

<p align="center">
  <a href="https://github.com/XyraL/XS-GTA6-PS5/releases">Download</a> &nbsp;·&nbsp;
  <a href="https://xyralscripts.dev/xs-gta6-ps5">Website</a> &nbsp;·&nbsp;
  <a href="#how-to-inject-it">How to inject it</a> &nbsp;·&nbsp;
  <a href="#controls">Controls</a> &nbsp;·&nbsp;
  <a href="#problems">Problems</a> &nbsp;·&nbsp;
  <a href="https://discord.gg/XRURAw4TM2">Discord</a>
</p>

---

It is built on [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) by James St-Pierre, which does the hard part
and many of the features. The looks, the Customize page and the Vexx mods are ours.

![Drawings of the Vexx GTA 6 mod menu on PS5 in the themes Iced Out, Neon Sign, Deep Freeze and Redline](menu/docs/menu.png)

<sub>This is a drawing of the menu, not a screenshot. In the game it uses the game's own fonts and icons.</sub>

> [!WARNING]
> **Offline only**, on your own console. Back up your save first: some options, such as cash and
> stats, change things that the game saves.

> [!NOTE]
> **v1.0 is our biggest update so far**, with 17 new mods: natural disasters, time and portal powers, an attack drone,
> a bodycam, police vehicles, Purge night and animals to ride. It also runs **Lua scripts** now, and
> everything is in 10 tabs instead of 16. Your settings, outfits and saved cars stay. If something does not work for you, please [tell me](https://github.com/XyraL/XS-GTA6-PS5/issues).

## What it supports

| Game version | Title ID | PS5 firmware | PKG | Retail (PSN) |
|---|---|---|---|---|
| **V3** (`01.003.001`) | `PPSA01547`, `PPSA38500`, `PPSA29660` | 14.40 to 14.42 | Yes | Yes, load kstuff first |
| **V2** (`01.002.001`) | `PPSA01547`, `PPSA38500` | 14.40 to 14.42 | Yes | Yes, load kstuff first |

**Confirmed by players so far:** V3 `PPSA01547` on 14.40 by me, and V2 `PPSA38500` on 14.42 by
[zodyking](https://github.com/zodyking).

- On retail copies, *Shoot anywhere* and *Hurt protected people* do nothing. Those two need to change code that a retail copy locks.
- The menu leaves other game versions alone. Other firmware is untested.

To check your game version, highlight the game on the PS5 home screen, press **Options** and choose **Information**.

## What you need

- A jailbroken PS5 with an **ELF loader listening on port 9021**
- GTA 6 in a version from the table above
- With a **retail** copy on 14.40 to 14.42: [kstuff-ng 14.xx](https://github.com/Fenix46/kstuff-ng-14.xx/releases), loaded before the menu
- A PC on the same network as the PS5
- **NetCat GUI** on the PC, or any other tool that sends a file to an IP address and port. NetCat GUI is not included, as
  it is someone else's program. Be careful where you download it, since there are fake copies around.

## How to inject it

1. Back up your save.
2. Download `vexx-gta6-v1.0.1.elf` from [Releases](https://github.com/XyraL/XS-GTA6-PS5/releases).
3. Jailbreak your PS5 and make sure your ELF loader is running. With a retail copy, load kstuff now.
4. Open GTA 6 and load all the way into the game. If another menu is already loaded, close the game and open it again first.
5. In NetCat GUI, enter your PS5's IP address and port `9021`, drag the file in, and click **Inject Payload**.
   The IP is on the PS5 under **Settings > Network > Connection Status > View Connection Status**.
6. The game shows which buttons open the menu: **R3 + D-pad Right**.

Nothing is installed and your game files are not changed. Send it again each time you start the game. Your settings and
scripts are kept in `/data/xyralscripts/` on the PS5.

## Vexx Originals

Mods that only this menu has. Your records are kept.

| | What it does |
|---|---|
| Speed Bomb | Get your car up to speed and stay above it, or it blows up. Getting out counts as too slow |
| Heat Check | The stars never go away. How long do you last? If you like, every minute pays |
| Drift Points | Points while you slide, up to five times as much for a long one. A crash takes it all |
| Repo Man | Find the marked car, steal it and get it 250 m away. Each one in a row pays more |
| Ride Swap | Your car turns into another one every few seconds, at full speed |
| Midas Touch | Every car you get into turns to gold, silver, bronze, hot pink, purple, blue or black. Cars near you too, if you like |
| Money Rain | Bags of cash appear around you |

## Powers and disasters

![The pages FPV & attack drone, Bodycam, Natural disasters, Powers, Ride animals and Zombies & Purge of the Vexx GTA 6 mod menu](menu/docs/new.png)

| | What it does |
|---|---|
| Rewind | Hold a button to go back up to 10 seconds, with your car, your speed and your health |
| Stop time | Everybody and every car around you stands still, and you keep moving |
| Portals | Put two, then walk or drive through. With a portal gun, and traffic can use them too |
| Tornadoes | They come after you and pull in cars, people and things |
| Earthquake | The ground shakes, cars jump, the lights go out, and two weaker ones follow |
| Hurricane | Strong wind, lightning, power cuts, rising water, and tornadoes in it |
| FPV & attack drone | Easy or acro controls. Drop bombs, or fly it into a target |
| Bodycam | See the game through a police camera, on foot and in the car, with the date, the time and a badge number. Chest, shoulder or helmet, and a dashcam |
| Police vehicles | 32 of them, in 193 looks |
| Purge night | Sirens at 22:00, the city goes dark, and everybody fights until 06:00. Nothing is a crime, and they come for you too if you like |
| Ride animals | Sit on the back of an alligator, a horse, a bear, a tiger or, in the water, a shark, and steer it yourself |

## Lua scripts

Vexx runs small mods that people write in **Lua**. Put a `.lua` file into `/data/xyralscripts/scripts/` on the PS5, and it
shows up under **Vexx > Vexx Scripts** with its own page, even while you play. A script can also come as an `.elf` that you send
like Vexx itself, so that you need no FTP.

- No scripts are included. You choose which ones you want.
- A script can only use the game. It cannot reach your files or the internet.
- When a script has a mistake, the menu shows the line, and everything else goes on.

**Want to write one?** The [script guide](menu/docs/SCRIPTS.md) has everything with examples: rows in the menu, cars, people,
marks on the map, texts on the screen, and events.

## Also only in Vexx

| | What it does |
|---|---|
| One-tap modes | *Untouchable*, *Gun show*, *Street racer*, *Superhero*, *Ghost* and *Stunt driver*, and *My mode*: keep the mods that are on now, and switch them all on again later |
| Chaos Roulette | A countdown on the screen, then something random: a free car, fireworks, flying cars, a new ride, cash rain, three stars and more. With ready-made lists and three of your own |
| Race & Stunt Maker | Drive around and drop gates, place ramps, containers and hay bales, then race in laps or one way against your best time. Five tracks are kept |
| Photo Mode | The world stands still while you fly around with a camera: zoom, tilt, filters, cinema bars, and your character hidden if you like |
| Performance mode | Fewer cars and people, no blur or glow, and the frame rate on the screen |
| Surprise me, Fast car, Fireworks finale | One press, and it happens |

## Make it yours

Everything about how the menu looks is under **Settings > Customize Menu**:

| | What it does |
|---|---|
| 30 themes | The first ten have a 3D header of their own: *Iced Out*, *Chrome Sunset*, *Neon Sign*, *Candy*, *Deep Freeze*, *Blackout*, *Redline*, *Ultraviolet*, *Platinum* and *Rose Gold* |
| Header | The one of the theme, or always the same |
| Menu looks | Layout, colours and fonts in one press, from *Iced Out* to the *First version* |
| Live themes | Menu colours that move: *Vice sunset*, *RGB*, *Pulse*, *Police* and *Shine* |
| Colours, fonts and layout | A colour for each part, the fonts, the size, the place and what is shown |
| My looks | Keep up to three looks you made |
| Name tag | Your own text in a corner, with the time and your speed |

## Everything else

| Tab | What it does |
|---|---|
| Vexx | Vexx Originals, powers, one-tap modes, Chaos Roulette, Race & Stunt Maker, your Lua scripts and Performance mode |
| Self | God mode, health, movement, flying, abilities, animations, cash and stats, body and face shape, outfits, other characters, and animals to ride |
| Vehicles | Spawn, customize, paint, your own license plate, handling, driving, stunts, protection, towing, the radio and your own music |
| Weapons | Give weapons, ammo, aimbot, special bullets and fun guns |
| Police | Your wanted level: set, clear or freeze it, what the police do, and police vehicles |
| People & Objects | Bodyguards with formations and weapons, companions, a convoy, a chauffeur, and objects, people and animals to place |
| World | Weather, time, gravity, traffic, natural disasters, zombies, Purge night, more gore, bank vaults (V3 only), smoke and other effects, missions and skip cutscenes |
| Teleport | The waypoint, many places, hidden maps, your own saved locations, and a finder for collectibles (V3 only) |
| Camera & HUD | Bodycam, Photo Mode, the drone, camera and screen effects, the map, the frame rate on the screen, and ESP |
| Settings | Themes, headers, colours, fonts and your own looks, hotkeys, the quick wheel, and all active mods in one list |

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
| "Already running." | It is loaded. Press **R3 + D-pad Right** in the game. |
| "Story mode did not start. Send the menu again." | Load all the way into the game, then send the file again |
| "This copy of the game needs kstuff." | You have a retail copy. Load kstuff, then send the menu again. |
| "The menu could not be loaded. See loader.log." | Your game version or copy is probably not supported. The log says why. |
| You liked the old look more | *Settings > Customize Menu > My looks > Use look 3*, or *Settings > Customize Menu > Menu looks > First version* |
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

- [SCRIPTS.md](menu/docs/SCRIPTS.md): write your own Lua scripts for Vexx
- [FORKING.md](base/docs/FORKING.md): make your own menu, with an example, and keep it up to date
- [API.md](base/docs/API.md): what a page or feature can use
- [OFFSETS.md](base/docs/OFFSETS.md): game addresses, and supporting another game version
- [LOADER.md](base/docs/LOADER.md): how the menu gets into the game
- [RENDERING.md](base/docs/RENDERING.md): how it is drawn
- [NATIVES.md](base/docs/NATIVES.md) and [HOOKS.md](base/docs/HOOKS.md): facts about the game

## Credits and license

- **James St-Pierre (jamesst20)**: OpenLeonidaMenu, which this menu is built on, and the way it loads into retail copies
- **ziernaht, ReSo72 and toshixxxx**: their work on OpenLeonidaMenu v0.5, which v0.3 includes
- **[OpenLeonidaModified](https://github.com/ThePirateStoner/OpenLeonidaModified)** by the VI Emotes contributors (MIT): how the game keeps
  collectibles and holds doors open
- **[LeonidaX](https://github.com/a0yark/LeonidaX)** by a0yark (MIT), Basic Menu and gta6karte.de: where the collectibles are
- **[Kerosene](https://github.com/ACDevkit/Kerosene)** (MIT): when a cutscene can be skipped
- **[rage.tools](https://github.com/ragetools/rage.tools)** (MIT): the names of the animations that riders use
- **[Lua](https://www.lua.org/)** 5.4 by Lua.org, PUC-Rio (MIT): the language of the scripts
- **[zodyking](https://github.com/zodyking)**: testing
- **XyraLScripts**: the looks, the themes, the Vexx mods and the script support

MIT, see [LICENSE](LICENSE).

Unofficial fan project, not affiliated with Rockstar Games, Take-Two or Sony. Grand Theft Auto artwork and logos belong to
Rockstar Games and are not covered by the license. Use it at your own risk.
