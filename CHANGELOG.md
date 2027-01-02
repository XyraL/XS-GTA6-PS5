# Changelog

## v1.6

- Vexx updates itself. Keep one file: with internet it loads newer versions from `xyralscripts.dev`, checks their signature, and uses them from the next start on. *Settings*, *Update by itself* turns it off
- *LINK*: you see the shots of the others, with a trail and a flash. *Trails of bullets* under *What you see* turns the trails off
- *LINK*, *Roleplay*: your job beside your name, and hands up
- *LINK*: the host and the admins can put somebody beside them in handcuffs or give them a gun. Nobody else can, and *Get out of handcuffs* always works
- *LINK*, *Meeting place*: a mark on everybody's map, and *Go there*
- *LINK*: what somebody writes shows above their head
- *LINK*: those who stand and parked vehicles send much less
- Fix for wheels and other parts that were gone after changing parts or the look of a vehicle

## v1.5.1

- Loads when another menu or program is already in the game. Before, it stopped with *The menu could not be loaded*
- Tells you when Vexx is already loaded, and no longer goes in a second time
- Works on firmware 5.02 with V2, confirmed by one player
- The log says what was in the way

## v1.5

- *LINK*: other players move smoothly instead of skipping
- A keyboard of our own. The game goes on while you type, also in LINK. The one of the PS5 is still there: *Settings*, *Keyboard of the PS5*
- *LINK*: the weapon wheel no longer puts the game into slow motion
- *Model Changer*: hair and bodies fit. A model that doesn't fit Jason or Lucia gets a whole body of its own. *Body of a new model* changes that. Missions don't start in another body
- Fix for bodyguards who turn on you when you shoot near them. When you send them away, they give up their guns and walk off. *Delete* checks that they are gone
- Other peds who guard a place stay on your side too

## v1.4

- *LINK*, *Voice chat*: those who are near hear you, and a radio reaches everybody on your channel
- *LINK*, *Server settings*: roleplay, world and fun for everybody, like a speed limit, no police, or high jumps
- *LINK*, *Admin*: a password for admins, who can change the settings, announce, bring, hold, heal, silence and ban
- *LINK*: Triangle gets you into the car of somebody else, and no longer pulls them out
- *LINK*: others move smoother, with less delay

## v1.3

- *LINK*: play with friends anywhere. *Host for friends anywhere* gives you a friend code, and they join with it from any home. Your router is asked to let them in (UPnP or NAT-PMP). More in `menu/docs/MULTIPLAYER.md`
- My servers and *Join by address* take friend codes too

## v1.2

- *LINK*, on the first page: multiplayer with up to 32 people on your own network or your own server. See each other walk, drive and shoot, ride in the same car, chat, and go to each other. Save your servers, and come back by itself after a lost connection. More in `menu/docs/MULTIPLAYER.md`
- *Film Looks*: 20 ready looks for the picture, with a strength. Hold the touchpad to compare, change any slider, and save your own. Put looks from others into `/data/xyralscripts/looks/`. More in `menu/docs/LOOKS.md`
- *All colours* on the Colours page: from black and white to twice as strong
- *Custom Cars*: your own cars from files in `/data/xyralscripts/cars/`, each in place of one of the game. **Only with the PKG version of the game.** None are included. More in `menu/docs/CUSTOM_CARS.md`
- *Custom Clothes*: the print of one piece on another, and your own clothes from files in `/data/xyralscripts/clothes/`. Files only with the PKG version
- Lua scripts: pictures on the screen (`ui`), the BuckMe account, clothes, duty, roads, and much more for people and vehicles. Files up to 256 KB, and 1 MB of memory for each script
- Bodyguards: they fight from the vehicle they sit in, take the seats with a gun first, and some can stay beside you while the others go ahead. They can not be police any more, as the game never makes those loyal
- `loader.log` has the console's own report when the game crashes

## v1.1

- *Frame Rate & Graphics*: 60 FPS, a smaller picture size, and less in shadows, reflections, fog and the distance to reach it
- A *Vexx* tab in the game's own settings (pause menu, Settings), with these rows and others such as *Skip cutscenes*. Not in copies of the game that hide their code; there, all of it is in the menu only
- New hotkey: 60 FPS
- Mods and the menu run at the same speed at 30 and 60 FPS
- *Vehicle size*: giant and tiny vehicles, yours or everybody's near you
- *Character size*: be a giant or tiny, everybody else too, or a mix of both. A giant's steps shake the ground and knock people and cars over
- *Object size* for objects that you place, from a toy to a giant
- *XML files*: load maps, cars and outfits that others made with Menyoo, and save your own to share. Put them into `/data/xyralscripts/xml/`
- *PC mods (.asi, .dll)*: runs mods that were made for the PC version with ViceHook, from `/data/xyralscripts/mods/`. **Full use may only work with the PKG version of the game**, and not every PC mod can work. None are included. More in `menu/docs/PC_MODS.md`
- Bodyguards do not just stand there any more. When the game drops them from your group, as it does while the police chase you, they run after you and join again. They also let go of somebody they cannot get at, and come to you when you left them far behind
- *Get in my car at once* in the Bodyguard Menu: your guards sit in the free seats as soon as you get in
- *Ride animals* is out for now

