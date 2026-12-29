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
| `world.spawnVehicle(name, place, heading)` | waits until it is there; `nil` when the game does not make it |
| `world.spawnPerson(name, place, heading)` | people and animals |
| `world.spawnObject(name, place, heading, exact)` | on the ground; with `exact` as `true` right at the place |
| `world.people(radius)`, `world.vehicles(radius)`, `world.objects(radius)` | a list of those around the player |
| `world.ground(place)` | the place on the ground below it, or `nil` |
| `world.openPlace(near, far)` | a free place around the player |
| `world.road(near, far)` | a place on a road, and the heading of the traffic; `nil` when nobody drives there |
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
| `driveTo(place, speed)`, `driveAround(speed)` | for a driver |

| Vehicles | |
|---|---|
| `repair()`, `wash()`, `paint()`, `upgrade()`, `plate(text)` | |
| `engine(on)`, `lock(on)`, `doors(open)`, `siren(on)`, `honk(seconds)` | |
| `seats()`, `isSeatFree(seat)`, `putOnGround()`, `explode()` | |

`on` can be left out and is `true` then.

## The player

`player.entity()` is somebody like the others, with all the functions for people.

| | |
|---|---|
| `player.position()`, `player.heading()`, `player.vehicle()` | |
| `player.teleport(place, exact)`, `player.isTeleporting()` | loads the world there first |
| `player.health()`, `player.isAlive()`, `player.heal()` | |
| `player.wanted()`, `player.setWanted(stars)` | |
| `player.money()`, `player.addMoney(dollars)`, `player.takeMoney(dollars)` | |
| `player.weapon()`, `player.fillAmmo(name)` | `player.entity():giveWeapon(name)` gives one |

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
| Size of a file, and of all together | 128 KB, and 512 KB |
| Memory of a script | 512 KB |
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
