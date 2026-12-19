# Lua plugins for Emberstone Server

Emberstone runs two kinds of plugins side by side:

- **Lua plugins**: our own kind, described here.
- **PocketMine plugins** (PHP, API 1.x).

Lua is just another language for writing plugins. A Lua plugin can do what a
PocketMine plugin can (LUA_PARITY.md is the list), and it runs directly on the
server, not through PocketMine. Lua and PocketMine plugins don't call each other.

## Where they go

```
plugins/hello.lua                  one file
plugins/Shop/main.lua              a folder with main.lua
plugins/Shop/plugin.yml            or a folder with a plugin.yml whose main is a .lua file
plugins/Shop/resources/config.yml  files shipped with the plugin
plugins/Shop/data.lua              plugin.data, saved by the server
```

- `/reload` loads plugins again.
- An error in a plugin is logged with its line number. The plugin keeps running, and so does the server.
- A handler stuck in an endless loop is stopped after about a second.
- Plugins run in a sandbox: no `os.execute`, no `require`, and files only inside the plugin's own folder.
  `string`, `table`, `math`, `utf8` and `coroutine` are there, plus `os.time`, `os.clock`, `os.date` and `os.difftime`.

## What a plugin says about itself

A folder plugin can have a `plugin.yml`, written as for PocketMine:

```yaml
name: Shop
version: 1.0
main: main.lua
author: you
description: Sells things
depend: [Bank]              # loaded after Bank; skipped if Bank is missing
softdepend: [Chat]          # loaded after Chat if it's there
loadbefore: [Other]
commands:
  buy:
    description: Buy something
    usage: "/buy <item>"
    aliases: [purchase]
    permission: shop.buy
    permission-message: "You can't buy here"
permissions:
  shop:
    default: op
    children:
      shop.buy:
        default: true
```

A one-file plugin puts the same things in comment lines at its top:

```lua
-- @name Shop
-- @version 1.0
-- @author you
-- @depend Bank
-- @softdepend Chat, Other
```

Without either, the plugin's name is its file or folder name and its version is 1.0.0.
Names may use letters, digits, spaces, `.`, `-` and `_`.

## A first plugin

```lua
-- plugins/hello.lua
server.on("join", function(p)
  p:msg("Welcome, " .. p.name .. "!")
end)

server.command("heal", { permission = "op", description = "heal yourself" }, function(p, args)
  p:set_health(20)
  p:msg("Healed")
end)

server.on("break", function(p, block)
  if block.id == 7 then          -- bedrock
    p:msg("Not that one")
    return false                 -- cancels it
  end
end)
```

## Starting and stopping

