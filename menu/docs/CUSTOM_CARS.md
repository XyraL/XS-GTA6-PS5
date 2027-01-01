# Your own cars and clothes in Vexx

Vexx can put models from files in place of those of the game: a whole car, or a piece of clothing. The game's own files
are never changed. Vexx comes without any models.

> [!NOTE]
> **Models only work with the PKG version of the game.** Disc and store copies hide their code, and the page says so.
> There, nothing of this is done. Only **Swap a print** is for all copies.

> [!WARNING]
> A bad model can crash the game. Keep a copy of your save, and try new ones one at a time.

## Where the files go

Send them to the PS5 with FTP. Vexx makes the two folders. Give each car a folder of its own, with any name:

```
/data/xyralscripts/cars/My Banshee/banshee.pft
/data/xyralscripts/cars/My Banshee/banshee_mid.pft
/data/xyralscripts/cars/My Banshee/banshee_hi.pft

/data/xyralscripts/clothes/My Vest/vest_000_full.pdr
/data/xyralscripts/clothes/My Vest/vest_000_full+hi.pdd
```

The name of the file says what it takes the place of. A car needs all three files: for far away, for the middle and for
close up. Clothes need the `.pdr`; the `+hi.pdd` is for close up. When only the number of a model is known, the `.pdr` can
have that for a name: **File for this piece** on the page shows it.

## What they must be

- Models for the PS5: `.pft`, `.pdr` and `.pdd`. Files for the PC or the Xbox (`.zft`, `.yft`, `.zdr`) have to be
  converted first. Vexx does not do that. A new name is not enough: the triangles have to be cut in another way, or the
  game crashes. Vexx checks the cars for it and leaves those out that are still cut for the PC
- Not packed, and whole: the page tells when one was cut off on its way
- Not larger than 64 MB each. Stay near the size of the game's own, or other things may load late

Wheels, handling, seats, damage and sound stay those of the game's car.

## Switch one on

**Cars:** open **Vehicles > Custom Cars > Spawn your cars** and pick one. It is switched on and put in front of you. When it
waits, the game still uses its own model: drive away from every car of that kind. Cars of that kind in traffic look like
yours too.

**Clothes:** open **Self > Player Model > Custom Clothes**, switch the piece on and read the line under it. Take the piece off
first, so that the game lets go of its own model.

**Look for new files** finds what you sent while the page is open.

**Test custom cars** does all of this with the game's own Cypher. When that works and your car does not, it is the car.

What is on is on again the next time. Only one model at a time can take the same place. **Disable all mods** switches them
off too, but does not bring them back.

## When the game crashes

A model is new until the game had it in use for a while: 10 seconds once all of its files were needed, or a minute with
only some of them. If the game closes before that, it is off the next time, and the page says so. That also happens when
you close the game yourself; just switch it on again.

Should the game close each time it starts, delete the folder in `cars` or `clothes`, or the file
`/data/xyralscripts/custom_models.txt`, which says what is on.

`/data/xyralscripts/loader.log` says what Vexx did last, which files the game read, and what the console wrote about the
crash. To find out whether it is your model, use **Test custom cars**: that one has to work.

## The game's own models

**Save a car's files** and **Save its model's files** copy them to `/data/xyralscripts/export/`, to make your own from
them. They also show up in the list as *saved from the game*. Such a car looks exactly like before when it is on, which is
a good first test.

## Swap a print

On **Custom Clothes**, pick a piece that you wear and copy its print. Then put on another piece, pick it, and put the print
on it. It lasts until the game closes, for everybody who wears that piece.
