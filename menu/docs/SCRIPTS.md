# Scripts for Vexx

You can write your own mods for Vexx in Lua, with your own rows in the menu. You need a text editor and nothing else.

1. Write a file that ends in `.lua`, such as `hello.lua`.
2. Put it into `/data/xyralscripts/scripts/` on the PS5, for example with FTP. Vexx makes the folder.
3. Open **Vexx > Vexx Scripts**, choose your script, and switch on **Run this script**.

When you change the file, the script starts again by itself. A script that is on starts with the game.

```lua
menu.title('Hello')

menu.button('Say hello', function()
    notify('Hello from my script!')
end)
```

A script can only do what is on this page. It cannot reach files on the PS5, the internet, or the game's memory.

## The language

It is Lua 5.4 with `string`, `table`, `math`, `utf8` and `coroutine`. If you have made scripts for FiveM, you know most
of it: `CreateThread`, `Wait`, `vector3`, `AddEventHandler`, `TriggerEvent` and `Citizen.Wait` are here too. The natives
of GTA V are not, as GTA 6 has others.

## The menu

Your rows are on the page of your script, in the order in which you make them.

```lua
menu.section('Driving')

local fast = menu.toggle('Fast cars', false, function(on)
    notify(on and 'Fast' or 'Slow')
end, 'What the menu says below the row')

local speed = menu.number('Speed', {min = 0, max = 100, step = 5, value = 50, unit = '%'}, function(value)
    print('speed', value)
end)

local colour = menu.choice('Colour', {'Red', 'Green', 'Blue'}, function(place, name)
    notify('Now it is ' .. name)
end)

local score = menu.info('Score', '0')
score:set('12')
print(fast:get(), speed:get(), colour:get())
```

| | |
|---|---|
| `menu.title(text)` | what the menu calls your script |
| `menu.section(label)` | a heading |
| `menu.button(label, fn, about)` | |
| `menu.toggle(label, on, fn, about)` | `fn` gets `true` or `false` |
| `menu.number(label, options, fn, about)` | `options` has `min`, `max`, `step`, `value` and `unit` |
| `menu.choice(label, names, fn, about)` | up to 24 names; `fn` gets the place, from 1, and the name |
| `menu.info(label, text, about)` | a text that you can change |
| `row:get()`, `row:set(value)` | setting a value does not call `fn` |
| `row:label(text)`, `row:remove()` | |

`about` can be left out everywhere.

## Time

Everything that takes longer runs in a thread, which waits in between. A loop without `Wait` would stop the game, so Vexx
ends it with an error.

```lua
CreateThread(function()
    while true do
        Wait(1000) -- milliseconds; Wait(0) is the next frame
        if player.wanted() > 3 then
            notify('Run!')
        end
    end
end)

SetTimeout(5000, function() notify('Five seconds are over') end)
```

You can use `Wait` in the script itself, in threads, in the functions of rows, and in events. `clock()` is the number of
milliseconds since your script started. The time stands still while the game is paused.

## Events

```lua
on('vehicleEntered', function(car)
    notify('You are in a ' .. car:name())
end)

on('race:won', function(place) notify('Place ' .. place) end)
emit('race:won', 1)
```

| Event | What the function gets |
|---|---|
| `playStarted` | |
| `playerDied`, `playerRevived` | |
| `vehicleEntered`, `vehicleLeft` | the vehicle |
| `weaponChanged` | the name of the weapon, or `nil`, and the one before |
| `wantedChanged` | the stars, and how many there were before |
| `menuOpened`, `menuClosed` | |
| `stopped` | your script ends; `Wait` does not work here |

Events of your own have a colon in their name. They stay inside your script.

## Places

`vector3(x, y, z)` is a place or a direction, in metres. You can add and subtract them, and multiply or divide them by a
number. `#v` is the length.

```lua
local here = player.position()
local there = here + vector3(10, 0, 0)
print(#(there - here), here:distance(there))
```

Wherever a place is needed, you can also give a person, a vehicle or an object. A heading is in degrees: 0 is north, 90 is
west.

## The world

```lua
CreateThread(function()
    local car = world.spawnVehicle('Dominator', player.entity():offset(0, 6), player.heading())
    if car then
        car:paint()
        car:plate('VEXX')
        world.mark(car)
    end
end)
```