The plugin file runs when it loads (PocketMine's onLoad). After every plugin is
loaded, each one is turned on, in load order. A plugin may define:

| Function | When |
|---|---|
| `on_enable()` | it is turned on. An error here turns it off again |
| `on_disable()` | it is turned off: server stop, `/reload`, or `plugin.disable()` |
| `on_command(sender, name, args, label)` | a plugin.yml command that has no function of its own. `name` is the command, `label` what was typed (maybe an alias). Return `false` to show the usage |

## plugin

| Field / function | What it does |
|---|---|
| `plugin.name`, `.version`, `.description`, `.authors`, `.website` | from plugin.yml or the header |
| `plugin.data` | a table saved for you (on stop, and every few minutes) |
| `plugin.api` | put functions here for other plugins; they get this table with `server.plugin(name)` |
| `plugin.config` | config.yml from the data folder, as a table |
| `plugin.save_default_config()` | copies the shipped config.yml if there's none, then reads it |
| `plugin.save_config()` / `plugin.reload_config()` | writes `plugin.config` / reads it again |
| `plugin.read(file)` / `plugin.write(file, text)` / `plugin.append(file, text)` | files in the data folder (`plugins/<name>/`). Folders are made as needed |
| `plugin.read_yaml(file)` / `plugin.write_yaml(file, t)` | the same, as YAML |
| `plugin.read_json(file)` / `plugin.write_json(file, t [, pretty])` | the same, as JSON |
| `plugin.exists(file)` | `"file"`, `"folder"` or nil |
| `plugin.list([folder])` / `plugin.delete(file)` / `plugin.mkdir(folder)` | |
| `plugin.resource(file)` / `plugin.save_resource(file [, replace])` | files shipped in the plugin folder (`resources/` first) |
| `plugin.enabled()` / `plugin.disable()` | |

A path that leaves the data folder (`..`) is refused: the function returns nil and `"not allowed"`.

## server

| Function | What it does |
|---|---|
| `server.on(event, fn [, priority])` | listen to an event (list below). `priority` is `"lowest"`, `"low"`, `"normal"`, `"high"`, `"highest"` or `"monitor"`, or a table `{ priority = "high", ignore_cancelled = true }` |
| `server.command(name, [opts], fn)` | add `/name`; `fn(sender, args, argline)`. For a plugin.yml command, gives it its function |
| `server.players()` | everyone online (Player list) |
| `server.player(name)` | a player online (exact name or unique start), or nil |
| `server.broadcast(text)` | message to everyone |
| `server.log(...)` / `print(...)` | to the server window, tagged with the plugin's name |
| `server.run(line)` | run a command as the console (on the next tick) |
| `server.worlds()` / `server.world([name])` | loaded worlds; no name gives the main world |
| `server.world_exists(name)` | is there a saved world by that name? |
| `server.load_world(name, [kind, seed, options])` | load a saved world. With `kind` ("normal", "flat", "void" or a generator's name) it is created if missing |
| `server.unload_world(name)` | players there go to the main world; the world is saved and closed |
| `server.generator(name, file)` | a world generator (below) |
| `server.time()` / `server.set_time(t)` | the main world's time |
| `server.setting(key)` / `server.set_setting(key, value)` | a server.properties setting (text). Setting one saves it; pvp, difficulty, white-list, spawn-protection, spawn-mobs/animals, force-gamemode and server-name take effect at once, the rest after a restart. Keys the server doesn't use are kept for plugins |
| `server.after(sec, fn)` / `server.every(sec, fn)` | timers; return an id |
| `server.cancel(id)` | stop a timer |
| `server.plugin(name)` | another Lua plugin's `plugin.api` table (nil if it isn't loaded or was turned off) |
| `server.plugin_info(name)` / `server.plugins()` | `{ name, version, description, authors, website, enabled }` |
| `server.disable_plugin(name)` | turn a plugin off |
| `server.info()` | `{ name, port, max_players, version, world, white_list, pvp, difficulty }` |
| `server.commands()` | the server's own commands: `{ name, aliases, usage, description }` |
| `server.permissions()` | every permission name: `{ [node] = { default, description, plugin } }` |
| `server.add_permission(node, default, description, children)` | default `"op"`, `"true"`, `"false"` or `"notop"`; children `{ node = true/false }` |
| `server.item(name)` | `id, aux` for an item name ("diamond", "wool:14") |
| `server.item_info(id [, aux])` | `{ id, aux, name, max_stack }`, or nil. Also takes a name or an item table |
| `server.ops()` / `server.is_op(name)` / `server.op(name)` / `server.deop(name)` | players need not be online |
| `server.whitelist()` / `server.is_whitelisted(name)` / `server.whitelist_add(name)` / `server.whitelist_remove(name)` | |
| `server.bans()` / `server.is_banned(name)` / `server.ban(name, reason)` / `server.unban(name)` | `bans()` gives `{ name, reason }` |
| `server.ip_bans()` / `server.is_ip_banned(ip)` / `server.ban_ip(ip, reason)` / `server.unban_ip(ip)` | |

Changes made with `op`, `ban`, `whitelist_add` and the like go through the server's own
commands, so they happen on the next tick.

### Commands

`opts.permission` controls who may use the command:

- `"op"`: ops only (the default for `server.command`).
- `"everyone"`: anyone (the default for plugin.yml commands without a permission).
- A permission name such as `"shop.sell"` (or `"a;b"`: either one).

`opts.description`, `opts.usage`, `opts.aliases` and `opts.permission_message` work as in plugin.yml.
A handler that returns `false` shows the usage, as in PocketMine. `sender` is the console when it is
typed in the server window.

## Permissions

Permissions work as PocketMine's: each has a default (op, true, false, notop) and may have children.
Giving a parent gives its children; setting a parent to false sets each child to the opposite of its value.

| Method | What it does |
|---|---|
| `p:has_permission(node)` | plugins' permissions and the server's own (`emberstone.command.time`...) |
| `p:set_permission(node, true/false)` | give or take one for this player (as a PurePerms attachment). The server's own commands follow it too |
| `p:unset_permission(node)` | back to the default |
| `p:permissions()` | `{ [node] = true/false }` for every plugin permission they have |

## Player

| Method | What it does |
|---|---|
| `p.name` | the name |
| `p:online()` | still here? |
| `p:msg(text)` | message to them (`§` colour codes work) |
| `p:tip(text)` / `p:popup(text [, subtitle])` | the fading lines in the middle and above the hotbar |
| `p:display_name()` / `p:set_display_name(text)` | the name their chat lines use (nil: back to their name) |
| `p:pos()` | `x, y, z, yaw, pitch` (y is their feet) |
| `p:world()` | the World they're in |
| `p:tp(x, y, z [, yaw, pitch])` | move them. `p:tp(other_player)`, `p:tp(mob)` and `p:tp(world, x, y, z)` (into another world) also work |
| `p:push(x, y, z)` / `p:knockback(from_x, from_z [, strength])` | a push in blocks per tick, as PocketMine's setMotion / knockBack |
| `p:health()` / `p:set_health(n)` | health is 0–20 |
| `p:hurt(n [, cause])` | damage the game's way; armour counts |
| `p:kill()` | kill them |
| `p:fire(seconds)` / `p:on_fire()` | set them on fire / are they burning? |
| `p:effect(id, seconds, level)` / `p:clear_effects()` | effect ids are the game's: 1 speed, 3 haste, 5 strength, 8 jump, 10 regeneration, 11 resistance, 12 fire resistance, 14 invisibility… |
| `p:fly(true/false)` / `p:can_fly()` | allow flying / are they allowed? |
| `p:gamemode()` / `p:set_gamemode(m)` | "survival", "creative", "adventure", "spectator" |
| `p:give(item, count)` | item by name ("diamond", "wool") or id |
| `p:hand()` | the held item: `{ id, count, aux }` |
| `p:held_slot()` / `p:set_held_slot(i)` | the hotbar slot they hold, 0–8 (setting it is the server's side only, as in PocketMine 1.x) |
| `p:slot(i)` / `p:set_slot(i, item, count, aux)` | inventory slot, counted from 0 |
| `p:inventory()` | 40 items: 36 slots, then helmet, chestplate, leggings, boots |
| `p:armor()` / `p:set_armor(slot, item [, aux])` | `{ helmet, chestplate, leggings, boots }`; slot by name or 1–4; item 0 takes it off |
| `p:clear_inventory()` | empty their inventory |
| `p:name_tag(text)` | the name above their head |
| `p:hide(other)` / `p:show(other)` / `p:can_see(other)` | they stop (or start again) seeing another player |
| `p:skin()` / `p:set_skin(bytes, slim)` | the skin's raw bytes (64×32 RGBA) and whether it's the slim kind |
| `p:eid()` | the game's number for them |
| `p:data_byte(i)` / `p:set_data_byte(i, v)` | the game's entity data bytes (0 holds the flags) |
| `p:send_packet(bytes)` | a game message (packet) the plugin built, starting with its id byte |
| `p:spawn_point()` / `p:set_spawn_point(x, y, z [, world])` | their own respawn point (a bed, /spawnpoint or a plugin): `world, x, y, z`, or nil for the world's spawn. It may be in another world. `set_spawn_point(nil)` removes it |
| `p:is_op()` / `p:set_op(true/false)` | |
| `p:ip()` | their address |
| `p:run(line)` | run a command as them (their permissions apply) |
| `p:kick(reason)` | kick them |

## World

| Method | What it does |
|---|---|
| `w.name` | the folder name |
| `w:block(x, y, z)` | `id, meta` |
| `w:set_block(x, y, z, id, [meta])` | `id` can also be a name ("stone"). Far chunks change when they load |
| `w:highest(x, z)` | the y of the highest block that isn't air |
| `w:light(x, y, z [, sky])` | light 0–15: from the sky, or from torches and such |
| `w:sign(x, y, z)` / `w:set_sign(x, y, z, l1, l2, l3, l4)` | read or write a sign's 4 lines |
| `w:signs()` / `w:chests()` | every sign / chest: `{ x, y, z }` each |
| `w:chest(x, y, z)` | its items (27, or 54 for a double chest), or nil |
| `w:set_chest_slot(x, y, z, slot, item, count, aux)` | slot counted from 0; item 0 empties it |
| `w:tree(x, y, z, kind)` | grow a tree: 0 oak, 1 spruce, 2 birch, 3 jungle |
| `w:time()` / `w:set_time(t)` | the world's time |
| `w:stop_time()` / `w:start_time()` / `w:time_stopped()` | freeze the clock (players' skies stop too; kept after a restart) |
| `w:spawn()` / `w:set_spawn(x, y, z)` | the world's spawn point |
| `w:players()` | the players in this world |
| `w:seed()` | the world's seed |
| `w:mobs()` / `w:mob(id)` | every creature and thing in it (not players) |
| `w:spawn_mob(kind, x, y, z [, yaw])` | a new Mob, or nil (that place isn't loaded, or a monster on Peaceful) |

## Mob

Mobs are the game's own creatures. They walk, fight, burn in daylight and drop items the vanilla way.

Kinds: chicken, cow, pig, sheep, wolf, villager, mooshroom, squid, bat, zombie, creeper, skeleton, spider, pigman, slime, enderman, silverfish, cave_spider, ghast, magma_cube. Things: item, tnt, falling_block, arrow, snowball, egg, minecart, boat.

| Method | What it does |
|---|---|
| `m.id`, `m.kind`, `m.type` | its id, kind name and the game's type number |
| `m:alive()` | still there (and alive)? |
| `m:pos()` | `x, y, z, yaw, pitch` |
| `m:world()` | its World |
| `m:health()` / `m:set_health(n)` | its health |
| `m:hurt(n)` | damage it |
| `m:kill()` | it dies, dropping its items |
| `m:remove()` | it's gone, with no drops |
| `m:tp(x, y, z)` / `m:tp(player)` / `m:tp(world, x, y, z)` | move it, into another world too (it keeps its kind, health and name; its `m.id` changes) |
| `m:name_tag(text)` | the name above it |

## Events

Handlers run from the lowest priority to the highest, then `monitor` (which should only watch).
Every handler gets the event's values, then `ev`:

- `ev.cancelled`: did an earlier handler cancel it?
- `ev.cancel()` / `ev.uncancel()`

Returning `false` cancels it too. A handler with `ignore_cancelled = true` is skipped once it is cancelled.
Some events take a changed value, listed in the last column.

| Event | Handler gets | Return to change it |
|---|---|---|
| `join` | player | |
| `leave` | player | |
| `login` | name, address (before they join) | `false` or a reason string: refuse them |
| `chat` | player, message | a string: the new message; `{ line = "..." }`: the whole line shown |
| `command` | sender, the whole line | (false blocks it) |
| `interact` | player, block `{ x, y, z, id, face }` (nil in the air), item held, action: `"tap_block"`, `"hit_block"` or `"tap_air"` | (false stops it: no chest opening, no placing) |
| `entity_interact` | player, the player or Mob, `"attack"` or `"tap"` | |
| `break` | player, `{ x, y, z, id, meta, drops }`: `drops` is what it will drop (a list of items; nil if not known) | `{ drops = { items } }`: drop these instead (`{}`: nothing). Items: `{ id = 264, count = 2 }` or `{ "diamond", 2 }` |
| `place` | player, `{ x, y, z, id, meta, against = { x, y, z, id }, face }` (the block being placed) | |
| `touch` | player, `{ x, y, z, face }` (starting to break a block) | |
| `use` | player, item (using what they hold in the air) | |
| `drop` | player, item | |
| `held` | player, item, slot (changing the held item) | |
| `move` | player, from `{x,y,z}`, to `{x,y,z,yaw,pitch}` | false: back where they were |
| `damage` | player, amount, cause, attacker (a player or nil) | a number: the new amount |
| `death` | player, cause, killer (or nil) | a string: the death message. A table can hold `message`, `keep_inventory = true`, `drop = false` |
| `respawn` | player, x, y, z, world (where they will appear) | `{ x, y, z [, world] }`: there instead |
| `sign` | player, `{ x, y, z }`, `{ l1, l2, l3, l4 }` (writing a sign) | a table of 4 lines |
| `gamemode` | player, the new mode (a plugin changing it) | |
| `world_change` | player, from World, to World (a plugin moving them) | |
| `heal` | player, amount (a plugin raising their health) | a number: the new amount |
| `block_update` | `{ x, y, z, id, meta }` (the game is about to update it: sand falling, water flowing...) | |
| `world_load` / `world_unload` | World | (unload: false keeps it) |
| `plugin_enable` / `plugin_disable` | `{ name, version, ... }` | |
| `tick` | (nothing), 20 times a second | |
| `disable` | (nothing), when the server stops or reloads | |

Tapping a block fires `interact` first, then `place` if the held item places a block. Hitting one
fires `interact`, then `touch`. Using an item in the air fires `interact`, then `use`.

Damage causes (the same numbers as PocketMine's):

| Number | Cause |
|---|---|
| 0 | contact |
| 1 | attack |
| 2 | projectile |
| 3 | suffocation |
| 4 | fall |
| 5 | fire |
| 6 | burning |
| 7 | lava |
| 8 | drowning |
| 9 | block explosion |
| 10 | explosion |
| 11 | void |
| 12 | suicide |
| 13 | magic |
| 14 | custom |

If a Lua plugin and a PocketMine plugin both change the same event, the PocketMine plugin's change wins.

## Libraries

| Name | What it has |
|---|---|
| `json` | `json.encode(t [, pretty])`, `json.decode(text)`, `json.object(t)` (an empty table written as `{}`), `json.null` |
| `yaml` | `yaml.encode(t)`, `yaml.decode(text)` |
| `base64` | `base64.encode(s)`, `base64.decode(s)` |
| `hash` | `hash.md5(s)`, `hash.sha1(s)`, `hash.sha256(s)`, `hash.sha512(s)`, `hash.crc32(s)` (hex; pass `true` as the second value for the raw bytes), `hash.hmac(kind, key, msg)`, `hash.random_bytes(n)`, `hash.random_hex(n)` |

A login plugin stores passwords like this:

```lua
local salt = hash.random_hex(16)
plugin.data.users[name] = { salt = salt, hash = hash.sha256(salt .. password) }
```

## World generators

A generator is a Lua file of its own in the plugin's folder. It runs while the game makes new chunks,
away from the rest of the plugin, so it sees only its own file, `math`, `string`, `table`, `utf8` and
`random(seed)`.

```lua
-- plugins/Worlds/main.lua
server.generator("hills", "hills.lua")
server.command("hills", function(p)
  local w = server.load_world("hillworld", "hills", 1234)
  local x, y, z = w:spawn()
  p:tp(w, x, y, z)
end)
```

```lua
-- plugins/Worlds/hills.lua
function generate(chunk, cx, cz, seed, options)
  chunk:fill(7, 0, 0, 0)                      -- bedrock: id, meta, from y, to y
  local r = random(seed + cx * 7919 + cz)     -- the same numbers for the same chunk every time
  for x = 0, 15 do
    for z = 0, 15 do
      local h = 64 + math.floor(math.sin((cx * 16 + x) / 9) * 4)
      for y = 1, h - 1 do chunk:set(x, y, z, 1) end   -- x, z 0–15 in the chunk, y 0–127
      chunk:set(x, h, z, 2)
      if r:next(40) == 1 then chunk:set(x, r:next(5, 20), z, 56) end
    end
  end
end
```

- `chunk:set(x, y, z, id [, meta])`, `chunk:get(x, y, z)` (gives `id, meta`), `chunk:fill(id, meta, y_from, y_to)`.
- `random(seed)` gives a number maker: `r:next()` is from 0 to 1, `r:next(n)` from 1 to n, `r:next(a, b)` from a to b.
- `options` is the text given to `server.load_world`.
- A world remembers its generator (`worlds/<name>/generator.txt`), so its plugin must be there when it loads again.

## Example plugins

These plugins were used to test all of this (they are not included in the download):

- `LuaBank`: plugin.yml, config, commands, permissions, and an API for other plugins.
- `LuaShop`: sign shop using LuaBank.
- `LuaWorlds`: world generator.
- `luaparity.lua`: `/lp <test>` for each player, world and server function.
