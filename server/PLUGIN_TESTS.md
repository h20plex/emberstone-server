# PocketMine plugin tests (MCPE 0.11.1, API 1.0-1.12)

Each plugin runs alone on a fresh test server, Tester joins and uses it. Copies of the plugins: ~/tools/ninecraft/test-plugins
Status: ✅ works · ⚠️ works with gaps · ❌ broken on our side · 🚫 the plugin's own bug (fails on PocketMine too)

| Plugin | Status | What was tested | Fixed on our side |
|---|---|---|---|
| TNTRun | ✅ | full game | (earlier) |
| SimpleAuth 1.7.1 | ✅ | before login: chat, commands, moving blocked ("You must authenticate"); /register; rejoin → /login wrong ("Incorrect password!") then right | every chat line goes through PlayerCommandPreprocessEvent first, like PocketMine (2026-12-13) |
| EconomyAPI 2.0.9 | ✅ | /mymoney /seemoney /givemoney /takemoney /setmoney /pay (both players) /topmoney /mystatus /setlang ko + English (Korean text shows) | Server::getLanguage (BaseLang), getOPs/getWhitelist; `@f()` with a wrong argument answers like PHP 5 (2026-12-13). /topmoney's empty list is the plugin's own math (subtracts ops with no money) |
| EconomyJob 2.0.4 | ✅ | /job list, join tree-cutter, break a log → +$10, /job me, retire | Block::get(17) gave Wood2 with data 17: 11 generated block classes passed their id as data; Leaves2/Wood2 now 161/162 (2026-12-13) |
| EconomyLand 2.0.9 | ✅ | /startp /endp, /land buy ($800), list, here, whose, invite / invitee / r:remove, move, give; other player can't dig ("Owner : Tester"); /landsell 0 → $400 back | - |
| EconomyShop 2.0.7 | ✅ | sign shop/10/stone/5 → "Shop has been created", tap twice → 5 stone, -$10 | - |
| EconomySell 2.0.7 | ✅ | sign sell/5/stone/5 → tap twice → stone taken, +$5 | - |
| ChestLocker 1.2 | ✅ | /lockchest + tap → locked; other player can't open or break ("You aren't the owner"); /unlockchest → other player opens it; /chestlocker info, reload | - |
| Mobsters 0.6.0 | ✅ | /mobster spawn cow/zombie: real game mobs, seen, zombie attacks; getEntities lists every mob | mobs.c, Entity (2026-12-13) |
| MyPlot | ✅ | plot world generator, /p claim | GenWorker, LevelProvider (2026-12-13) |
| NotSoFlat | ✅ | /world create hills 42 notsoflat (NotSoFlatOld.php skipped: PHP 8 signature) | GenWorker (2026-12-13) |
| ChatScribe 1.2.0 | ❌ plugin | its release lacks aliuly\chatscribe\common\mc | - |
| HungerGames 1.2 | ❌ plugin | Main.php:142 uses $pm without setting it (fails on PocketMine too) | - |
| MyLock 1.0.0 | ⚙️ config | needs a MySQL server | - |
| KXNPC | ✅ | NPCs, skins, click | (earlier) |
| FastTransfer | ✅ | /transfer | (earlier) |
| FloatChat | ✅ | chat floats above head, not in player list | FloatingTextParticle, PHP 5 `$s[] =` on strings |
| GlobalShield | ✅ | loads; its event handlers are empty in the plugin itself, so it does nothing | - |
| BlockFreezer | ✅ | water placed stays still (frozen), flows without the plugin | BlockUpdateEvent (game's neighbour updates + update queue) |
| iZone | ✅ (plugin has 2 bugs of its own) | zone made, non-member can't break ("This is a private area"), can't hit players in it, `/izone set` lets them build, `/izone unset` stops them again | PermissionAttachment (real one: per plugin, removable, newest wins), spawn protection is ours and runs first. iZone's own bugs: Zone.php:55 uses x for minZ (zones protect nothing where x > z), iZone.php:457 passes a name where a Zone is needed (`/izone unset` errors after working) |
| RocketPads | ✅ | stand on a gold block → launched forward + up the way you face | Player::knockBack (Minecraft's push), getDirection from yaw (was always 0) |
| Cameraman | ✅ | /cam p twice, /cam start 5 → spectator, camera glides between the points | Player::setPositionAndRotation / setRotation, teleport keeps yaw + pitch |
| HideAllPlayers | ✅ | hold the hide item → other player vanishes; hold the show item → back with skin + name; hidden player walking/hitting doesn't bother the client | Player::hidePlayer / showPlayer / canSee (show = the game's own AddPlayerPacket from the real player), PlayerItemHeldEvent (cancel = keeps old item, inventory resent like PocketMine) |
| (fighting test plugin) | ✅ | attack, kill, fire + put out, PvP hit (damage "by Joiner" + knockback), death by player, custom death message | Entity::attack/kill/setOnFire/isOnFire/extinguish/getLastDamageCause/setMaxHealth/isDead, setDeathMessage (game's message swapped), plugin damage runs after the call so PlayerDeathEvent fires |
| EasyKeep | ✅ | die with sword, blocks, helmet → respawn with all of it, nothing dropped | PlayerDeathEvent::setKeepInventory (items put aside while the game's death runs, then given back) |
| mcg76_CTF | ✅ | /ctf create builds the arena (2.3 s), joinblue/joinred, start → kits given; break the red flag, carry it home, place it on the holder → "Blue Team Captured Enemy Flag", score 1-0, teams sent back, round 2 starts after 30 s | Level::getBlockLightAt/getBlockSkyLightAt (the game's own light), PlayerInventory::getHeldItemIndex/setHeldItemIndex, BlockPlaceEvent now carries the real placed block (was air, so captures never counted), "world" = the main world |
| BamBam | ✅ | /bam with 2 chambers: "Unlucky." → dead; "You survived." → its config commands run (say + give diamond) | plugin.yml `author:` given as a list (was a warning) |
| HealthManager | ✅ | /sethealth 6 → 3 hearts, /randhealth 2 10, /gethealth, /savehealth 8 then rejoin → 4 hearts + "set by an admin" | nothing needed (first-join warning is the plugin reading a player it has not saved) |
| iManager | ✅ | /imanager help list; ipWhitelist on + empty ip.txt → refused "Plugin reason"; 127.0.0.1 listed → joins (its sub-commands are empty in the plugin itself) | PlayerPreLoginEvent + PlayerLoginEvent now fired before the game makes the player (cancel = refused with the kick message), getAddress works during login |
| CatchingTheTail | ❌ plugin bug | unfinished: undefined $gamePlayers, gameStart() without $this, array_shuffle() does not exist, no breaks | fails on PocketMine too |
| SGLite | ✅ as far as it goes | /sg join Map1 loads the world and sends you there, /match1 register answers; the match itself is a stub (never leaves "not ready", ships no match1.php) | needed: worlds + PHP 5 array_push on null (compat layer) |
| SkyBlock | ✅ /is create | island built 100-500 blocks away (queued chunk edits), game-grown tree, starter kit, teleport waits for the island; /is home is a plugin bug (saves coords as one string -> y 0) | needs a void world to look right |
| ResetChest | ✅ | /cr reset fills the listed chests with its items at random slots, /cr clear empties them; with the chest open the screen changes at once; player can take items out | chest tiles (Chest, ChestInventory over the game's ChestTileEntity), Level::getTile/getTiles |
| EssentialsPE 1.1.3 | ✅ (plugin bugs noted) | gets past start-up and replaces /gamemode /kill /tell like on PocketMine; tested in game: getpos, sethome/home, setwarp/warp (also across worlds), heal, spawn, back, depth, kit, item, more, nick, god, fly (flies in Survival), vanish (other player sees nothing, back after), afk, burn, extinguish, ptime, compass, jump, break, msg/r, gamemode c/s, pvp, near, tpa/tpaccept, tphere, seen, world, mute, kill, clearinventory, broadcast | command map with the server's own commands + PocketMine-style takeover, real background AsyncTask (its update check froze PHP), setAllowFlight, getTargetBlock, setDataFlag, getSafeSpawn/getHighestBlockAt, getNearbyEntities, Inventory types, setItemInHand, EntityLevelChangeEvent::getOrigin. Its own bugs: /top adds the ground height to your height (fall), /gamemode 1 (is_int on a string; names work), /powertool with a one-word command does nothing, /tree and /bigtree commented out, economy commands not registered |
| PurePerms 1.2.2 | ✅ | tested in game: groups (Guest/Admin), setgroup, setuperm (also -node to take away from an op), ppinfo, groups; Admin non-op could /gamemode /kick /time, Guest refused, -pocketmine.command.me took /me away | server permission names + PocketMine names under them; /usrinfo on an online player errors (getUniqueId is a string, see CHECKLIST) |
| PureChat 1.3.3 | ✅ | [Guest]/[Admin] in front of chat, changes with the group | needs PurePerms |