| | |
|---|---|
| `world.spawnVehicle(name, place, heading, look)` | waits until it is there; `nil` when the game does not make it; `look` is a look by the name the game has for it, such as `'buffalo6_police_main/buffalo6_police_vicecity'` |
| `world.spawnPerson(name, place, heading)` | people and animals |
| `world.spawnObject(name, place, heading, exact)` | on the ground; with `exact` as `true` right at the place |
| `world.people(radius)`, `world.vehicles(radius)`, `world.objects(radius)` | a list of those around the player |
| `world.ground(place)` | the place on the ground below it, or `nil` |
| `world.openPlace(near, far)` | a free place around the player |
| `world.road(near, far)` | a place on a road, and the heading of the traffic; `nil` when nobody drives there |
| `world.roadAt(place)` | the nearest road, and the heading of the traffic; `nil` when there is none |
| `world.roadAhead(place, heading, metres)` | the same, so many metres along the road and around its bends |
| `world.parking(place)` | a free place at the side of a road close by, and a heading |
| `world.carPlace(metres)` | flat ground with room for a car, so many metres from the player; a heading; and whether nothing is in the way to the road |
| `world.isClear(from, to)` | whether nothing solid is between two places |
| `world.pavement(place)` | where people walk, close to a place |
| `world.isLoaded(place)` | whether somebody can stand there already |
| `world.waypoint()` | where the player has set the waypoint, or `nil` |
| `world.time()`, `world.setTime(hour, minute)` | the hour and the minute |
| `world.setWeather(name)`, `world.resetWeather()` | `sunny` `clear` `clouds` `overcast` `overcastdark` `misty` `fog` `drizzle` `shower` `rain` `thunder` `thunderstorm` `hurricane` `sandstorm` |
| `world.explode(place, kind, damage)` | `grenade` `molotov` `plane` `firework` `lightning` `rocket` |
| `world.mark(place)` | a mark on the map, with `mark:move(place)` and `mark:remove()` |

A name is one from the menu, or a part of it. What the makers of the game called a model works too.

What your script makes goes away when it ends. Use `car:keep()` for what should stay. A script can have 64 things at once;
then the oldest one goes.

These give you lists of names:

| | |
|---|---|
| `names.vehicleKinds()`, `names.vehicles(kind)` | without a kind all of them |
| `names.weaponKinds()`, `names.weapons(kind)` | |
| `names.peopleGroups()`, `names.people(group)` | |
| `names.objectGroups()`, `names.objects(group)` | |

## People, vehicles and objects

What is gone ignores everything, so nothing goes wrong when a car was removed meanwhile. `car:exists()` tells you.

| All of them | |
|---|---|
| `exists()`, `kind()`, `name()` | the kind is `person`, `animal`, `vehicle` or `object` |
| `position()`, `setPosition(place)`, `heading()`, `setHeading(degrees)` | |
| `forward()`, `offset(right, ahead, up)`, `distance(place)` | |
| `velocity()`, `setVelocity(vector)`, `push(vector)`, `speed()` | metres per second |
| `health()`, `isAlive()`, `kill()`, `burn()` | |
| `freeze(on)`, `invincible(on)`, `visible(on)` | |
| `remove()`, `keep()` | |

| People | |
|---|---|
| `setHealth(health)`, `heal()`, `revive()` | |
| `walkTo(place, pace)`, `wander()`, `stop()` | `walk`, `run` or `sprint` |
| `attack(person)`, `flee(person)`, `cower(seconds)` | the player when you name nobody |
| `follow()`, `stopFollowing()` | they are on the player's side from then on |
| `ignoreEvents(on)` | they do not run from shots and fights |
| `giveWeapon(name, amount)` | |
| `vehicle()`, `enter(car, seat)`, `leave()` | seat 0 is the driver's |
| `driveTo(place, speed, wild)`, `driveAround(speed, wild)` | for a driver; `wild` as `true` is around everybody and through red lights |
| `goTo(entity, metres, pace)`, `face(entity)`, `stand(seconds)` | to somebody who moves too, up to so close |
| `stayBeside(entity, right, ahead, pace)` | walks along, so many metres away |
| `act(name)` | something people do in the street, such as `stand_write_notebook` |
| `play(file, clip, again)` | an animation; `false` while its file loads, so try again |
| `handsUp(entity)`, `cuff(on)`, `isCuffed()` | |
| `hidePrompts(on)` | the game offers the player nothing to do with them |
| `drunk(on)` | they sway and stumble |
| `board(car, seat, pace)`, `seat()` | walks there and gets in; the seat they are in, or `nil` |
| `parkAt(place, heading)`, `brake(seconds)`, `chase(entity)` | for a driver |
| `isIdle()`, `isDown()`, `knockDown()` | |

