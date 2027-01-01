# Super Monaco GP for the Sega Saturn

A fan-made port of Sega's 1989 arcade game Super Monaco GP to the Sega Saturn. The whole game is there, from the title to the rankings, with the arcade's music, voices and sound effects.

**There are no game files here.** This repository holds the port's own program and a builder, which makes the disc from your own copy of the arcade game.
That includes the arcade's program code: the builder decrypts and translates it from your ROMs, and nothing made from it is kept here.

## Get the disc

**[Open the disc builder](https://johnmorgan42.github.io/Super-Monaco-GP-Saturn/)**, choose your ROM set and download the disc a few minutes later. Everything happens inside your browser. Your files are not uploaded anywhere.

You need the arcade game, **World, Rev B**. MAME calls the set `smgp`. File names do not matter: the builder looks at what is in the files, and they may be in a zip.
The US and Japan versions have a different program and do not work, and neither do the home versions. If a file is not accepted, the builder says what it found.
7z and RAR files have to be unpacked first. Please do not ask for the game here.

The page needs a computer with an up-to-date browser and about 4 GB of free memory. The download is `Super Monaco GP.zip`, with `Super Monaco GP.bin` and `Super Monaco GP.cue` in it.
Unpack it into a folder of its own and open the `.cue` in an emulator. For a Saroo, copy that folder into `SAROO/ISO`: the two files must be directly in it, not in another folder inside it.

## Playing

Free play: press Start. An options menu follows, with the difficulty (easy, medium or arcade), link play, analog controls on or off (experimental), and a sound test.
Start pauses a game, where you can also leave it. A, B, C and Start together go back to the title.
The 3D Control Pad (stick and triggers) and the Arcade Racer wheel are analog. This is experimental: Analog Controls in the options menu shows live what your controller sends, and turns it off if it gives trouble.
Link play is the arcade's own linked mode: two Saturns joined by a link cable, one player on each, both in the same race.

## Building it on Linux instead

```sh
sudo apt install python3 python3-numpy python3-pip gcc-sh-elf gcc-m68k-linux-gnu
pip install capstone z80
python3 build.py /path/to/smgp.zip
```

The disc is then in `disc/`. On Ubuntu 24.04 it is the same as the web page's, byte for byte.

## How it works

| | |
|---|---|
| `src/` | the Saturn program, in C: it stands in for the arcade board's chips |
| `translate/` | decrypts the arcade's main program and turns its three programs (two 68000, one Z80) into C |
| `convert/` | packs the arcade's pictures, tables and sound for the Saturn |
| `romset.py`, `builder.py`, `recipe.json` | the ROM set check, the steps of the build, and what this version consists of |
| `index.html`, `web/` | the disc builder as a web page. It runs the same Python files, and brings GCC along to compile the translated programs |
| `check.py` | looks for game data in the files before they are published |

The page loads one thing from elsewhere: the standard boot header that every Saturn disc needs, from [libyaul](https://github.com/yaul-org/libyaul). It is a fixed version, and its checksum is checked.

## Thanks

To the people behind [MAME](https://www.mamedev.org/), [libyaul](https://github.com/yaul-org/libyaul), GCC, Pyodide, Capstone, Mednafen, Yabause and [Ymir](https://github.com/StrikerX3/Ymir). [Software the page uses](web/LICENSES.md)

## Legal

This is an unofficial fan project, not made, endorsed or licensed by Sega. Super Monaco GP and Sega Saturn are trademarks of Sega. The program and data of the game belong to their owners and are not included.