## v1.0.1

- Bodyguards fight back: they attack whoever attacks you or one of them, police and gangs included. Each one takes the nearest, and gets going again when they stop. Before, *My enemies* only meant people the menu had turned against you
- Bodyguards who fell too far behind come back instead of standing still
- *Random look per guard* gives new guards random clothes of the model you picked. The old way, a random person each time, is *Random model per guard* now
- *Delete previous spawn* works with *Spawn inside*. The old vehicle goes once nobody sits in it, and your personal vehicle always stays
- Ride animals: the rider stays on. Before, they could hang in the air while the animal walked off. They sit astride now, move along when the animal walks or runs, and their hips are on its back in every pose
- Convoy: your guards are in their car as soon as you drive off, and it is faster while it is behind you

## v1.0

- Powers: *Rewind* (hold a button to go back up to 10 seconds, car included), *Stop time* (everybody else stands still) and *Portals* (put two, then walk or drive through, also with a portal gun)
- Natural disasters: tornadoes that pull cars in, earthquakes with aftershocks and blackouts, and a hurricane that floods the coast
- FPV & attack drone: easy or acro controls, bombs, or fly it into something
- Bodycam: the game through a police camera, on foot and in the car, with the date, the time and a badge number. On the chest, the shoulder or the helmet, and a dashcam
- Police vehicles: 32 of them, in 193 looks
- Lua scripts: put `.lua` files into `/data/xyralscripts/scripts/`, and each one gets its own page under *Vexx Scripts*. No scripts are included. How to write them is in `menu/docs/SCRIPTS.md`
- Purge night: sirens at 22:00, the lights go out, and everybody fights with whatever they have until 06:00
- Ride animals: 15 of them, from an alligator and a horse to a tiger and, in the water, a shark
- Collectibles: a finder for the nearest one you are missing, and *Mark all of these as found*. V3 only. It stays in your save
- Skip cutscenes
- Open bank vaults (V3 only), and *No alarm*
- Strength and cardio never drop
- More gore: hits go on bleeding, and the dead are thrown back
- 10 tabs instead of 16. The rows on your quick wheel and your hotkeys moved with them
- New hotkeys: Drone, Stop time, Portal here and Bodycam

## v0.4

The menu has a name now: **Vexx**. Settings, outfits and saved cars stay as they are.

- New look *Iced Out*, and ten new themes with a 3D header of their own
- Customize: themes, header, looks, colours, fonts, layout, live themes, three looks of your own and the name tag on one page. The look you had before the update is on *My looks 3*
- Vexx Originals: Speed Bomb, Heat Check, Drift Points, Repo Man, Ride Swap, Midas Touch and Money Rain
- One-tap modes: Ghost, Stunt driver, and My mode for the mods you like
- Chaos Roulette: New ride, Gold rush and Cash rain
- Sorted pages: HUD & Camera, Missions & Radio, a tidier Vehicle Menu, and particles under World. The rows on your quick wheel moved with them

## v0.3

For GTA 6 V2 (`01.002.001`) and V3 (`01.003.001`) on PS5 firmware 14.40 to 14.42, PKG and retail.

- Retail (PSN) copies are supported; load kstuff first. "Shoot anywhere" and "Hurt protected people" do nothing there
- Race & Stunt Maker: build five tracks with gates, ramps and other objects, then race in laps or one way against your best time
- Photo Mode: stop or slow the world and fly around with a camera, with zoom, tilt, cinema bars and lines to aim with
- Chaos Roulette: nine new events, ready-made lists, and three lists of your own
- Performance mode: fewer cars and people, and no blur or glow, with the frame rate on the screen
- A fix for body parts that went missing after changing the character
- The menu no longer uses the game's own memory, so it loads for more people
- From OpenLeonidaMenu v0.5: search inside the long lists, play as an animal, your own license plate, names for saved slots, a list of active mods with undo, and the Japanese copy (PPSA29660)

## v0.2

First public release, for PS5 firmware 14.40 and GTA 6 `PPSA01547` version `01.003.001`.

- Based on OpenLeonidaMenu v0.4 by James St-Pierre
- New look: a dock with icons, cards, new switches and sliders, and a highlight that glides
- Menu looks: six complete looks in one press, with the first one still there
- XyraL Menu: one-tap modes, Chaos Roulette, Surprise me, Fast car and Fireworks finale
- Eight new themes, live themes, and the XyraL tag
