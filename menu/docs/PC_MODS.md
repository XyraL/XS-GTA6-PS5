# PC mods in Vexx

Vexx can run mods that were made for the PC version of the game: `.asi` and `.dll` files for the script hook
[ViceHook](https://github.com/0x000NULL/vicehook). The PS5 has the same kind of processor as a PC, so their code runs as
it is, with functions of our own in place of those of Windows and of the script hook. Vexx comes without any mods.

> [!NOTE]
> **Full use may only work with the PKG version of the game.** Disc and store copies hide their code, and no more code can
> be added there. The menu says so on the page. Lua scripts and XML files work in every copy.

> [!WARNING]
> A PC mod is a program. Only use mods from people you trust, and only offline. A bad one can crash the game, so all of
> them are off each time the game starts.

## Use one

1. Put the file into `/data/xyralscripts/mods/` on the PS5, for example with FTP. Vexx makes the folder. If the mod has
   an `.ini` with the same name, put it there too.
2. Start the game, and then Vexx. It only makes room for mods when there is one in the folder at that moment.
3. Open **Vexx > PC mods (.asi, .dll)** and switch it on.

Most mods open with a key of a keyboard. There are two ways to press one:

- **Press a key** has the F keys, letters, digits, the number pad and others.
- **Controller as keyboard** makes the D-pad, Cross and Circle the arrow keys, enter and back, or 8, 2, 4, 6, 5 and 0 of the
  number pad, for mods with a menu of their own. The game does not get these buttons as long as it is on.

Pages that a mod adds to ViceHook's menu are below its row. When a mod cannot go on, it is switched off, and the page says
what was missing.

## What works

| | |
|---|---|
| Scripts | Several at once, also with more threads, and waiting |
| Natives | All that this version of the game has |
| Making things | Vehicles, people and objects. They go away when the mod is switched off |
| The world | Who and what is near, rays, weapons, items and money |
| The screen | Text, boxes, lines, messages, objectives and subtitles |
| The menu | Pages with buttons, switches, choices, numbers and links |
| Input | Keys, and the controller as an Xbox controller |
| Settings | The `.ini` with the name of the mod |
| Windows | Memory, threads, time, text and files in the mods folder, and most of the C library |

## What does not work

- Mods that look for places in the PC version's code, or change it: those places are not there
- Mods that draw with DirectX or ImGui
- Mods for another script hook than ViceHook, or for GTA 5
- Mods made with .NET, and the internet
- C++ exceptions: a mod that throws one is stopped

## Make one

[vexx-test.c](../samples/pc-mod/vexx-test.c) is a whole mod in one file: a car, a dog, text on the screen, a page in the menu and
settings. It builds with LLVM on any computer, without Windows:

```sh
python3 base/tools/build_pc_mod.py menu/samples/pc-mod/vexx-test.c vexx-test.asi
```
