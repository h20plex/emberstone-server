# Credits

Emberstone Server is built on the work of many people. Thank you!

**Emberstone Server's own code is free software under the GNU General Public License v3 (`LICENSE`):**
anyone may use it, share it and change it; anyone who shares it, changed or not, must share its source code
under the same licence. The parts below keep their own licences.

> **Not an official Minecraft product. Not approved by or associated with Mojang or Microsoft.**
> Minecraft is a trademark of Mojang AB. Emberstone Server includes no Minecraft game files: each server
> owner supplies their own copy of Minecraft: Pocket Edition 0.11.1.

## Minecraft: Pocket Edition — Mojang Studios / Microsoft
The game itself. Emberstone Server runs Mojang's real 0.11.1 game code, from the owner's own copy, so
survival, mobs and worlds behave exactly as Mojang made them.

## Ninecraft — MFDGaming and the MCPI-Revival contributors
https://github.com/MCPI-Revival/Ninecraft · MIT licence (`licenses/Ninecraft-MIT.txt`)
Runs Minecraft PE on Linux and Windows. The server uses parts of Ninecraft's code to load the game.

## ancmp — MFDGaming
Apache License 2.0 (`licenses/ancmp-Apache-2.0.txt`)
The Android compatibility layer that loads the game's Android library on a normal computer.
Used unchanged.

## Lua — Lua.org, PUC-Rio (R. Ierusalimschy, L. H. de Figueiredo, W. Celes)
https://www.lua.org · MIT licence (`licenses/Lua-MIT.txt`)
Lua 5.4, the language of Emberstone's own plugins and world generators.

## PHP — The PHP Group
https://www.php.net · PHP License (https://www.php.net/license/)
This product includes PHP software, freely available from https://www.php.net/software/.
A standalone PHP 8 runs PocketMine plugins in a separate process. Emberstone Server is not PHP and is
not endorsed by the PHP Group.

## PocketMine-MP — the PocketMine Team and contributors
https://github.com/pmmp/PocketMine-MP
Thank you for the plugin API that a whole community of plugins was written for. Emberstone Server can run
PocketMine plugins (API 1.x) by providing a compatible API of its own; it does not contain PocketMine-MP code.

## Festival — the oldminecraftcommunity
https://github.com/oldminecraftcommunity/Festival
A PocketMine fork for MCPE 0.11; we used its feature list as a checklist of what a 0.11 server should do.

## MinGW-w64 — the mingw-w64 project (Windows version only)
https://www.mingw-w64.org · ZPL 2.1, MIT (winpthreads) and others (`licenses/mingw-w64-runtime.txt`)
The Windows program is built with MinGW-w64; its runtime and thread library (winpthreads) are part of
`emberstone-server.exe`. GCC's runtime library is used under the GCC Runtime Library Exception.

## PHP for Windows — The PHP Group and the authors of its libraries (Windows version only)
https://windows.php.net · `bin/php/license.txt` and `bin/php/readme-redist-bins.txt`
The official PHP 8.5 build for Windows goes in `bin/php/` (added by the server owner, or included in the
"with PHP" package: only the parts plugins use, otherwise unchanged), with a `php.ini` that turns on the modules
plugins use. It needs Microsoft's Visual C++ Redistributable.

## zlib — Jean-loup Gailly and Mark Adler
https://zlib.net · zlib licence (`licenses/zlib.txt`)
Unpacking the game from the owner's APK, and compressed data for the game and plugins.

## stb — Sean Barrett
https://github.com/nothings/stb · MIT licence (`licenses/stb-MIT.txt`)
stb_image, for reading images such as skins.

## And the plugin authors
Every PocketMine plugin author whose work we tested against (see PLUGIN_TESTS.md): EconomyAPI, SimpleAuth,
PurePerms, PureChat, MyPlot, ChestLocker, KXNPC and many more.
