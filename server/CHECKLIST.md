# Emberstone Server: catching up with Festival's server.properties

An item gets ✅ only after it was tested with a player in game.

| Setting | What it does | Status |
|---|---|---|
| server-port | UDP port | ✅ |
| max-players | how many can join | ✅ |
| gamemode | survival/creative default | ✅ |
| level-name / level-seed | world folder + seed | ✅ |
| spawn-mobs / spawn-animals | turn monster / animal spawning off | ✅ night test: 30 monsters → 0 |
| difficulty | peaceful / easy / normal / hard (+ `difficulty` command) | ✅ peaceful cleared 30 monsters |
| level-type | infinite / flat / old for new worlds | ✅ flat world made + joined |
| white-list | only listed names (and ops) may join; `whitelist on/off/add/remove/list` | ✅ Joiner refused, added, kicked on remove |
| force-gamemode | everyone plays in the default mode; per-player modes ignored | ✅ creative-listed Tester joined in survival |
| pvp | players can't hurt each other when off (+ `pvp on/off` command) | ✅ on: 20→18 + knockback; off: no damage |
| spawn-protection | non-ops can't break/place/use blocks near spawn (logged-in ops can) | ✅ Joiner refused (block + items put back), op Tester placed |
| allow-flight | true = Survival players may fly; false = fliers are put back on the ground (kicked after repeats) | 🟡 built 2026-12-15; not tried with a flying hack client (a normal 0.11.1 client can't fly in Survival) |
| hardcore | death = banned | ➖ not in 0.11.1 (user: skip) |
| announce-player-achievements | tell chat about achievements | ➖ not in 0.11.1 (the game file has no achievements at all) |
| enable-query | server info for server-list tools (GameSpy4 on the game port, token handshake) | ✅ short + full stats, player names listed, bad token ignored, players still join through it |
| enable-rcon | remote console (rcon.port TCP, rcon.password; made for you if empty) | ✅ list / say / where / help replies, say showed in game chat, wrong password refused |

Fixed along the way: grass was purple on new land (color maps weren't loaded).
Fixed along the way: `give <player> <name>` crashed the server for names outside the short alias list (e.g. dirt).
New console commands: `mobs` (counts monsters/animals/items/players), `where <player>` (position, facing, health).

Extras:
- ✅ bans: `ban`, `pardon`, `ban-ip`, `pardon-ip`, `banlist` (banned-players.txt, banned-ips.txt), refused at login with the reason; join messages show the player's address
- ✅ join message: `join-message` ({player} {online} {max} {server}, &a colors, \n new line); tested in game

To check later: `give Joiner stone 2` said it worked but no stone showed up; chat shows item numbers (264) instead of names.

## PocketMine plugins (MCPE 0.11 era, API 1.x)

| Part | Status |
|---|---|
| Loads .phar files and plugin folders (plugin.yml + src/), depend/softdepend order | ✅ |
| Skips plugins for newer MCPE (API 2.0+) with a message | ✅ tested |
| Skips plugins today's PHP can't load, with the reason; others keep running | ✅ tested |
| Plugin stuck in a loop: plugins turned off after 5 s, server keeps running | ✅ tested |
| Commands + permissions from plugin.yml, aliases, show in /help | ✅ /pmhello, /pmgive refused for non-op, /pms alias |
| PlayerJoinEvent / PlayerQuitEvent | ✅ greeting from config |
| PlayerChatEvent: cancel, setMessage, setFormat (colors work in game) | ✅ |
| BlockBreakEvent cancel (block put back) | ✅ grass protected |
| PlayerInteractEvent / BlockPlaceEvent cancel | ✅ (built; not clicked in game yet) |
| EntityDamageEvent / ByEntity: cancel, setDamage | ✅ hit halved |
| Scheduler: delayed / repeating / async tasks | ✅ repeating |
| Config (YAML/JSON/properties/list), saveDefaultConfig, resources/ | ✅ |
| Player: position (x/y/z live), teleport, give items, game mode, kick, address, op | ✅ |
| Inventory reading, setting blocks, non-player entities, other worlds | ❌ not yet (warns once, no crash) |
| Game messages from plugins (Player::dataPacket, Server::broadcastPacket): AddPlayer, RemovePlayer, MovePlayer, Animate built like PocketMine 1.5; other packet classes load but aren't sent yet (warning) | ✅ NPCs shown |
| All game messages a plugin can send now built (35 kinds; layouts read from the game's own write code, not copied): text (chat/raw/translation/popup/tip), time, level events (particles/sounds), add/move/rename/remove entity, item entity, fake blocks, explosion, effects, health, spawn point, difficulty, containers, armor/equipment, links, paintings, batch. Only client-to-server / login ones stay stubs | ✅ tested in game (2026-12-11): popup, tip, chat, raw, translation, time day/night, break + flame particles, explosion smoke, zombie add/rename/move, floating item, fake gold block, health 7, speed icon; no disconnect over 26 messages. Not visually checked: containers, spawn point, difficulty, painting, links |
| Player::getId() = the real game id (was broken: ids are negative 64-bit numbers, the bridge printed them unsigned and PHP clipped them, so effects/motion/interact sent by plugins went to nobody) | ✅ fixed, speed icon shows |
| Mass plugin test (2026-12-11): 62 real 0.11-era plugins loaded together. 51 start; the 11 that don't are broken in their own code or setup (syntax errors in CTF/Lottery/NoMoreBot/BlockReset/SkyWars, typos in Jetpack/SurvivalGames main class, SandRun has no code, ChatScribe's repo misses a generated folder, MyLock wants MySQL, HungerGames uses an unset variable) | ✅ 51/51 of the loadable ones start |
| Loader: only the main class must load (like PocketMine); any other file that would stop PHP is blocked and the plugin runs without it; folder/file names found without caring about case (plugins made on Windows: SRC/, Subcommand vs SubCommand) | ✅ |
| Only plugins for this game load: API 1.0 to 1.12 (MCPE 0.11.1 and older), like PocketMine 1.5; 1.13+ (MCPE 0.12+) is skipped with the reason; a plugin listing 1.12 among others loads | ✅ tested (dummy 1.13 skipped, Cameraman 1.12/1.13/2.0 loads, still 51/62) |
| Fighting (2026-12-11): Entity::attack (event, then the game's Player::hurt with a real damage source: armor, red flash, death stay vanilla), kill, setOnFire/isOnFire/extinguish/fire ticks (game's fire timer), getLastDamageCause (set by every damage event), setMaxHealth (≤ 20), isDead, knockBack | ✅ tested: attack 6, burning with flames on screen, put out, kill, player hit by player = EntityDamageByEntityEvent + knockback, death by player with last cause "entity attack" |
| PlayerDeathEvent::setDeathMessage: the game's own death message (Level::onPlayerDeath → getDeathMessage) is swapped for the plugin's | ✅ tested: "Tester got wrecked" in red |
| Deaths/damage a plugin causes run right after the plugin's call, so PlayerDeathEvent still fires (PocketMine fires it inside the call; the plugin sees the new health one step later) | ✅ |
| BlockUpdateEvent (game's neighbour updates + update queue, thread-safe hook), PlayerItemHeldEvent, hidePlayer/showPlayer, PermissionAttachment, setPositionAndRotation, getDirection | ✅ tested with real plugins (PLUGIN_TESTS.md) |
| Old-PHP fixes while loading (plugin files untouched): NBT Int/Float/String -> IntTag/FloatTag/StringTag; `$x[] = v` on "" makes a list like PHP 5 (compat_push); checked over 233 plugin files, 0 broken | ✅ |
| New API (our own code): NBT (all tags + reader/writer, little-endian), block types (136, Block::$list), item types (115, Item::$list, Tool/Armor, isSword/isPickaxe/tier/durability), entity types (Zombie, Animal, Monster..., NETWORK_ID), AxisAlignedBB, Random, Biome, Generator/Populator/ChunkManager (registering only), particles (24 kinds, numbers checked against the game) + FloatingTextParticle, sounds, Level::addParticle/addSound/getUsingChunk, Network::setName (live world-list name), Server::getNetwork, CallbackTask skips a missing method instead of failing the plugin | ✅ |
| Player::setHealth / heal (game's Mob::heal), setNameTag (game's entity data slot 2, sent by the game), sendPopup / sendTip / sendTranslation as real popups/tips/translations | ✅ tested: 4.5 hearts, popup + tip shown, floating chat text above head and not in player list |
| Player::getSkinData / isSkinSlim, getYaw / getPitch, Utils::randomUUID / dataToUUID, Entity DATA_* constants, Binary | ✅ |
| PlayerMoveEvent (cancel = put back), PlayerRespawnEvent, DataPacketReceiveEvent for InteractPacket (cancel = ignored); only sent while a plugin listens | ✅ |
| Real plugin: KXNPC v2 (API 1.12, NPCs with skins) | ✅ create/remove, PNG + colour skins, name tag, click message, click command, NPC faces you, back after rejoin |
| Transfer to another server: FastTransfer's "strange packet" 0x1b (version 4, address bytes inverted, port) passes through | ✅ moved Tester 19133 -> 19134 in game |
| Real plugin: user's TNTRun 1.2.0, code unchanged | ✅ played full rounds on the test server: /createtnt + golden axe selection, [arena] sign rewritten + live player count, join by sign (also inside spawn protection) and /jointnt, freeze countdown, blocks drop under players, feather speed boost, elimination -> spectator, win / "everyone fell", arena reset, back to spawn, hub transfer. Not seen yet: spectator's bed tap (same path as the feather) |
| Level::setBlock/setBlockIdAt/DataAt, getTile/getTiles (signs), Sign getText/setText, SignChangeEvent (cancel, setLine) | ✅ |
| Inventory: getItem/setItem 0-35, armor 36-39 + setHelmet.., clearAll, getContents, getItemInHand, removeItem; sent once per plugin call | ✅ (setItemInHand not yet) |
| Events: PlayerInteractEvent LEFT_CLICK_BLOCK / RIGHT_CLICK_AIR / real hand item, PlayerDeathEvent (setDrops([]) = no drops), damage causes, PlayerDropItemEvent + InventoryTransactionEvent (drops) | ✅ (drop events not seen in game: 0.11 desktop has no drop key) |
| Game modes 2 (Adventure) and 3 (Spectator), set by plugins, not saved | ✅ spectator seen |
| Effects (Effect class, addEffect/removeEffect), setMotion, Network constants, DataPacket::setChannel | ✅ speed effect seen |
| Fixes found by playing: FullTile passed by address (setBlock crash), signs sent to players (getUpdatePacket), teleport resets fall distance, getSpawnLocation finds the ground (saved spawn height is a placeholder), moves count from the teleport target, anonymous class names in logs | ✅ |
| Old PHP (5/7) code fixed while loading (php/src/emberstone/Compat.php, copies in .engine/php-compat/, plugin files untouched): duplicate static, $s{0}, unbracketed nested ?:, count()/sizeof() of non-lists, implode() old order, each(), create_function() | ✅ unit test + user's TNTRun unchanged (folder and .phar) |
| Test more real 0.11-era plugins from the internet | ❌ next |

## Security (holes in Mojang's 0.11.1 server, found 2026-12-10)

| Hole | Fix | Tested |
|---|---|---|
| Putting an item in a chest crashed the server (calls the missing app object) | chest slots stored by the server itself | ✅ in game |
| Inventory/armor/chest slots: game could set anything (item spawning) | "nothing from nothing" check: moves must balance, crafting must match a real Mojang recipe, pickups credited (Player::take); else undone + resent; 5 in a minute = kick | ✅ honest crafting/chests/pickups; ✅ forged slots, chest, armor, oversized, out-of-range |
| Dropping items you don't have | refused unless in inventory | ✅ forged |
| Chat sender name came from the game (chat as anyone) | server uses the connection's real name; length 255; control/colour codes removed | built |
| Any login name (empty, huge, colours, "Server") | PocketMine rule: 1-16 of A-Z a-z 0-9 _ ; server/console/rcon reserved | built |
| Signs: edit any sign anywhere, any length | 8 blocks, spawn protection, lines <= 64 | built |
| Armor others see came from the game | always the real armor | built |
| Teleport / speed / fly / noclip | set back; 10 a step, 8 b/s on foot (20 flying), 2.5 s floating; riding exempt; grace after teleports/respawn/join/mode change | ✅ forged teleport, speed, fly; ✅ honest walk/jump/fall |
| Reach 12 blocks (Mojang) | break/place 7 (Creative 12), hit 6 (Creative 8) | ✅ forged |
| Instant mining | game's own break time per block/tool, 60% + 150 ms for lag | ✅ honest holding; ✅ forged |
| Instant eating (event 9) | 1.2 s since starting; other events from players ignored | ✅ honest; ✅ forged |
| Furnace slot path | Mojang's (no crash call) | ❌ not tried in game |

## Plugin API added for EssentialsPE (2026-12-13)
- [x] The server's own commands are in the command map (emberstone\ServerCommand, a VanillaCommand). A plugin takes
      a PocketMine command name the PocketMine way (setLabel + unregister, then its own); names PocketMine didn't
      have (/world, /pvp, /gmc...) go to a plugin's command of that name. The server's own stays /emberstone:<name>.
- [x] AsyncTask really runs in the background (a forked copy; result back over a socket, onCompletion on the
      main side). Before, a slow web request (update checks) froze the server until PHP was stopped.
- [x] Player::setAllowFlight/getAllowFlight: the game's "may fly" ability + the AdventureSettingsPacket made as
      the game makes it at join; double jump flies in Survival, the move guard allows it.
- [x] Player::getTargetBlock/getLineOfSight/getDirectionVector/getEyeHeight (transparent ids as keys or a list).
- [x] Player::setDataFlag/setDataProperty/getDataFlag/getDataProperty (bytes of the game's synched entity data:
      vanish = invisible flag, the game syncs it).
- [x] Level::getSafeSpawn (down to the ground, up to 2 free blocks), getHighestBlockAt, getNearbyEntities;
      getSpawnLocation gives the ground height when the world's spawn is "from the top" (y 128).
- [x] A plugin teleport to y 127+ is put down on the ground (as world moves are).
- [x] pocketmine\inventory\Inventory / BaseInventory / ContainerInventory (type hints), setItemInHand.
- [x] EntityLevelChangeEvent::getOrigin/getTarget.

## Permissions (2026-12-13)
- [x] Every command of the server has a permission name: `emberstone.command.<name>`, plus `emberstone.command.kill.other` and `emberstone.spawnprotect.bypass`. Groups: `ninecraft.command`, `ninecraft`. Defaults: ops, or everyone for commands-for-everyone (emberstone.yml)
- [x] Plugins give or take them away per player (PermissionAttachment); a group name covers everything under it, a set value wins over op (as PocketMine)
- [x] PocketMine's names (`pocketmine.command.kick`, `pocketmine.command.time.set`, `pocketmine.command`...) are registered in the plugin layer only, each with the server's name under it
- [x] PocketMine plugins' commands are checked by the plugin's own permission when they run (no op-only gate in front any more)
- [x] /help lists plugin commands a non-op was given (PHP checked their permissions already; Lua now does too)
- [x] Player::getUniqueId is a UUID object; NoCheatPE's list keys made text while it loads; PurePerms /usrinfo works

## Generators, unload, tiles, mobs (2026-12-13)
- [x] Plugin world generators (Generator::addGenerator): run in a separate PHP "GenWorker" over .engine/gen.sock;
      kept per world in worlds/<f>/generator.txt. MyPlot (plots, roads, /p claim) and NotSoFlat (hills, water, trees) checked.
- [x] Level::getProvider/getGenerator/getSeed, setSpawnLocation; unknown generator -> clear message.
- [x] Server::unloadLevel: players moved to main spawn, world saved and dropped; load/unload x3 fine.
- [x] Tile::createTile (chest items, sign text from NBT), also far away (3000,3000).
- [x] Teleport keeps pitch (second move packet, mode 2). Player::setSkin (SkinInfo::updateSkin + re-add for others).
- [x] /help lists the plugin commands that player may use (Guest sees /ppinfo, not /groups).
- [x] Mobs for plugins (src/engine/mobs.c): new Zombie($chunk,$nbt) / Entity::createEntity / a plugin's own class
      = the game's real creature (MobFactory::CreateMob with the full type id, or EntityFactory::CreateEntity),
      fresh unique id (the game's counter can hit ids loaded from the save). Level::getEntities/getEntity include
      every mob and thing; the plugin's object follows the creature each tick. teleport, setHealth, attack, kill
      (dies with drops), close, setNameTag work. Monsters on Peaceful are refused by the game (vanilla) -> logged.
      Checked in game with Mobsters (cow, zombie that burns and kills), minecart, primed TNT (explodes).
- [x] Moving a mob to another world. (A plugin's own spawnTo()/knockBack packets are still not used: the game's creature is sent.)

## Lua plugins, full API (2026-12-13) - see LUA_PLUGINS.md
- [x] Lua calls the same engine actions/questions as PocketMine plugins (engine_act / engine_ask in pocketmine.c,
      answers captured instead of sent to PHP); H.act / H.ask / H.listen in plugins.c.
- [x] Player: pos/yaw/pitch, world, tp (to player, mob, other world), health, hurt, kill, fire, effects, fly,
      gamemode (all 4), hand/slot/set_slot/inventory/clear, name tag, has_permission, ip, run.
- [x] World: block/set_block (names too), sign/set_sign, tree, time, spawn, players, seed, mobs, spawn_mob.
      server.worlds/world/load_world/unload_world/run. Mob: pos, health, hurt, kill, remove, tp, name_tag.
- [x] Events: join leave login chat command break place touch use drop held move damage death respawn sign tick
      disable; handlers return false to cancel or a value to change (chat line, damage amount, death message +
      keep inventory, sign lines, login refusal). move/respawn are made when a Lua plugin listens too.
- [x] Commands with a permission name (checked with has_permission; PurePerms can grant it).
- [x] Checked in game: info/worlds/build/sign/give/mob spawn+tag, break cancelled, chat blocked + changed line,
      fall damage changed to 1, death message + kept sword, /secret refused for a non-op. Loads beside all 57 PHP plugins.

## Lua plugins can do what PocketMine plugins can (2026-12-13) - see LUA_PARITY.md
Lua is a second language for plugins, not a way into PocketMine: it runs on the server directly.
- [x] plugin.yml / `-- @name` headers, depend/softdepend/loadbefore order, on_enable/on_disable/on_command,
      plugin.yml commands (aliases, usage, permission, permission-message) and permissions (defaults, children).
- [x] Plugins share APIs (`plugin.api`, `server.plugin`), data folder files, config.yml, resources,
      json/yaml/base64, hashing (C: src/plugin/lua_lib.c; formats: src/plugin/plugin_formats.lua, embedded).
- [x] Event priorities + ignore_cancelled + `ev` (cancelled/cancel/uncancel); new events interact,
      entity_interact, block_update, gamemode, world_change, heal, world_load/unload, plugin_enable/disable.
- [x] Per-player permissions (also sent to the server's own commands), ops/whitelist/ban lists, server info,
      item names + stack sizes, chests, signs, light, highest block, tip/popup, hide/show, push, skin, packets.
- [x] World generators in Lua (src/level/lua_gen.c: own Lua state on the chunk thread, "lua:<name>" in generator.txt).
- [x] Fixed on the way: commands Lua plugins ran (p:run, server.run) never ran when no PocketMine plugin
      was loaded (now done each tick: pm_after); block updates now reach Lua plugins too.
- [x] Tested in game with LuaBank, LuaShop, LuaWorlds and luaparity.lua (test-plugins), with Joiner as the
      second player; all 64 PocketMine plugins still load beside them.

## PocketMine features that were "unsupported" (2026-12-13)
- [x] Player::setSpawn/getSpawn + respawn event changes: src/player/spawns.c (own list in players/<name>.json, the game's
      setRespawnPosition hooked for beds). Tested: plugin point, other world, event moves it, kept after restart, bed.
- [x] BlockBreakEvent::setDrops: src/level/drops.c (the game's drops caught at Level::addEntity; refused from
      Player::canDestroy on, so a chest's contents still spill). Tested: PHP diamonds, Lua gold, stone -> cobble, chest spill.
- [x] Level::stopTime/startTime (Level::setDayCycleActive per world; frozen time reported). Tested, kept after restart.
- [x] Server::setConfig*: properties_set (live where possible; unknown keys kept). Tested pvp from PHP and Lua, motd kept.
- [x] Moving a mob to another world: saved + loaded the game's way (mob_move_world). Tested (Lua pig to the main world).
- [x] Player::getUniqueId = UUID object + compat rule for list keys. Tested: PurePerms /usrinfo, NoCheatPE loads.
- [ ] Not tried in game: /help with a granted Lua command for a non-op, broken-bed message, PHP mob move.
- [ ] Still open: more tile types
- Health Boost works in vanilla 0.11.1 (checked 2026-12-19): the game's own Player::getMaxHealth = 24 + 4 x level with MobEffect::healthBoost, heal respects it, gold-heart effect icon shows. `/effect <p> health_boost <s> <level>` then healing = more hearts, no bypass needed. Absorption is in the code but shows nothing (no icon, no extra hearts). Small gap: clearing Health Boost leaves health above 20 (Java clamps it).
- Optional idea, not a missing feature (nothing in vanilla 0.11.1 gives more than 20 health): health above 20. The 0.11.1 game CAN show it (checked 2026-12-19: 40 = 2 rows of hearts, 100 = 5 rows; stays through peaceful regen and rejoining). Not built yet: the game's own Mob::heal caps at 20, so set_health/setMaxHealth need a per-player max (heal, eating, regen must respect it).
- Item::setCustomName: not possible in vanilla 0.11.1 (the game has no item names to show; needs a game-side mod). Not a missing feature.
      (furnace...), rare packets sent by plugins, entity data that isn't a byte.

## Game file safety + APK in setup (2026-12-13)
- [x] utils/apk.c: the APK's signed file list (META-INF/MANIFEST.MF) must be the genuine one for 0.11.1 x86 (pinned SHA-1;
      Mojang AB signature verified by hand with openssl), and every unpacked file must match its SHA-1 in it. Unpacks into
      .engine/game.new, then moves it in place; a refused old copy is kept as game.old-<time>, never deleted.
- [x] Every start: libminecraftpe.so must match Mojang's (also with --game). --any-game skips the check (unsafe).
- [x] No game + at a terminal: setup screen asks for the APK (finds *.apk in the server folder, Downloads, Desktop, home;
      takes a typed or dragged path). Tested: ARM APK refused, tampered APK (one asset changed) refused, genuine unpacked
      (437 files), changed .so refused on start, APK dropped in the folder replaces it.

## Crash reports (2026-12-13)
- [x] src/utils/crash.c: a crash of the server program itself (not a plugin error) prints a red message and writes
      crashes/crash-<date>.txt (signal, thread, call chain, plugins, last 30 log lines). Installed again after the game
      loads (the game/Android layer set their own handlers). Tested with kill -SEGV.

## Future (asked 2026-12-13)
- [ ] Server mod support (server-side mods; new mobs need a server mob type + a Ninecraft game-side mod)
- [ ] Client <-> server verification: join handshake (required mods, unauthorized mods blocked; server-side checks stay the real defense)

## First-start setup (2026-12-13)
- [x] src/utils/setup.c: on the first start (no server.properties, at a terminal) 8 questions in the server window
      (name, mode, difficulty, plugins both/lua/php/none, max players, pvp, white-list, op); saved; --no-setup skips it.
- [x] server.properties "plugins": both | lua | php | none (which plugins load). Tested in a terminal: every answer saved,
      Steve made op, only Lua plugins started. Piped/scripted starts (no terminal) skip the questions as before.

## Economy, login, chest plugins (2026-12-13)
- [x] Server::getLanguage (pocketmine\lang\BaseLang), getOPs, getWhitelist (lower-case names, no comment lines)
- [x] chat runs through PlayerCommandPreprocessEvent before PlayerChatEvent (plugins can stop or change plain chat)
- [x] Compat: `@f(...)` on a built-in returns null instead of stopping the plugin when an argument has the wrong type (PHP 5 did that)
- [x] Block classes: subclasses (StillWater, WallSign, FenceGate*, Furnace, StillLava, Leaves2, Wood2) passed their id as data; Leaves2 = 161, Wood2 = 162. Every block and item id checked (tools/blockcheck.php, itemcheck.php: `php tools/blockcheck.php server/php`)
- [x] Tested in game: SimpleAuth, EconomyAPI, EconomyJob, EconomyLand, EconomyShop, EconomySell, ChestLocker (see PLUGIN_TESTS.md)

## More worlds (2026-12-11 to 13)
- [x] Players' games get the terrain of the world they are in (each loaded world now sends through the main
      world's packet sender; before, extra worlds' chunks never left the server: players saw the main world's
      blocks, or froze where they had none). Checked: sg1 forest/lake, arena2 at 1500/1500, back to main.
- [x] Arriving at a placeholder spawn (y 127+): held up until the ground stops changing, then put on it; lifted
      out for a few seconds if blocks appear where they stand. Survival: 20/20 health on arrival.
- [x] One entity-id counter shared by all worlds (no id clashes after a world change).
- [x] Plugin block changes in chunks that aren't loaded: queued, the chunk (and its 8 neighbours) asked for,
      made in order once ready; reads see queued blocks; a plugin teleport to near queued changes waits for them.
- [x] Tree::growTree (+ OakTree etc.): a sapling of that kind grown by the game (Sapling::growTree).
- [x] Chest tiles (2026-12-13): getTile -> Chest, getInventory() (27, or 54 for a double chest) / getRealInventory(),
      setItem/getItem/addItem/contains/clearAll..., in any world, also in chunks that aren't loaded (writes queued
      with the block changes); chests listed in getTiles. The game's ChestTileEntity::setItem: saved, and whoever
      has it open sees the change at once. Checked in game with ResetChest (/cr reset, /cr clear while open).
- [x] Changes made in far chunks survive a restart (chest at 3000/3000: items there after stop + start).
- [x] Reading blocks in a chunk that isn't loaded asks the game for it (a later read sees it).
- [x] Void world type (/world create <f> <seed> void, generateLevel kind 3): empty, one bedrock at 0,64,0; checked in game.
- [x] src/level/worlds.c + engine/game.c: extra worlds = the game's own ServerInstance::loadLevel (created with Mojang's generator if missing), ticked like the main one, saved with it
- [x] network routing: getPlayer searches every world, handler pointed at the player's world during their packets, broadcasts only to that world (chat + batched moves to all), per-world entity id ranges
- [x] moving players: queued to end of tick, Level::removeEntity / set erase / destroyRegion / prepareRegion / addPlayer; old world's players + mobs forgotten, new world's players shown, its time sent
- [x] disconnect from an extra world: quietly back to main spawn first (saved with main players)
- [x] /world list|load|create|tp ; tested: Tester + Joiner both moved to arena2, both clients alive, new terrain streamed in
- [x] checked in game (2026-12-11): different worlds = can't see each other or each other's digging (copy of the main world side by side); same world = see each other + the holes; back to main works; quit from an extra world -> rejoin at main spawn, no ghost
- [x] fixed: the game's batched block changes went to every world (now sent at each world switch)
- [x] /world debug switch removed
- [x] /world create ... flat / void / <plugin generator>: the game makes a flat world underneath, our blocks replace each chunk as it loads (FlatLevelSource::loadChunk hook)
- [x] PHP: Server::loadLevel/generateLevel/getLevelByName/getLevels, per-level Level objects (blocks, spawn, players), Player::teleport across levels, getLevel()
- [x] then SGLite, SkyBlock, MyPlot (SkyWars and HungerGames are broken in their own code; see PLUGIN_TESTS.md)

## Windows version (2026-12-15)

Built as one `emberstone-server.exe` (no extra DLLs). Tested under wine; still needs a test on a real Windows PC.

| Part | Status |
|---|---|
| Starts, makes worlds/, settings, LAN address list | ✅ |
| Player joins and plays (was crashing: fixed struct-return ABI, see GAME_ABI in utils/compat.h) | ✅ |
| Save + stop (`stop`, closing the window) | ✅ stop / 🟡 window close not tested |
| enable-query | ✅ |
| enable-rcon (password made with Windows' random numbers) | ✅ list / say / status, wrong password refused |
| Lua plugins + their data files | ✅ homes + spawn: /sethome, /home, data saved |
| Crash reports | ✅ |
| PocketMine (PHP) plugins with php.exe (PHP 8.5 x64 + Microsoft Visual C++ Redistributable; php.ini turns on the modules plugins use) | ✅ the 86-plugin test set: same 65 loaded / 8 skipped as Linux |
| Plugin safety check without fork (a fresh php.exe per check, see php/src/emberstone/Child.php) | ✅ (one difference: two plugins with the same class name aren't caught; the server keeps the first) |
| PHP world generators (helper php.exe on a local TCP port + key, .engine/gen.port) | ✅ NotSoFlat world made and walked in |
| Async tasks (each in a fresh php.exe, result through a file) | ✅ EssentialsPE update check, EconomyAPI /topmoney |
| Bridge speed (Windows pipes: look again at once instead of Sleep(1) = 15 ms; 64 KB pipes) | ✅ 6x faster under wine; heavy every-step plugins (pmptemplate) still ~10x slower than Linux under wine: test on a real PC |
| Start time with many PHP plugins (each safety check starts php.exe) | 🟡 86 plugins: 45 s under wine (Linux 6 s) |

## Effects + mob spawn crash (2026-12-19)
- [x] Strength works in vanilla 0.11.1 (cow test: punch 2 damage; Strength I 3; Strength III 6). Health Boost works (see above). Absorption: in the code, shows nothing.
- [x] FIXED crash: a plugin spawning a mob (Lua w:spawn_mob, PocketMine spawn) before any plugin block change since start crashed the server (chunk_ready used game functions looked up only by edits_ready). Released 1.0 packages have this bug.
