# Lua plugins: everything PocketMine plugins can do

Lua is a second language for writing plugins. It is not a way to call
PocketMine. Lua plugins run directly on the server and should be able to do
everything a PocketMine (API 1.x) plugin can. This list was what was missing
on 2026-12-13; all of it was built and tested in game the same day with the
test plugins in ~/tools/ninecraft/test-plugins (LuaBank, LuaShop, LuaWorlds,
luaparity.lua). The API is in LUA_PLUGINS.md.

## 1. Plugin basics
- [x] plugin.yml in a folder plugin (name, version, author, description, depend, softdepend, loadbefore, commands, permissions)
- [x] header tags for one-file plugins (`-- @name`, `-- @version`, `-- @depend` ...), like PocketMine script plugins
- [x] load order from depend / softdepend / loadbefore; a missing depend skips the plugin with the reason
- [x] commands: aliases, usage (shown when the handler returns false), permission, permission-message
- [x] permissions: register with a default (op, true, false, notop) and children
- [x] give or take a permission for one player (PurePerms-style), honoured by the server's own commands
- [x] plugins talk to each other: `plugin.api` table, `server.plugin(name)`, `server.plugins()`
- [x] on_enable / on_disable / on_command, `server.disable_plugin`, plugin_enable / plugin_disable events
- [x] /plugins lists Lua plugins (names, as PocketMine's does)

## 2. Events like PocketMine's
- [x] priorities (lowest, low, normal, high, highest, monitor) and ignore-cancelled
- [x] a handler can see whether an earlier one cancelled it, and un-cancel it
- [x] `interact` (tap a block, hit a block, tap the air, with the held item), separate from `place` (the block placed)
- [x] block update, game mode change, world change, heal, plugin enable/disable, world load/unload,
      entity interact (hitting another player or a mob)

## 3. Files and data
- [x] the plugin's data folder: read, write, append, list, delete, make folders (only inside it)
- [x] resources shipped in the plugin folder (getResource / saveResource)
- [x] config.yml (getConfig, saveConfig, saveDefaultConfig, reloadConfig)
- [x] YAML and JSON read/write (the YAML reader matches the PHP layer's on 152 of the test plugins' 154 files; the other 2 are broken YAML)
- [x] hashing (md5, sha1, sha256, sha512, crc32, hmac), base64, random bytes

## 4. Players
- [x] display name (used in their chat lines)
- [x] armour slots, held hotbar slot (server side only, as PocketMine 1.x)
- [x] tip and popup messages
- [x] hide / show a player from another
- [x] push them (motion / knockback)
- [x] skin (get/set)
- [x] can fly? entity data bytes (flags)
- [x] entity id
- [x] ops list, op / deop, whitelist and ban lists (with offline players)
- [x] send a raw game message (packet)

## 5. Worlds, blocks, chests
- [x] chest contents: read, set a slot, list chests in a world
- [x] list signs in a world
- [x] light level, highest block
- [x] does a world folder exist
- [x] item names and max stack size

## 6. Server
- [x] server name, port, max players, version, main world, white-list, pvp, difficulty
- [x] the server's command list and permission names
- [x] world generators written in Lua (run on the chunk thread in a Lua state of their own)

## Added later the same day (the "unsupported" PocketMine features, Lua and PHP both)
- [x] each player's own respawn point (Player::setSpawn/getSpawn, /spawnpoint, beds), in any world, kept in
      players/<name>.json; PlayerRespawnEvent::setRespawnPosition works (Lua: return a position)
- [x] BlockBreakEvent getDrops/setDrops (Lua: block.drops, return { drops = ... }): the game's real list, and that list is what drops
- [x] Level::stopTime/startTime (Lua: w:stop_time / start_time / time_stopped), kept in level.dat
- [x] Server::setConfigString/Int/Bool (Lua: server.setting / set_setting)
- [x] a mob moved into another world (Entity::teleport to a Position in another level; Lua: m:tp(world, x, y, z))
- [x] Player::getUniqueId returns a UUID object (pocketmine\utils\UUID); old plugins using it as a list key get its text
- [x] /help lists Lua plugin commands a non-op was given the permission for

## Not tested in game
- `entity_interact` with "tap": the game sends nothing when a player taps another player
  holding a sign (PocketMine plugins don't get it either). "attack" was tested.
- `world_unload` and the `notop` permission default: written, not tried.
- /help for a non-op with a granted Lua command, and "your home bed was missing" after a bed is broken: written, not tried.

## Found on the way
- The PHP layer's `setHeldItemIndex` sends the player a PlayerEquipmentPacket. Sent from Lua, the
  same packet mixed up the player's hotbar (a hotbar slot showed another slot's stack). PocketMine 1.5
  doesn't send it to the player themself. Check the PHP side with a plugin that uses it.
