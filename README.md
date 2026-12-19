# Emberstone Server 1.0.1

Server software for **Minecraft: Pocket Edition 0.11.1**. It runs Mojang's real 0.11.1 game code, so
survival, mobs and worlds work exactly like the original. On top of that it has its own settings,
protection against cheats, more worlds, a remote console, and plugins in **Lua** or **PocketMine (PHP)**.

> **Not an official Minecraft product. Not approved by or associated with Mojang or Microsoft.**
> Emberstone Server includes **no Minecraft game files**. You need your own copy of
> Minecraft PE 0.11.1, the **x86** APK (not the phone / ARM one).

## Start it

**Windows:** double-click `emberstone-server.exe`.
**Linux:** open a terminal in this folder and run `./emberstone-server`.

The first time, it asks for your Minecraft PE 0.11.1 x86 APK (drag it into the window, or put it in
this folder first). The APK is checked against Mojang's signature, so a changed copy is refused. Then
it asks a few questions to set up the server. After that it just starts.

Players on the same Wi-Fi see the server in their world list. Others add it by your address and port
(19132 unless you change it).

Type `help` in the server window for commands, `stop` to save and quit, `credits` for thanks.

## What you need

- **Windows:** Windows 10 or 11. For PocketMine (PHP) plugins, add PHP 8 for Windows to `bin/php/`
  (steps in `bin/php/PUT-PHP-HERE.txt`). Lua plugins and everything else need nothing extra.
- **Linux:** a 64-bit or 32-bit Linux that can run 32-bit programs (the game is a 32-bit x86 library).
  For PocketMine plugins, PHP 8 (`php` on the PATH, or put it in `bin/php`).

## Plugins

Put plugins in `plugins/`:
- **Lua** plugins (`.lua`): see `LUA_PLUGINS.md`.
- **PocketMine** plugins for API 1.x (MCPE 0.11 era): `.phar` files or folders with a `plugin.yml`.

Only add plugins you trust: they run on your computer. Please read `SAFETY.md`.

## Licence

Emberstone Server is free software under the **GNU General Public License v3** (`LICENSE`).
Anyone may use it, share it and change it. If you share it, changed or not, share its source code too,
under the same licence: it is in `source/`. The parts it is built on keep their own licences: see
`CREDITS.md` and `licenses/`.

Copyright (C) 2026 the Emberstone Server authors.