| Vehicles | |
|---|---|
| `repair()`, `wash()`, `paint()`, `upgrade()`, `plate(text)` | |
| `engine(on)`, `lock(on)`, `doors(open)`, `hood(open)`, `trunk(open)`, `honk(seconds)` | |
| `siren(on, silent)`, `isSirenOn()` | with `silent` as `true` only the lights |
| `beacon(on)` | the orange lights of a tow truck |
| `person(seat)` | who sits there, or `nil` |
| `plateText()` | what is on the license plate |
| `burstTyres()` | |
| `hazards(on)`, `searchlight(on)`, `hold(on)` | `hold` keeps it where it is |
| `ahead(metres, behind)` | up to 8 vehicles in front of it, or behind it, the nearest first |
| `seats()`, `isSeatFree(seat)`, `putOnGround()`, `explode()` | |

| Vehicles and objects | |
|---|---|
| `size()` | width, length and height in metres |
| `upright()` | 1 on its wheels, 0 on its side, -1 on its roof |
| `attachTo(entity, right, ahead, up, nose, turn)`, `detach()` | the metres between their middles, the degrees that its nose is up, and those that it is turned to the left |

`on` can be left out and is `true` then.

## The player

`player.entity()` is somebody like the others, with all the functions for people.

| | |
|---|---|
| `player.position()`, `player.heading()`, `player.vehicle()` | |
| `player.teleport(place, exact)`, `player.isTeleporting()` | loads the world there first |
| `player.health()`, `player.isAlive()`, `player.heal()` | |
| `player.wanted()`, `player.setWanted(stars)` | |
| `player.money()`, `player.addMoney(dollars)`, `player.takeMoney(dollars)` | cash |
| `player.bank()`, `player.addBank(dollars)`, `player.takeBank(dollars)` | the BuckMe account; it takes 300,000 at once and holds 2,000,000 |
| `player.area()` | the name of the area, in the player's language |
| `player.looksAt(metres)` | the person or vehicle in the middle of the screen, or `nil` |
| `player.onDuty(on)` | nothing the player does is a crime, and the police leave them alone |
| `player.weapon()`, `player.fillAmmo(name)` | `player.entity():giveWeapon(name)` gives one |
| `player.takeWeapons(list)`, `player.isTakingWeapons()` | several, one after the other; what the player brought along makes room for them |
| `player.hasWeapon(name)`, `player.weapons()` | whether they carry one, and the names of all but tools |
| `player.putAway(name)`, `player.emptyHands()` | |
| `player.wearClothesOf(name, part, ...)` | the clothes of a person of the game on the player's own body, without these parts: `hat` `eyes` `mask` `headset` `vest` `gloves` |
| `player.isDressing()` | whether clothes are on their way, and what went wrong the last time |
| `player.clothesPart(part, on)` | whether this part of the clothes is on, or `nil`; with `on` it goes on or off |
| `player.clothes()`, `player.wearClothes(text)` | what the player wears as a text for `storage`, and the way back |
| `player.isWoman()`, `player.showFront(on)` | the camera shows the player from the front, and the right stick turns it |

## The screen and the controller

What you draw is there for one frame, so draw it in a loop with `Wait(0)`. Places on the screen go from 0 to 1. A colour
is a number such as `0xFF8800`.

```lua
CreateThread(function()
    local goal = player.position() + vector3(0, 50, 0)
    while true do
        Wait(0)
        draw.text('Reach the ring', 0.5, 0.1, 70, 0xFFFFFF, 'center')
        draw.ring(goal, 3, 0x00FF88)
        draw.label(goal, 'Here')
        if player.position():distance(goal) < 3 or input.pressed('l3') then
            break
        end
    end
end)
```

| | |
|---|---|
| `draw.text(text, x, y, size, colour, align)` | `left`, `center` or `right` |
| `draw.title(big, small, colour)` | in the middle of the screen |
| `draw.box(left, top, width, height, colour, solid)` | |
| `draw.label(place, text, colour, size)` | a text at a place in the world |
| `draw.dot(place, colour, size)`, `draw.line(from, to, colour)`, `draw.ring(place, radius, colour)` | |
| `notify(text)` | the game's own help text, for some seconds |
| `input.held(button)`, `input.pressed(button)` | `cross` `circle` `square` `triangle` `l1` `r1` `l2` `r2` `l3` `r3` `up` `down` `left` `right` `options` `touchpad` |
| `input.stick('left')` | how far it is to the right and up, from -1 to 1 |
| `input.menuOpen()` | |
| `input.hide(button, ...)` | the game does not see these buttons in this frame |

## Pictures

`ui` draws panels, texts, and the buttons of the controller as the game shows them. Say what is in the picture, then call
`ui.show()`. It stays until the next `ui.show()`, so you only have to draw it again when something changes. The screen is
1920 wide and 1080 high on any TV. Nobody sees it while the menu is open or the game is paused.

```lua
CreateThread(function()
    for left = 10, 0, -1 do
        ui.start()
        ui.box(60, 60, 360, 110, 0x0B1220, 0.9, 14)
        ui.fade(60, 60, 360, 6, 0x2F7BFF, 0xFF3B4E)
        ui.text('Time left', 84, 78, 24, 0x9FB2CC)
        ui.digits(('%02d'):format(left), 84, 112, 40, 0xFF5A4F)
        ui.button('cross', 380, 130, 40)
        ui.show()
        Wait(1000)
    end
    ui.hide()
end)
```

| | |
|---|---|
| `ui.start()`, `ui.show()`, `ui.hide()` | begins a new picture, shows it, and takes it away |
| `ui.box(x, y, width, height, colour, solid, radius)` | `solid` is from 0 to 1, `radius` that of its corners |
| `ui.fade(x, y, width, height, first, second, solid, radius, angle)` | from one colour to another, to the right, or turned by an angle |
| `ui.circle(x, y, radius, colour, solid)` | |
| `ui.ring(x, y, inner, outer, from, to, colour, solid)` | a part of a ring; the angles are in degrees, clockwise from the top |
| `ui.shape(colour, solid, x1, y1, x2, y2, x3, y3, ...)` | 3 to 32 corners |
| `ui.text(text, x, y, size, colour, align, font, width)` | `y` is the top of the line; a text that is wider than `width` becomes smaller |
| `ui.paragraph(text, x, y, width, height, size, colour, font)` | on as many lines as it needs |
| `ui.digits(text, x, y, height, colour, faint)` | like on a clock, with `0` to `9`, `-`, `.`, `:` and some letters; `faint` is how much of the dark parts one sees |
| `ui.button(name, x, y, size)` | `up` `down` `left` `right` `leftright` `updown` `cross` `circle` `square` `triangle` `l1` `r1` `l2` `r2` `l3` `r3`; `x` and `y` are its middle |
| `ui.layer(name)` | `back` or `front`; all texts and buttons of a layer are in front of its boxes, so what covers a text goes to `front` |
| `ui.width`, `ui.height` | 1920 and 1080 |

The fonts are `condensed` `regular` `bold` `sans` `sansbold` `book` `machine` `headline` `handwriting`. A picture can have
240 things with 4096 letters, 72 texts and 12 buttons on each layer, and 3 scripts can show one at the same time.

## Keeping values

```lua
local best = storage.get('best', 0)
storage.set('best', best + 1)
```

A text of up to 400 letters, a number, `true` or `false` stays when the game is closed. `nil` removes it. Each script has
its own.

## When something is wrong

Vexx shows the error with the line, and it stays on the page of your script. `print` writes to the log,
`/data/xyralscripts/loader.log`. `script.name()` is the name of your file, and `script.stop()` switches your script off.

If the game closes soon after scripts started, they stay off the next time until you switch them on again.

| The most | |
|---|---|
| Scripts in the folder, and running at once | 40, and 16 |
| Size of a file, and of all together | 256 KB, and 1 MB |
| Memory of a script | 1 MB |
| Threads of a script | 32 |
| Rows of a script, and of all together | 40, and 160 |

## For everybody who shares scripts

A script can also be a payload that is sent like Vexx itself, so that nobody needs FTP. It puts the script into the folder
and ends; Vexx sees it at once, even while the game runs. This makes one:

```
make installer
python3 base/tools/pack_scripts.py --installer build/installer.elf --out my-script.elf my-script.lua
```

The first line needs the PS5 payload SDK, see [Build](../../README.md#build). The second one needs only Python.

Vexx comes without scripts. When you give yours to others, say what it does and how to use it. Vexx is offline only, and so
are scripts.
