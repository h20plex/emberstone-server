-- Emberstone Server plugin system (runs inside the server; plugins never see this file's locals).
-- Edit this file, then run: python3 tools/embed_lua.py  (regenerates plugin_bootstrap_lua.h)
local H, debug, F = ...   -- server functions, the debug library, text formats (plugin_formats.lua)
local fire, has_perm, save_data   -- below

local plugins, handlers, commands, tasks = {}, {}, {}, {}
local next_task = 1
local INSTRUCTION_LIMIT = 50000000   -- about a second of work; stops endless loops

local io_open = io.open   -- captured before io is hidden

-- short errors: the message plus the plugin's own lines from the traceback
local function report(p, err)
  local lines = {}
  for line in tostring(err):gmatch("[^\n]+") do
    if #lines == 0 then
      lines[1] = line
    elseif line:find("plugins/", 1, true) and not line:find("plugin_system", 1, true) then
      lines[#lines + 1] = "  at " .. line:gsub("^%s+", ""):gsub(": in .*", "")
    end
  end
  H.log(("[%s] error: %s"):format(p and p.name or "?", table.concat(lines, "\n")))
end

-- run plugin code: errors are reported, endless loops are stopped
local depth = 0
local function call(p, fn, ...)
  depth = depth + 1
  if depth == 1 then
    debug.sethook(function() error("took too long, stopped", 2) end, "", INSTRUCTION_LIMIT)
  end
  local ok, a, b = xpcall(fn, debug.traceback, ...)
  depth = depth - 1
  if depth == 0 then debug.sethook() end
  if not ok then report(p, a) end
  return ok, a, b
end

---------------------------------------------------------------- players
local Player = {}
Player.__index = Player
Player.__tostring = function(p) return p.name end
Player.__eq = function(a, b) return a.name:lower() == b.name:lower() end
Player.__metatable = "player"   -- plugins cannot change the shared methods

local function player(name)
  if not name then return nil end
  return setmetatable({ name = name }, Player)
end

function Player:online() return H.pos(self.name) ~= nil end
function Player:msg(text) return H.msg(self.name, tostring(text)) end
function Player:pos() return H.pos(self.name) end
function Player:tp(x, y, z)
  if type(x) == "table" then
    x, y, z = x:pos()
    if not x then return false end
  end
  return H.tp(self.name, tonumber(x), tonumber(y), tonumber(z))
end
function Player:give(item, count) return H.give(self.name, tostring(item), math.floor(tonumber(count) or 1)) end
function Player:kick(reason) return H.kick(self.name, tostring(reason or "Kicked")) end
function Player:is_op() return H.is_op(self.name) end
local MODES = { survival = 0, creative = 1, adventure = 2, spectator = 3, s = 0, c = 1, a = 2, sp = 3 }
local MODE_NAMES = { [0] = "survival", "creative", "adventure", "spectator" }
function Player:gamemode() return MODE_NAMES[tonumber(H.ask("mode", self.name)) or 0] end
function Player:set_gamemode(mode)
  local m = MODES[tostring(mode):lower()] or tonumber(mode)
  if not m or not MODE_NAMES[m] then error("game mode must be survival, creative, adventure or spectator", 2) end
  if not self:online() then return false end
  if not fire("gamemode", { self, MODE_NAMES[m] }, 2) then return false end
  H.act("mode", self.name, m)
  return true
end

local World, Mob, world_of, mob_of   -- below

-- where they stand: x, y (feet), z, yaw, pitch
function Player:pos()
  local x, y, z, yaw, pitch = H.ask("pos", self.name)
  if not x then return nil end
  return tonumber(x), tonumber(y), tonumber(z), tonumber(yaw), tonumber(pitch)
end
function Player:world() local w = H.ask("world", self.name) return w and world_of(w) or nil end
-- p:tp(x, y, z [, yaw, pitch]), p:tp(other_player), p:tp(world, x, y, z), p:tp(mob)
function Player:tp(a, y, z, yaw, pitch)
  if not self:online() then return false end
  if getmetatable(a) == "player" or getmetatable(a) == "mob" then
    local w = a:world()
    local x, ay, az = a:pos()
    if not x or not w then return false end
    return self:tp(w, x, ay, az)
  end
  if getmetatable(a) == "world" then
    local x
    x, y, z, yaw, pitch = y, z, yaw, pitch, nil
    local from = H.ask("world", self.name)
    if a.name ~= from then
      if not fire("world_change", { self, world_of(from), a }, 3) then return false end
      H.act("worldtp", self.name, a.name, tonumber(x), tonumber(y), tonumber(z))
      return true
    end
    a = x
  end
  H.act("tp", self.name, tonumber(a), tonumber(y), tonumber(z), yaw and tonumber(yaw) or "", pitch and tonumber(pitch) or "")
  return true
end
function Player:health() return tonumber(H.ask("health", self.name)) end
function Player:set_health(n)
  n = math.floor(tonumber(n) or 20)
  local now = self:health()
  if now and n > now and now > 0 then   -- healing: plugins hear it (PocketMine's EntityRegainHealthEvent)
    local go, change = fire("heal", { self, n - now }, 2)
    if not go then return end
    if type(change) == "number" then n = now + math.floor(change) end
  end
  H.act("health", self.name, n)
end
-- damage the game's way (armour counts); cause: a number as PocketMine's, default "magic"
function Player:hurt(amount, cause) H.act("hurt", self.name, math.floor(tonumber(amount) or 1), tonumber(cause) or 13) end
function Player:kill() H.act("health", self.name, 0) end
function Player:fire(seconds) H.act("fire", self.name, math.floor((tonumber(seconds) or 0) * 20)) end
function Player:on_fire() return (tonumber(H.ask("fire", self.name)) or 0) > 0 end
-- effect ids as the game's (1 speed, 5 strength, 10 regeneration, 14 invisibility...)
function Player:effect(id, seconds, level) H.act("effect", self.name, tonumber(id), math.floor((tonumber(seconds) or 30) * 20), math.max(0, (tonumber(level) or 1) - 1)) end
function Player:clear_effects() H.act("noeffects", self.name) end
function Player:fly(allowed) H.act("fly", self.name, allowed == false and 0 or 1) end
function Player:name_tag(text) H.act("nametag", self.name, tostring(text)) end
function Player:ip() return H.ask("ip", self.name) end
function Player:has_permission(node) return H.ask("hasperm", self.name, tostring(node)) == "1" end
-- run a command as them (checked like one they typed)
function Player:run(line) H.act("run", self.name, (tostring(line):gsub("^/", ""))) end

-- items: { id =, count =, aux = } (id 0 = empty)
local function item(id, count, aux) return { id = tonumber(id) or 0, count = tonumber(count) or 0, aux = tonumber(aux) or 0 } end
function Player:hand() return item(H.ask("hand", self.name)) end
function Player:slot(i) return item(H.ask("slot", self.name, math.floor(i))) end
function Player:set_slot(i, it, count, aux)
  local id = it
  if type(it) == "table" then id, count, aux = it.id, it.count, it.aux end
  if type(id) == "string" then id, aux = H.ask("item", id) end
  H.act("slot", self.name, math.floor(i), tonumber(id) or 0, math.floor(tonumber(count) or 1), tonumber(aux) or 0)
end
-- 36 slots (1-36), then armour (37-40: helmet, chestplate, leggings, boots)
function Player:inventory()
  local out = {}
  for i, v in ipairs({ H.ask("inv", self.name) }) do
    local id, count, aux = v:match("^(%-?%d+):(%-?%d+):(%-?%d+)$")
    out[i] = item(id, count, aux)
  end
  return out
end
function Player:clear_inventory() H.act("clear", self.name) end

---------------------------------------------------------------- more for players (what PocketMine plugins can do)
local function int(v) return math.tointeger(tonumber(v)) or math.floor(tonumber(v) or 0) end
local function send_packet(name, bytes) H.act("packet", name, F.base64.encode(bytes)) end
local display_names, hidden = {}, {}

function Player:display_name() return display_names[self.name:lower()] or self.name end
function Player:set_display_name(text) display_names[self.name:lower()] = text ~= nil and tostring(text) or nil end
-- the game's number for them (packets, entity_interact)
function Player:eid() return math.tointeger(tonumber(H.ask("eid", self.name))) end
-- a game message (packet) built by the plugin: the bytes after RakNet, starting with the packet's id
function Player:send_packet(bytes)
  if not self:online() then return false end
  send_packet(self.name, tostring(bytes))
  return true
end
function Player:tip(text) return self:send_packet(string.pack(">BBs2", 0x85, 4, tostring(text))) end
function Player:popup(text, subtitle)
  local m = tostring(text) .. ((subtitle ~= nil and tostring(subtitle) ~= "") and ("\n" .. tostring(subtitle)) or "")
  return self:send_packet(string.pack(">BBs2", 0x85, 3, m))
end
local ARMOR = { helmet = 0, chestplate = 1, leggings = 2, boots = 3 }
function Player:armor()
  local inv = self:inventory()
  return { helmet = inv[37], chestplate = inv[38], leggings = inv[39], boots = inv[40] }
end
-- slot: "helmet", "chestplate", "leggings", "boots" (or 1-4); item 0 / nil takes it off
function Player:set_armor(slot, it, aux)
  local s = ARMOR[tostring(slot):lower()] or (tonumber(slot) and int(slot) - 1)
  if not s or s < 0 or s > 3 then error("armour slot must be helmet, chestplate, leggings or boots", 2) end
  local id = it
  if type(it) == "table" then id, aux = it.id, it.aux end
  if type(id) == "string" then
    local n, a = H.ask("item", id)
    if not n then error("unknown item '" .. id .. "'", 2) end
    id, aux = n, aux or a
  end
  H.act("armor", self.name, s, int(id or 0), int(aux or 0))
end
-- the hotbar slot they hold (from 0)
function Player:held_slot() return tonumber(H.ask("held", self.name)) end
function Player:set_held_slot(i)
  i = int(i)
  if i < 0 or i > 8 then error("hotbar slot must be 0 to 8", 2) end
  H.act("select", self.name, i)   -- the server's side only, as PocketMine 1.x (their screen keeps its own choice)
end
function Player:can_fly() return H.ask("mayfly", self.name) == "1" end
-- their own respawn point (a bed, /spawnpoint or a plugin): world, x, y, z; nil: the world's spawn
function Player:spawn_point()
  local w, x, y, z = H.ask("pspawn", self.name)
  if not w or w == "" then return nil end
  return world_of(w), tonumber(x), tonumber(y), tonumber(z)
end
-- set_spawn_point(x, y, z [, world]) (in the world they are in if none); set_spawn_point(nil): none
function Player:set_spawn_point(x, y, z, w)
  if x == nil then H.act("pspawn", self.name, "", 0, 0, 0) return end
  if type(x) == "table" and x.name then x, y, z, w = y, z, w, x end   -- (world, x, y, z) works too
  w = w or self:world()
  H.act("pspawn", self.name, type(w) == "table" and w.name or tostring(w), math.floor(x), math.floor(y), math.floor(z))
end
-- the game's entity data bytes (0 holds flags: 1 on fire, 2 sneaking, 8 sprinting, 32 invisible...)
function Player:data_byte(i) return tonumber(H.ask("databyte", self.name, int(i))) end
function Player:set_data_byte(i, v) H.act("databyte", self.name, int(i), int(v)) end
-- skin: the raw bytes (64x32 RGBA), and whether it's the slim kind
function Player:skin()
  local slim, data = H.ask("skin", self.name)
  if not slim then return nil end
  return F.base64.decode(data or ""), slim == "1"
end
function Player:set_skin(bytes, slim) H.act("skin", self.name, slim and 1 or 0, F.base64.encode(tostring(bytes))) end
-- give them a push (blocks per tick, like PocketMine's setMotion)
function Player:push(x, y, z)
  local eid = self:eid()
  if not eid then return false end
  H.act("grace", self.name)   -- the movement checks: the server did this
  return self:send_packet(string.pack(">Bi4i8fff", 0x9f, 1, eid, tonumber(x) or 0, tonumber(y) or 0, tonumber(z) or 0))
end
-- pushed away from (x, z), as a hit does
function Player:knockback(from_x, from_z, strength)
  local x, _, z = self:pos()
  if not x then return false end
  local dx, dz = x - (tonumber(from_x) or x), z - (tonumber(from_z) or z)
  local d = math.sqrt(dx * dx + dz * dz)
  if d <= 0 then return false end
  local s = tonumber(strength) or 0.4
  return self:push(dx / d * s, s, dz / d * s)
end
-- they stop seeing `other` (until show)
function Player:hide(other)
  if getmetatable(other) ~= "player" or self == other then return end
  local key, okey = self.name:lower(), other.name:lower()
  hidden[key] = hidden[key] or {}
  if hidden[key][okey] then return end
  hidden[key][okey] = true
  local eid = other:eid()
  if eid then self:send_packet(string.pack(">Bi8i8", 0x89, eid, eid)) end
end
function Player:show(other)
  if getmetatable(other) ~= "player" then return end
  local h = hidden[self.name:lower()]
  if not h or not h[other.name:lower()] then return end
  h[other.name:lower()] = nil
  if other:online() then H.act("show", self.name, other.name) end
end
function Player:can_see(other)
  local h = hidden[self.name:lower()]
  return not (h and getmetatable(other) == "player" and h[other.name:lower()])
end
function Player:set_op(on) H.act("run", "", (on == false and "deop " or "op ") .. self.name) end

---------------------------------------------------------------- permissions (like PocketMine's: defaults, children, per-player)
local perms, grants = {}, {}
local DEFAULTS = { op = "op", isop = "op", operator = "op", isoperator = "op", admin = "op", isadmin = "op",
  ["!op"] = "notop", notop = "notop", ["!operator"] = "notop", notoperator = "notop", ["!admin"] = "notop", notadmin = "notop",
  ["true"] = "true", ["false"] = "false" }
local function perm_default(v)
  if v == true then return "true" elseif v == false then return "false" end
  return DEFAULTS[tostring(v or "op"):lower()] or "op"
end
local function add_permission(node, default, description, children, owner)
  node = tostring(node)
  local e = perms[node] or { children = {} }
  e.default = perm_default(default)
  e.description = description and tostring(description) or e.description or ""
  e.owner = e.owner or owner
  for child, v in pairs(children or {}) do e.children[tostring(child)] = v ~= false end
  perms[node] = e
end
-- plugin.yml's permissions: { node = { default =, description =, children = { child = true | { ... } } } }
local function add_yml_permissions(map, owner, parent_default)
  if type(map) ~= "table" then return end
  for node, d in pairs(map) do
    if type(d) ~= "table" then d = {} end
    local children = {}
    if type(d.children) == "table" then
      for child, cd in pairs(d.children) do
        if type(cd) == "table" then
          add_yml_permissions({ [child] = cd }, owner, d.default == nil and parent_default or d.default)
          children[child] = true
        else
          children[child] = cd ~= false
        end
      end
    end
    add_permission(node, d.default == nil and parent_default or d.default, d.description, children, owner)
  end
end
-- a node set to value, and its children (a child is the opposite of its setting when the parent is false)
local function set_tree(out, node, value, depth)
  out[node] = value
  local e = perms[node]
  if not e or depth > 16 then return end
  for child, v in pairs(e.children) do set_tree(out, child, (value and v) or (not value and not v), depth + 1) end
end
local function effective(name, op)
  local out = {}
  for node, e in pairs(perms) do
    local d = e.default
    if d == "true" or (d == "op" and op) or (d == "notop" and not op) then set_tree(out, node, true, 0) end
  end
  local g = grants[name:lower()]
  if g then for node, v in pairs(g) do set_tree(out, node, v, 0) end end
  return out
end
has_perm = function(name, node)
  if not name then return true end   -- the server window
  local eff = effective(name, H.ask("op", name) == "1")
  for part in tostring(node):gmatch("[^;]+") do   -- "a;b": either one
    if eff[part] == true then return true end
    if eff[part] == nil and H.ask("hasperm", name, part) == "1" then return true end
  end
  return false
end
-- what was given to them, so the server's own commands follow it too
local function sync_perms(name)
  local out, parts = {}, {}
  local g = grants[name:lower()]
  if g then for node, v in pairs(g) do set_tree(out, node, v, 0) end end
  for node, v in pairs(out) do if not node:find("[%s=]") then parts[#parts + 1] = node .. "=" .. (v and 1 or 0) end end
  table.sort(parts)
  H.act("perms", name, table.concat(parts, " "))
end
function Player:has_permission(node) return has_perm(self.name, tostring(node)) end
function Player:set_permission(node, value)
  local k = self.name:lower()
  grants[k] = grants[k] or {}
  grants[k][tostring(node)] = value ~= false
  sync_perms(self.name)
end
function Player:unset_permission(node)
  local g = grants[self.name:lower()]
  if g then g[tostring(node)] = nil end
  sync_perms(self.name)
end
-- every node they have, as { node = true/false } (the server's own names are checked one by one with has_permission)
function Player:permissions() return effective(self.name, H.ask("op", self.name) == "1") end

local console = setmetatable({ name = "Console" }, {
  __index = {
    online = function() return true end,
    msg = function(_, text) H.log(tostring(text)) end,
    is_op = function() return true end,
    pos = function() return nil end,
    tp = function() return false end,
    give = function() return false end,
    kick = function() return false end,
    gamemode = function() return nil end,
    set_gamemode = function() return false end,
    world = function() return nil end,
    has_permission = function() return true end,
    display_name = function() return "Console" end,
    tip = function() return false end,
    popup = function() return false end,
    run = function(_, line) H.act("run", "", (tostring(line):gsub("^/", ""))) end,
  },
  __tostring = function() return "Console" end,
})

---------------------------------------------------------------- worlds
World = {}
World.__index = World
World.__tostring = function(w) return w.name end
World.__eq = function(a, b) return a.name == b.name end
World.__metatable = "world"
world_of = function(name) return setmetatable({ name = name }, World) end
local function at(w) return "@" .. w.name end

function World:loaded() for _, n in ipairs({ H.ask("worlds") }) do if n == self.name then return true end end return false end
-- block id and data (meta) at x, y, z
function World:block(x, y, z)
  local id, meta = H.ask("block", at(self), math.floor(x), math.floor(y), math.floor(z))
  return tonumber(id) or 0, tonumber(meta) or 0
end
-- id may be a number or a name ("stone", "wool"); far chunks are changed when they load
function World:set_block(x, y, z, id, meta)
  if type(id) == "string" then
    local n, aux = H.ask("item", id)
    if not n then error("unknown block '" .. id .. "'", 2) end
    id, meta = n, meta or aux
  end
  H.act("setblock", at(self), math.floor(x), math.floor(y), math.floor(z), math.floor(tonumber(id) or 0), math.floor(tonumber(meta) or 0))
end
function World:time() return tonumber(H.ask("time", at(self))) end
function World:set_time(t) H.act("time", math.floor(tonumber(t) or 0), at(self)) end
function World:stop_time() H.act("daycycle", at(self), 0) end   -- the clock stops (kept when the server restarts)
function World:start_time() H.act("daycycle", at(self), 1) end
function World:time_stopped() return H.ask("timestopped", at(self)) == "1" end
function World:spawn()
  local x, y, z = H.ask("spawn", at(self))
  return tonumber(x), tonumber(y), tonumber(z)
end
function World:set_spawn(x, y, z) H.act("setspawn", at(self), math.floor(x), math.floor(y), math.floor(z)) end
function World:players()
  local out = {}
  for _, n in ipairs({ H.ask("players") }) do
    if H.ask("world", n) == self.name then out[#out + 1] = player(n) end
  end
  return out
end
-- tree kinds: 0 oak, 1 spruce, 2 birch, 3 jungle
function World:tree(x, y, z, kind) H.act("tree", at(self), math.floor(x), math.floor(y), math.floor(z), tonumber(kind) or 0) end
function World:sign(x, y, z)
  local ok, l1, l2, l3, l4 = H.ask("sign", at(self), math.floor(x), math.floor(y), math.floor(z))
  if ok ~= "1" then return nil end
  return { l1 or "", l2 or "", l3 or "", l4 or "" }
end
function World:set_sign(x, y, z, l1, l2, l3, l4)
  if type(l1) == "table" then l1, l2, l3, l4 = l1[1], l1[2], l1[3], l1[4] end
  H.act("signtext", at(self), math.floor(x), math.floor(y), math.floor(z), tostring(l1 or ""), tostring(l2 or ""), tostring(l3 or ""), tostring(l4 or ""))
end
function World:seed() return tonumber(H.ask("seed", at(self))) end

---------------------------------------------------------------- more for worlds: chests, signs, light
local function positions(list)
  local out = {}
  for _, s in ipairs(list) do
    local x, y, z = s:match("^(%-?%d+) (%-?%d+) (%-?%d+)$")
    if x then out[#out + 1] = { x = tonumber(x), y = tonumber(y), z = tonumber(z) } end
  end
  return out
end
-- a chest's items (27, or 54 for a double chest), or nil if there's no chest there
function World:chest(x, y, z)
  local f = { H.ask("chest", at(self), int(x), int(y), int(z), 0) }
  local size = tonumber(f[1])
  if not size or size < 0 then return nil end
  local out = {}
  for i = 1, size do
    local id, count, aux = (f[i + 1] or ""):match("^(%-?%d+):(%-?%d+):(%-?%d+)$")
    out[i] = item(id, count, aux)
  end
  return out
end
-- slot counted from 0, as Player:set_slot; item 0 (or count 0) empties it
function World:set_chest_slot(x, y, z, slot, it, count, aux)
  local id = it
  if type(it) == "table" then id, count, aux = it.id, it.count, it.aux end
  if type(id) == "string" then
    local n, a = H.ask("item", id)
    if not n then error("unknown item '" .. id .. "'", 2) end
    id, aux = n, aux or a
  end
  H.act("chestslot", at(self), int(x), int(y), int(z), 0, int(slot), int(id or 0), int(count or 1), int(aux or 0))
end
function World:chests() return positions({ H.ask("chests", at(self)) }) end
function World:signs() return positions({ H.ask("signs", at(self)) }) end
-- light 0-15 at a block: the sky's (sky = true) or from torches and such
function World:light(x, y, z, sky) return tonumber(H.ask("light", at(self), int(x), int(y), int(z), sky and 1 or 0)) end
-- the y of the highest block that isn't air, or nil
function World:highest(x, z)
  local col = H.ask("column", at(self), int(x), int(z))
  local top, y = nil, 0
  for id in (col or ""):gmatch("%d+") do
    if id ~= "0" then top = y end
    y = y + 1
  end
  return top
end

---------------------------------------------------------------- mobs (the game's own creatures)
local KINDS = { chicken = 10, cow = 11, pig = 12, sheep = 13, wolf = 14, villager = 15, mooshroom = 16, squid = 17,
  bat = 19, zombie = 32, creeper = 33, skeleton = 34, spider = 35, pigman = 36, zombie_pigman = 36, slime = 37,
  enderman = 38, silverfish = 39, cave_spider = 40, ghast = 41, magma_cube = 42,
  item = 64, tnt = 65, falling_block = 66, arrow = 80, snowball = 81, egg = 82, painting = 83, minecart = 84, boat = 90 }
local KIND_NAMES = {}
for k, v in pairs(KINDS) do if not KIND_NAMES[v] or #k < #KIND_NAMES[v] then KIND_NAMES[v] = k end end
KIND_NAMES[36] = "pigman"

Mob = {}
Mob.__index = Mob
Mob.__tostring = function(m) return m.kind .. " #" .. m.id end
Mob.__eq = function(a, b) return a.id == b.id end
Mob.__metatable = "mob"
mob_of = function(w, id, kind) return setmetatable({ id = id, kind = KIND_NAMES[kind] or tostring(kind), type = kind, w = w }, Mob) end
local function mob_info(m) return H.ask("mob", "@" .. m.w, m.id) end

function Mob:alive()
  local t, _, _, _, _, _, hp = mob_info(self)
  if not t then return false end
  local n = tonumber(t)
  return n >= 64 or (tonumber(hp) or 0) > 0
end
function Mob:world() return world_of(self.w) end
function Mob:pos()
  local _, x, y, z, yaw, pitch = mob_info(self)
  if not x then return nil end
  return tonumber(x), tonumber(y), tonumber(z), tonumber(yaw), tonumber(pitch)
end
function Mob:health() local _, _, _, _, _, _, hp = mob_info(self) return tonumber(hp) end
function Mob:set_health(n) H.act("mobhealth", "@" .. self.w, self.id, math.floor(tonumber(n) or 1)) end
function Mob:hurt(amount, cause) H.act("mobhurt", "@" .. self.w, self.id, math.floor(tonumber(amount) or 1), tonumber(cause) or 13) end
function Mob:kill() self:hurt(1000) end
-- gone, without dying or dropping anything
function Mob:remove() H.act("mobremove", "@" .. self.w, self.id) end
-- tp(x, y, z [, yaw, pitch]), tp(player or mob) (into their world), tp(world, x, y, z [, yaw, pitch])
function Mob:tp(x, y, z, yaw, pitch)
  local to = self.w
  if getmetatable(x) == "player" or getmetatable(x) == "mob" then
    local w = x:world()
    to = w and w.name or to
    x, y, z = x:pos()
  elseif type(x) == "table" and x.name then   -- a World
    to, x, y, z, yaw, pitch = x.name, y, z, yaw, pitch, nil
  end
  if not (tonumber(x) and tonumber(y) and tonumber(z)) then return false end
  if to ~= self.w then   -- the game saves it and loads it there: it gets a new id
    local id = H.ask("mobworld", "@" .. self.w, self.id, to, tonumber(x), tonumber(y), tonumber(z), tonumber(yaw) or 0, tonumber(pitch) or 0)
    if not id or id == "" then return false end
    rawset(self, "w", to)
    rawset(self, "id", id)
    return true
  end
  H.act("mobmove", "@" .. self.w, self.id, tonumber(x), tonumber(y), tonumber(z), tonumber(yaw) or 0, tonumber(pitch) or 0)
  return true
end
function Mob:name_tag(text) H.act("mobtag", "@" .. self.w, self.id, tostring(text)) end

-- every creature and thing in the world (not players)
function World:mobs()
  local f, out = { H.ask("mobs", at(self)) }, {}
  for i = 1, #f - 7, 8 do out[#out + 1] = mob_of(self.name, f[i], tonumber(f[i + 1])) end
  return out
end
function World:mob(id)
  local t = H.ask("mob", at(self), tostring(id))
  return t and mob_of(self.name, tostring(id), tonumber(t)) or nil
end
-- kind: "zombie", "cow", "minecart", "tnt"... or the game's number. nil if it couldn't (not loaded there, or a monster on Peaceful)
function World:spawn_mob(kind, x, y, z, yaw)
  local t = type(kind) == "number" and kind or KINDS[tostring(kind):lower()]
  if not t then error("unknown mob '" .. tostring(kind) .. "'", 2) end
  local id = H.ask("spawnmob", at(self), t, tonumber(x), tonumber(y), tonumber(z), tonumber(yaw) or 0, 0)
  if not id or id == "0" then return nil end
  return mob_of(self.name, id, t)
end

---------------------------------------------------------------- saved data
local function serialize(v, indent, seen)
  indent = indent or ""
  local t = type(v)
  if t == "string" then return ("%q"):format(v) end
  if t == "number" or t == "boolean" then return tostring(v) end
  if t ~= "table" then return "nil" end
  seen = seen or {}
  if seen[v] then return "nil" end
  seen[v] = true
  local keys = {}
  for k in pairs(v) do
    if type(k) == "string" or type(k) == "number" then keys[#keys + 1] = k end
  end
  table.sort(keys, function(a, b)
    if type(a) == type(b) then return a < b end
    return type(a) == "number"
  end)
  local inner = indent .. "  "
  local out = { "{" }
  for _, k in ipairs(keys) do
    local key = type(k) == "string" and k:match("^[%a_][%w_]*$") and k or ("[" .. serialize(k) .. "]")
    out[#out + 1] = inner .. key .. " = " .. serialize(v[k], inner, seen) .. ","
  end
  out[#out + 1] = indent .. "}"
  seen[v] = nil
  return table.concat(out, "\n")
end

---------------------------------------------------------------- libraries every plugin gets
local hash = {}
for _, kind in ipairs({ "md5", "sha1", "sha256", "sha512", "crc32" }) do
  hash[kind] = function(s, raw) return H.hash(kind, tostring(s), raw) end
end
function hash.random_bytes(n) return H.random_bytes(math.floor(tonumber(n) or 16)) end
function hash.random_hex(n) return (H.random_bytes(math.floor(tonumber(n) or 16)):gsub(".", function(c) return ("%02x"):format(c:byte()) end)) end
-- HMAC (as PHP's hash_hmac): hex, or the raw bytes
function hash.hmac(kind, key, msg, raw)
  local block = kind == "sha512" and 128 or 64
  key = tostring(key)
  if #key > block then key = H.hash(kind, key, true) end
  key = key .. ("\0"):rep(block - #key)
  local function xor(c) return (key:gsub(".", function(k) return string.char(k:byte() ~ c) end)) end
  return H.hash(kind, xor(0x5c) .. H.hash(kind, xor(0x36) .. tostring(msg), true), raw)
end

local function readonly(t, name)
  return setmetatable({}, { __index = t, __newindex = function() error(name .. " can't be changed", 2) end, __metatable = name })
end

---------------------------------------------------------------- plugin API
local SAFE = {
  assert = assert, error = error, ipairs = ipairs, next = next, pairs = pairs,
  pcall = pcall, select = select, tonumber = tonumber, tostring = tostring,
  type = type, xpcall = xpcall, rawequal = rawequal, rawget = rawget, rawset = rawset,
  rawlen = rawlen, setmetatable = setmetatable, getmetatable = getmetatable,
  string = string, table = table, math = math, utf8 = utf8, coroutine = coroutine,
  os = { time = os.time, clock = os.clock, date = os.date, difftime = os.difftime },
  json = readonly(F.json, "json"), yaml = readonly(F.yaml, "yaml"), base64 = readonly(F.base64, "base64"),
  hash = readonly(hash, "hash"),
}

local EVENTS = { join = true, leave = true, chat = true, command = true, tick = true, disable = true,
  ["break"] = true, place = true, touch = true, use = true, move = true, damage = true, death = true,
  respawn = true, drop = true, held = true, sign = true, login = true,
  interact = true, entity_interact = true, block_update = true, gamemode = true, world_change = true, heal = true,
  plugin_enable = true, plugin_disable = true, world_load = true, world_unload = true }
-- the server only makes these when a plugin listens, under these names
local LISTEN = { block_update = "blockupdate", entity_interact = "packet" }
local PRIORITY = { lowest = 1, low = 2, normal = 3, high = 4, highest = 5, monitor = 6 }
local MONITOR = 6
local seq = 0

-- Runs an event's handlers, lowest priority first. Each gets the event's values and then `ev`
-- (ev.cancelled, ev.cancel(), ev.uncancel()). Returning false cancels it; another value is a change.
-- Returns: go on (not cancelled), the last change
fire = function(event, args, n, cancelled)
  local list = handlers[event]
  if not list then return not cancelled, nil end
  local ev = { event = event, cancelled = cancelled == true }
  ev.cancel = function() ev.cancelled = true end
  ev.uncancel = function() ev.cancelled = false end
  args[n + 1] = ev
  local change
  for _, h in ipairs(table.move(list, 1, #list, 1, {})) do
    if h.p.enabled and not (h.ignore and ev.cancelled) then
      local ok, result = call(h.p, h.fn, table.unpack(args, 1, n + 1))
      if ok and h.priority ~= MONITOR then
        if result == false then ev.cancelled = true
        elseif result ~= nil and result ~= true then change = result end
      end
    end
  end
  return not ev.cancelled, change
end

local function list_of(v)
  if v == nil then return {} end
  if type(v) ~= "table" then
    local out = {}
    for s in tostring(v):gmatch("[^,%s]+") do out[#out + 1] = s end
    return out
  end
  local out = {}
  for _, x in ipairs(v) do out[#out + 1] = tostring(x) end
  return out
end

-- adds /name (or gives a plugin.yml command its function); aliases too
local function add_command(p, name, opts, fn)
  name = tostring(name):lower():gsub("^/", "")
  local c = commands[name]
  if c and c.p ~= p then error("command /" .. name .. " is already added by " .. c.p.name, 3) end
  if c and c.fn and fn then error("command /" .. name .. " is already added", 3) end
  if c and c.name ~= name then error("/" .. name .. " is already an alias of /" .. c.name, 3) end
  c = c or { p = p, name = name, aliases = {} }
  if fn then c.fn = fn end
  if opts.permission ~= nil then c.permission = tostring(opts.permission) end
  c.permission = c.permission or "op"
  assert(c.permission ~= "", "permission must be 'op', 'everyone' or a permission name")
  if opts.description ~= nil then c.description = tostring(opts.description) end
  c.description = c.description or ""
  if opts.usage ~= nil then c.usage = tostring(opts.usage) end
  local pm = opts.permission_message or opts["permission-message"]
  if pm ~= nil then c.permission_message = tostring(pm) end
  commands[name] = c
  for _, a in ipairs(list_of(opts.aliases)) do
    a = a:lower():gsub("^/", "")
    if not commands[a] then
      commands[a] = c
      c.aliases[#c.aliases + 1] = a
    end
  end
  return c
end

local function info_of(p)
  local d = p.desc
  return { name = d.name, version = d.version, description = d.description, authors = d.authors,
           website = d.website, enabled = p.enabled == true, lua = true }
end

local function find_plugin(name)
  name = tostring(name):lower()
  for _, p in ipairs(plugins) do if p.name:lower() == name then return p end end
  return nil
end

local disable_plugin   -- below
local generators = {}   -- lower name -> name (Lua world generators)

local function make_api(p)
  local server = {}

  -- server.on(event, fn [, priority or { priority = "high", ignore_cancelled = true }])
  function server.on(event, fn, opts)
    assert(EVENTS[event], "server.on: unknown event '" .. tostring(event) .. "'")
    assert(type(fn) == "function", "server.on: function expected")
    local pr, ignore = PRIORITY.normal, false
    if type(opts) == "string" then
      pr = PRIORITY[opts:lower()] or error("unknown priority '" .. opts .. "' (lowest, low, normal, high, highest, monitor)", 2)
    elseif type(opts) == "table" then
      if opts.priority ~= nil then
        pr = PRIORITY[tostring(opts.priority):lower()] or error("unknown priority '" .. tostring(opts.priority) .. "'", 2)
      end
      ignore = opts.ignore_cancelled == true
    end
    seq = seq + 1
    handlers[event] = handlers[event] or {}
    table.insert(handlers[event], { p = p, fn = fn, priority = pr, ignore = ignore, seq = seq })
    table.sort(handlers[event], function(a, b)
      if a.priority ~= b.priority then return a.priority < b.priority end
      return a.seq < b.seq
    end)
    H.listen(LISTEN[event] or event)
  end

  function server.command(name, opts, fn)
    if type(opts) == "function" then fn, opts = opts, {} end
    assert(type(name) == "string" and type(fn) == "function", "server.command(name, [options], function)")
    add_command(p, name, opts or {}, fn)
  end

  function server.broadcast(text) H.broadcast(tostring(text)) end
  function server.log(...)
    local parts = {}
    for i = 1, select("#", ...) do parts[#parts + 1] = tostring((select(i, ...))) end
    H.log("[" .. p.name .. "] " .. table.concat(parts, " "))
  end
  function server.players()
    local out = {}
    for _, n in ipairs(H.players()) do out[#out + 1] = player(n) end
    return out
  end
  function server.player(name) return player(H.find(tostring(name))) end
  function server.worlds()
    local out = {}
    for _, n in ipairs({ H.ask("worlds") }) do out[#out + 1] = world_of(n) end
    return out
  end
  -- a loaded world by folder name (nil: not loaded); no name: the main world
  function server.world(name)
    for i, n in ipairs({ H.ask("worlds") }) do
      if (not name and i == 1) or (name and n:lower() == tostring(name):lower()) then return world_of(n) end
    end
    return nil
  end
  function server.world_exists(name) return H.ask("worldexists", tostring(name)) == "1" end
  -- a world generator: a Lua file (in the plugin's folder) with function generate(chunk, cx, cz, seed, options).
  -- It runs on its own, away from the plugin: see LUA_PLUGINS.md
  function server.generator(name, file)
    assert(type(name) == "string" and name:match("^[%w_%-]+$"), "server.generator(name, file): name of letters, digits, - and _")
    local dir = p.desc.folder or p.desc.main:match("^(.*/)")
    file = tostring(file):gsub("^/+", "")
    if file:find("..", 1, true) then error("the generator file must be inside the plugin's folder", 2) end
    H.gen_register(name, dir .. file)
    generators[name:lower()] = name
  end
  -- loads a saved world; with a kind it is made if missing: "normal", "flat", "void" or a generator's name
  -- (options: text the generator gets)
  function server.load_world(name, kind, seed, options)
    local k = ({ normal = 1, flat = 2, void = 3 })[kind or "normal"]
    local cls = ""
    if not k and kind and generators[tostring(kind):lower()] then k, cls = 4, "lua:" .. generators[tostring(kind):lower()] end
    if not k then error("world kind must be normal, flat, void or a generator's name", 2) end
    local already = server.world(name)
    local r = H.ask("loadworld", tostring(name), kind and 1 or 0, math.floor(tonumber(seed) or 0), k, cls, tostring(options or ""))
    if (tonumber(r) or -1) < 0 then return nil end
    local w = world_of(tostring(name))
    if not already then fire("world_load", { w }, 1) end
    return w
  end
  function server.unload_world(name)
    local w = server.world(name)
    if w and not fire("world_unload", { w }, 1) then return false end
    return H.ask("unloadworld", tostring(name)) == "1"
  end
  -- runs a command as the console
  function server.run(line) H.act("run", "", (tostring(line):gsub("^/", ""))) end
  function server.time() return H.time() end
  function server.set_time(t) H.set_time(math.floor(tonumber(t) or 0)) end

  -- the server itself
  -- a server.properties setting as text (nil: none); set_setting saves it and uses it at once where it can
  function server.setting(key)
    local ok, v = H.ask("getprop", tostring(key))
    if ok ~= "1" then return nil end
    return v or ""
  end
  function server.set_setting(key, value)
    if type(value) == "boolean" then value = value and "true" or "false" end
    H.act("setprop", tostring(key), tostring(value))
  end
  function server.info()
    local name, port, max, version, world, wl, pvp, diff = H.ask("serverinfo")
    return { name = name, port = tonumber(port), max_players = tonumber(max), version = version, world = world,
             white_list = wl == "1", pvp = pvp == "1", difficulty = tonumber(diff) }
  end
  -- the server's commands: { name, aliases = {...}, usage, description }
  function server.commands()
    local f, out = { H.ask("servercmds") }, {}
    for i = 1, #f - 3, 4 do
      out[#out + 1] = { name = f[i], aliases = list_of(f[i + 1]), usage = f[i + 2], description = f[i + 3] }
    end
    return out
  end
  -- every permission name: { node = { default =, description =, plugin = } } (the server's own and the plugins')
  function server.permissions()
    local out, f = {}, { H.ask("permnodes") }
    for i = 1, #f - 1, 2 do out[f[i]] = { default = f[i + 1], description = "", plugin = nil } end
    for node, e in pairs(perms) do out[node] = { default = e.default, description = e.description, plugin = e.owner and e.owner.name } end
    return out
  end
  -- default: "op", "true", "false" or "notop"; children: { node = true/false }
  function server.add_permission(node, default, description, children)
    assert(type(node) == "string" and node ~= "", "server.add_permission(node, default, description, children)")
    add_permission(node, default, description, children, p)
  end
  function server.item(name)
    local id, aux = H.ask("item", tostring(name))
    return tonumber(id), tonumber(aux)
  end
  -- the game's name for an item and how many fit in a stack (nil: no such item)
  function server.item_info(id, aux)
    if type(id) == "table" then id, aux = id.id, id.aux end
    if type(id) == "string" then id, aux = server.item(id) end
    local name, max = H.ask("iteminfo", math.floor(tonumber(id) or 0), math.floor(tonumber(aux) or 0))
    if not name then return nil end
    return { id = math.floor(tonumber(id)), aux = math.floor(tonumber(aux) or 0), name = name, max_stack = tonumber(max) }
  end

  -- ops, white-list, bans (players need not be online)
  function server.ops() return { H.ask("ops") } end
  function server.is_op(name) return H.ask("op", tostring(name)) == "1" end
  function server.op(name) server.run("op " .. tostring(name)) end
  function server.deop(name) server.run("deop " .. tostring(name)) end
  local function entries(which)
    local f, out = { H.ask("accesslist", which) }, {}
    for i = 1, #f - 1, 2 do out[#out + 1] = { name = f[i], reason = f[i + 1] } end
    return out
  end
  local function listed(which, key)
    key = tostring(key):lower()
    for _, e in ipairs(entries(which)) do if e.name:lower() == key then return true end end
    return false
  end
  function server.whitelist()
    local out = {}
    for _, e in ipairs(entries("whitelist")) do out[#out + 1] = e.name end
    return out
  end
  function server.bans() return entries("bans") end
  function server.ip_bans() return entries("ipbans") end
  function server.is_whitelisted(name) return listed("whitelist", name) end
  function server.is_banned(name) return listed("bans", name) end
  function server.is_ip_banned(ip) return listed("ipbans", ip) end
  function server.whitelist_add(name) server.run("whitelist add " .. tostring(name)) end
  function server.whitelist_remove(name) server.run("whitelist remove " .. tostring(name)) end
  function server.ban(name, reason) server.run("ban " .. tostring(name) .. (reason and (" " .. tostring(reason)) or "")) end
  function server.unban(name) server.run("pardon " .. tostring(name)) end
  function server.ban_ip(ip, reason) server.run("ban-ip " .. tostring(ip) .. (reason and (" " .. tostring(reason)) or "")) end
  function server.unban_ip(ip) server.run("pardon-ip " .. tostring(ip)) end

  -- other plugins: server.plugin(name) is its plugin.api table (nil if it isn't loaded, or was turned off)
  function server.plugin(name)
    local o = find_plugin(name)
    return o and not o.stopped and o.env.plugin.api or nil
  end
  function server.plugin_info(name)
    local o = find_plugin(name)
    return o and info_of(o) or nil
  end
  -- turns a plugin off (its on_disable runs, its commands and timers go), as PocketMine's disablePlugin
  function server.disable_plugin(name)
    local o = find_plugin(name)
    if not o or not o.enabled then return false end
    disable_plugin(o)
    return true
  end
  function server.plugins()
    local out = {}
    for _, o in ipairs(plugins) do out[#out + 1] = info_of(o) end
    return out
  end

  local function add_task(delay, every, fn)
    assert(type(fn) == "function", "function expected")
    local id = next_task
    next_task = id + 1
    tasks[id] = { p = p, at = H.now_ms() + delay * 1000, every = every and every * 1000, fn = fn }
    return id
  end
  function server.after(seconds, fn) return add_task(tonumber(seconds) or 0, nil, fn) end
  function server.every(seconds, fn)
    seconds = tonumber(seconds) or 0
    assert(seconds >= 0.05, "server.every: at least 0.05 seconds")
    return add_task(seconds, seconds, fn)
  end
  function server.cancel(id)
    if tasks[id] and tasks[id].p == p then tasks[id] = nil end
  end
  return server
end

---------------------------------------------------------------- finding and loading plugins
local function read_text(path)
  local f = io_open(path, "rb")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end
local NAME_OK = "^[%w _%.%-]+$"

-- what a plugin says about itself: plugin.yml, or "-- @name ..." lines at the top of a one-file plugin.
-- nil: not a Lua plugin (a PocketMine one)
local function describe(entry)
  local name, path = entry[1], entry[2]
  local d = { name = name, version = "1.0.0", description = "", authors = {}, depend = {}, softdepend = {},
              loadbefore = {}, commands = {}, permissions = {} }
  local info
  if path:sub(-1) == "/" then
    d.folder = path
    local yml = read_text(path .. "plugin.yml")
    if yml then
      local ok, t = pcall(F.yaml.decode, yml)
      if not ok or type(t) ~= "table" then
        if yml:match("main:%s*[\"']?[^\n]-%.lua") then error("its plugin.yml can't be read: " .. tostring(t), 0) end
        return nil
      end
      if not tostring(t.main or ""):lower():match("%.lua$") then return nil end   -- PocketMine's
      d.main = path .. tostring(t.main):gsub("^/+", "")
      info = t
    else
      d.main = path .. "main.lua"
      info = {}
    end
  else
    d.main = path
    info = {}
    for line in ((read_text(path) or "") .. "\n"):gmatch("([^\n]*)\n") do
      if not line:match("^%s*%-%-") and line:match("%S") then break end
      local k, v = line:match("^%s*%-%-+%s*@([%w%-]+)%s+(.-)%s*$")
      if k then
        k = k:lower()
        if k == "author" or k == "authors" or k == "depend" or k == "softdepend" or k == "loadbefore" then
          info[k] = info[k] or {}
          for _, s in ipairs(list_of(v)) do table.insert(info[k], s) end
        else
          info[k] = v
        end
      end
    end
  end
  if info.name ~= nil then d.name = tostring(info.name) end
  if info.version ~= nil then d.version = tostring(info.version) end
  if info.description ~= nil then d.description = tostring(info.description) end
  if info.website ~= nil then d.website = tostring(info.website) end
  for _, a in ipairs(list_of(info.author)) do d.authors[#d.authors + 1] = a end
  for _, a in ipairs(list_of(info.authors)) do d.authors[#d.authors + 1] = a end
  d.depend, d.softdepend, d.loadbefore = list_of(info.depend), list_of(info.softdepend), list_of(info.loadbefore)
  if type(info.commands) == "table" then d.commands = info.commands end
  if type(info.permissions) == "table" then d.permissions = info.permissions end
  return d
end

local function load_data(name)
  local text = H.file_read(name .. "/data.lua")
  if text then
    local chunk = load(text, "data", "t", {})
    if chunk then
      local ok, data = pcall(chunk)
      if ok and type(data) == "table" then return data end
    end
    H.log(("[%s] could not read saved data, starting fresh"):format(name))
  end
  return {}
end

save_data = function(p)
  local data = p.env and p.env.plugin and p.env.plugin.data
  if type(data) ~= "table" then return end
  local ok, text = pcall(serialize, data)
  if ok then H.file_write(p.name .. "/data.lua", "return " .. text .. "\n") else report(p, text) end
end

-- `plugin` in a plugin: what it is, its data folder (plugins/<name>/), config.yml, its API for other plugins
local function make_plugin(p, d)
  local pl = { name = d.name, version = d.version, description = d.description, authors = d.authors,
               website = d.website, data = load_data(d.name), api = {}, config = {} }
  local function rel(file)
    file = tostring(file):gsub("^/+", "")
    return d.name .. "/" .. file
  end
  function pl.read(file) return H.file_read(rel(file)) end
  function pl.write(file, text) return H.file_write(rel(file), tostring(text)) end
  function pl.append(file, text) return H.file_write(rel(file), tostring(text), true) end
  function pl.exists(file) return H.file_kind(rel(file)) end   -- "file", "folder" or nil
  function pl.list(folder) return H.file_list(folder and rel(folder) or d.name) end
  function pl.delete(file) return H.file_delete(rel(file)) end
  function pl.mkdir(folder) return H.file_mkdir(rel(folder)) end
  function pl.read_yaml(file)
    local t = pl.read(file)
    if not t then return nil end
    return F.yaml.decode(t)
  end
  function pl.write_yaml(file, v) return pl.write(file, F.yaml.encode(v)) end
  function pl.read_json(file)
    local t = pl.read(file)
    if not t then return nil end
    return F.json.decode(t)
  end
  function pl.write_json(file, v, pretty) return pl.write(file, F.json.encode(v, pretty ~= false)) end
  -- files shipped with the plugin: <plugin folder>/resources/<file> (or the folder itself)
  function pl.resource(file)
    if not d.folder then return nil end
    file = tostring(file):gsub("^/+", "")
    if file:find("..", 1, true) then return nil end
    return read_text(d.folder .. "resources/" .. file) or read_text(d.folder .. file)
  end
  function pl.save_resource(file, replace)
    local text = pl.resource(file)
    if not text or (not replace and pl.exists(file)) then return false end
    return pl.write(file, text) == true
  end
  function pl.reload_config()
    local ok, t = pcall(pl.read_yaml, "config.yml")
    if not ok then report(p, "config.yml: " .. tostring(t)) end
    pl.config = ok and type(t) == "table" and t or {}
    return pl.config
  end
  function pl.save_config() return pl.write_yaml("config.yml", pl.config or {}) end
  function pl.save_default_config()
    if not pl.exists("config.yml") then pl.save_resource("config.yml") end
    return pl.reload_config()
  end
  function pl.enabled() return p.enabled == true end
  function pl.disable() disable_plugin(p) end
  if pl.exists("config.yml") then pl.reload_config() end
  return pl
end

local function drop_commands(p)
  for k, c in pairs(commands) do if c.p == p then commands[k] = nil end end
end

local function load_plugin(d)
  local p = { name = d.name, path = d.main, desc = d }
  local env = setmetatable({}, { __index = SAFE })
  p.env = env
  env.server = make_api(p)
  env.print = env.server.log
  env.plugin = make_plugin(p, d)
  -- plugin.yml's permissions and commands come first: the code only gives commands their functions
  add_yml_permissions(d.permissions, p)
  for cname, cd in pairs(d.commands) do
    if type(cd) ~= "table" then cd = {} end
    local ok, err = pcall(add_command, p, cname, {
      description = cd.description, usage = cd.usage, aliases = cd.aliases,
      permission = cd.permission ~= nil and tostring(cd.permission) or "everyone",
      permission_message = cd["permission-message"] }, nil)
    if not ok then report(p, err) end
  end
  local code = read_text(d.main)
  if not code then
    report(p, "can't read " .. d.main)
    drop_commands(p)
    return nil
  end
  local chunk, err = load(code, "@plugins/" .. d.main:match("[^/]+/?[^/]*$"):gsub("^plugins/", ""), "t", env)
  if not chunk then
    report(p, err)
    drop_commands(p)
    return nil
  end
  plugins[#plugins + 1] = p
  if not call(p, chunk) then
    table.remove(plugins)
    drop_commands(p)
    return nil
  end
  return p
end

local function enable_plugin(p)
  if p.enabled then return end
  p.enabled = true
  local on_enable = rawget(p.env, "on_enable")
  if type(on_enable) == "function" and not call(p, on_enable) then
    disable_plugin(p)
    H.log(("[%s] stopped: on_enable failed"):format(p.name))
    return
  end
  H.log("Loaded plugin " .. p.name .. " v" .. p.desc.version)
  fire("plugin_enable", { info_of(p) }, 1)
end

disable_plugin = function(p)
  if not p.enabled then return end
  local on_disable = rawget(p.env, "on_disable")
  if type(on_disable) == "function" then call(p, on_disable) end
  p.enabled = false
  p.stopped = true
  drop_commands(p)
  for id, t in pairs(tasks) do if t.p == p then tasks[id] = nil end end
  save_data(p)
  fire("plugin_disable", { info_of(p) }, 1)
end

---------------------------------------------------------------- called by the server (C)
local D = {}

-- every plugin: read what each says about itself, load them in order (depend, softdepend, loadbefore), then enable them
function D.load_all(list)
  local found, names = {}, {}
  for _, entry in ipairs(list) do
    local ok, d = pcall(describe, entry)
    if not ok then
      H.log("Skipped plugin " .. entry[1] .. ": " .. tostring(d))
    elseif d then
      local key = d.name:lower()
      if not d.name:match(NAME_OK) then
        H.log(("Skipped plugin '%s': use only letters, digits, spaces, '.', '-' and '_' in names"):format(d.name))
      elseif found[key] then
        H.log("Skipped plugin " .. d.main .. " (a plugin named " .. d.name .. " is already loaded)")
      else
        found[key] = d
        names[#names + 1] = key
      end
    end
  end
  local soft = {}
  for _, k in ipairs(names) do
    soft[k] = soft[k] or {}
    for _, s in ipairs(found[k].softdepend) do table.insert(soft[k], s:lower()) end
    for _, o in ipairs(found[k].loadbefore) do
      soft[o:lower()] = soft[o:lower()] or {}
      table.insert(soft[o:lower()], k)
    end
  end
  local pending, done, loaded = {}, {}, {}
  for _, k in ipairs(names) do pending[k] = true end
  local function load_one(k)
    loaded[k] = load_plugin(found[k]) ~= nil
    pending[k], done[k] = nil, true
  end
  while next(pending) do
    local progress = false
    for _, k in ipairs(names) do
      if pending[k] then
        local d, missing, wait = found[k], {}, false
        for _, dep in ipairs(d.depend) do
          local dk = dep:lower()
          if not found[dk] or (done[dk] and not loaded[dk]) then missing[#missing + 1] = dep
          elseif pending[dk] and dk ~= k then wait = true end
        end
        for _, s in ipairs(soft[k]) do if pending[s] and s ~= k then wait = true end end
        if #missing > 0 then
          H.log(("Skipped plugin %s: it needs %s"):format(d.name, table.concat(missing, ", ")))
          pending[k], done[k] = nil, true
          progress = true
        elseif not wait then
          load_one(k)
          progress = true
        end
      end
    end
    if not progress then   -- waiting on each other: load them anyway
      for _, k in ipairs(names) do if pending[k] then load_one(k) end end
    end
  end
  for _, p in ipairs(plugins) do enable_plugin(p) end
  if #names == 0 then H.log("No Lua plugins (put .lua files in plugins/)") end
end

local function nums(text)
  local t = {}
  for w in (text or ""):gmatch("%S+") do t[#t + 1] = tonumber(w) or w end
  return t
end

-- what each event's handlers get (after the player)
local ARGS = {
  chat = function(t) return { t } end,
  command = function(t) return { t } end,
  ["break"] = function(t)
    local first, rest = (t or ""):match("^([^\n]*)\n?(.*)$")
    local n = nums(first)
    local b = { x = n[1], y = n[2], z = n[3], id = n[4], meta = n[5] }
    if rest ~= "?" then   -- what the game will drop: a list of items
      b.drops = {}
      for id, aux, count in rest:gmatch("(%-?%d+):(%-?%d+):(%d+)") do b.drops[#b.drops + 1] = item(tonumber(id), tonumber(count), tonumber(aux)) end
    end
    return { b }
  end,
  touch = function(t) local n = nums(t) return { { x = n[1], y = n[2], z = n[3], face = n[4] } } end,
  use = function(t) local n = nums(t) return { item(n[1], n[3], n[2]) } end,
  drop = function(t) local n = nums(t) return { item(n[1], n[3], n[2]) } end,
  held = function(t) local n = nums(t) return { item(n[1], 1, n[2]), n[3] } end,
  move = function(t)
    local n = nums(t)
    return { { x = n[1], y = n[2], z = n[3] }, { x = n[4], y = n[5], z = n[6], yaw = n[7], pitch = n[8] } }
  end,
  damage = function(t)
    local amount, cause, by = (t or ""):match("^(%S+) (%S+) ?(.*)$")
    return { tonumber(amount), tonumber(cause), by ~= "" and by and player(by) or nil }
  end,
  death = function(t)
    local cause, by = (t or ""):match("^(%S+) ?(.*)$")
    return { tonumber(cause), by ~= "" and by and player(by) or nil }
  end,
  respawn = function(t)
    local n = nums(t)
    local w = (t or ""):match("^%S+ %S+ %S+ (%S+)")
    return { n[1], n[2], n[3], w and world_of(w) or nil }
  end,
  sign = function(t)
    local l = {}
    for line in ((t or "") .. "\n"):gmatch("([^\n]*)\n") do l[#l + 1] = line end
    local n = nums(l[1])
    return { { x = n[1], y = n[2], z = n[3] }, { l[2] or "", l[3] or "", l[4] or "", l[5] or "" } }
  end,
}
-- events whose values keep their place even when one is nil (the attacker...)
local FIXED = { damage = 3, death = 2, held = 2, respawn = 4 }

-- a handler's returned value -> what the server takes as the change (nil: no change)
local CHANGE = {
  chat = function(r, name)
    if type(r) == "table" and r.line then return tostring(r.line) end
    if type(r) == "string" then return "<" .. player(name):display_name() .. "> " .. r end
  end,
  damage = function(r) if type(r) == "number" then return tostring(math.floor(r)) end end,
  death = function(r)
    if type(r) == "string" then r = { message = r } end
    if type(r) ~= "table" then return nil end
    local inv = r.keep_inventory and "2" or r.drop == false and "1" or "0"
    return inv .. (r.message and ("1" .. tostring(r.message)) or "0")
  end,
  sign = function(r)
    if type(r) ~= "table" then return nil end
    return table.concat({ tostring(r[1] or ""), tostring(r[2] or ""), tostring(r[3] or ""), tostring(r[4] or "") }, "\n")
  end,
  login = function(r) if type(r) == "string" then return r end end,
  -- { drops = { items } }: the block drops these instead (an empty list: nothing)
  ["break"] = function(r)
    if type(r) ~= "table" or type(r.drops) ~= "table" then return nil end
    local out = {}
    for _, it in ipairs(r.drops) do
      local id, count, aux = it.id or it[1], it.count or it[2] or 1, it.aux or it[3] or 0
      if type(id) == "string" then local a, b = H.ask("item", id) id, aux = tonumber(a), tonumber(b) end
      if tonumber(id) and tonumber(count) and tonumber(count) > 0 then
        out[#out + 1] = ("%d:%d:%d"):format(id, tonumber(aux) or 0, count)
      end
    end
    return "drops " .. table.concat(out, " ")
  end,
  -- { x, y, z [, world] } or { x = , y = , z = , world = }: respawn there instead
  respawn = function(r)
    if type(r) ~= "table" then return nil end
    local x, y, z, w = r.x or r[1], r.y or r[2], r.z or r[3], r.world or r[4]
    if not (tonumber(x) and tonumber(y) and tonumber(z)) then return nil end
    return ("%.3f %.3f %.3f%s"):format(x, y, z, w and (" " .. (type(w) == "table" and w.name or tostring(w))) or "")
  end,
}

-- items that place a block when used on one: the block (signs, doors, seeds, buckets...)
local PLACES = { [323] = 63, [324] = 64, [330] = 71, [355] = 26, [338] = 83, [354] = 92, [295] = 59, [391] = 141,
                 [392] = 142, [361] = 104, [362] = 105, [390] = 140, [458] = 244, [326] = 8, [327] = 10 }

-- tapping a block ("place" from the server: "x y z face clicked-id placed-x placed-y placed-z [1 = refused]"),
-- hitting one ("touch") or using an item in the air ("use"): first `interact`, then the event itself
local function interact_and(kind, name, text)
  local p, n = player(name), nums(text)
  local go = true
  if kind == "place" then
    local hand = p:hand()
    if handlers.interact then
      go = fire("interact", { p, { x = n[1], y = n[2], z = n[3], id = n[5], face = n[4] }, hand, "tap_block" }, 4, n[9] == 1)
      if not go then return false end
    end
    local placed = (hand.id > 0 and hand.id < 256) and hand.id or PLACES[hand.id]
    if placed and handlers.place then
      go = fire("place", { p, { x = n[6], y = n[7], z = n[8], id = placed, meta = hand.id < 256 and hand.aux or 0,
                                against = { x = n[1], y = n[2], z = n[3], id = n[5] }, face = n[4] } }, 2)
    end
    return go
  elseif kind == "touch" then
    if handlers.interact then
      local w = p:world()
      local id, meta = 0, 0
      if w then id, meta = w:block(n[1], n[2], n[3]) end
      go = fire("interact", { p, { x = n[1], y = n[2], z = n[3], id = id, meta = meta, face = n[4] }, p:hand(), "hit_block" }, 4)
      if not go then return false end
    end
    if handlers.touch then go = fire("touch", { p, { x = n[1], y = n[2], z = n[3], face = n[4] } }, 2) end
    return go
  else   -- use
    local it = item(n[1], n[3], n[2])
    if handlers.interact then
      go = fire("interact", { p, nil, it, "tap_air" }, 4)
      if not go then return false end
    end
    if handlers.use then go = fire("use", { p, it }, 2) end
    return go
  end
end

-- "interact <action> <entity id>": a player tapped (1) or hit (2) a creature or another player
local function entity_interact(name, text)
  local action, eid = (text or ""):match("^interact (%d+) (%-?%d+)")
  if not action or not handlers.entity_interact then return true end
  local p = player(name)
  local target
  for _, other in ipairs(H.players()) do
    if H.ask("eid", other) == eid then target = player(other) break end
  end
  if not target then
    local w = p:world()
    target = w and w:mob(eid)
  end
  if not target then return true end
  return (fire("entity_interact", { p, target, action == "2" and "attack" or "tap" }, 3))
end

-- false: a handler cancelled it; a string: the change; true: go on
function D.event(event, name, text)
  if event == "disable" then   -- the server is stopping or reloading
    fire("disable", {}, 0)
    for i = #plugins, 1, -1 do disable_plugin(plugins[i]) end
    return true
  end
  if event == "place" or event == "touch" or event == "use" then return interact_and(event, name, text) end
  if event == "packet" then return entity_interact(name, text) end
  if event == "blockupdate" then
    if not handlers.block_update then return true end
    local n = nums(text)
    return (fire("block_update", { { x = n[1], y = n[2], z = n[3], id = n[4], meta = n[5] } }, 1))
  end
  if not handlers[event] then
    if event == "chat" and name and display_names[name:lower()] then   -- a display name: their lines use it
      return "<" .. display_names[name:lower()] .. "> " .. tostring(text)
    end
    return true
  end
  local args, n
  if event == "tick" then
    args, n = {}, 0
  elseif event == "login" then
    args, n = { name, text }, 2   -- the name and address (they aren't in the game yet)
  else
    local extra = ARGS[event] and ARGS[event](text) or {}
    args = { name and player(name) or console }
    for i, v in ipairs(extra) do args[i + 1] = v end
    n = 1 + (FIXED[event] or #extra)
  end
  local go, result = fire(event, args, n)
  if not go then return false end
  local change = result ~= nil and CHANGE[event] and CHANGE[event](result, name)
  if change then return change end
  if event == "chat" and name and display_names[name:lower()] then
    return "<" .. display_names[name:lower()] .. "> " .. tostring(text)
  end
  return true
end

-- the server's own check: "op" or "everyone" (a permission name is checked when it runs)
function D.permission(name)
  local c = commands[name]
  if not c or not c.p.enabled then return nil end
  return c.permission == "op" and "op" or "everyone"
end

function D.command(sender, name, argline)
  local c = commands[name]
  if not c or not c.p.enabled then return false end
  local fn = c.fn
  if not fn then
    local on_command = rawget(c.p.env, "on_command")
    if type(on_command) ~= "function" then return false end
    fn = function(s, args, line) return on_command(s, c.name, args, name, line) end
  end
  local args = {}
  for word in argline:gmatch("%S+") do args[#args + 1] = word end
  local who = sender and player(sender) or console
  if c.permission ~= "op" and c.permission ~= "everyone" and not has_perm(sender, c.permission) then
    who:msg(c.permission_message or ("You don't have permission to use /" .. name))
    return true
  end
  local ok, r = call(c.p, fn, who, args, argline)
  if not ok and sender then
    H.msg(sender, "Something went wrong with /" .. name .. " (details are in the server window)")
  elseif ok and r == false then   -- as PocketMine: false means it was used wrong
    local usage = (c.usage or ("/" .. c.name)):gsub("<command>", name)
    who:msg("Usage: " .. (usage:match("^/") and usage or ("/" .. usage)))
  end
  return true
end

-- the commands this player may use (name nil: by op / not op only)
function D.help(is_op, name)
  local names = {}
  for n, c in pairs(commands) do
    local ok = c.permission == "op" and is_op or c.permission ~= "op"
    if ok and name and c.permission ~= "op" and c.permission ~= "everyone" then ok = has_perm(name, c.permission) end
    if n == c.name and c.p.enabled and ok then names[#names + 1] = n end
  end
  table.sort(names)
  local lines = {}
  for _, n in ipairs(names) do
    local c = commands[n]
    local text = c.description ~= "" and c.description or (c.usage and c.usage:gsub("^/?", "/") or "")
    lines[#lines + 1] = "/" .. n .. (text ~= "" and (" - " .. text) or "")
  end
  return table.concat(lines, "\n")
end

function D.tick()
  local now = H.now_ms()
  local due = {}
  for id, t in pairs(tasks) do
    if now >= t.at then due[#due + 1] = id end
  end
  table.sort(due)
  for _, id in ipairs(due) do
    local t = tasks[id]
    if t then
      if t.every then
        t.at = t.at + t.every
        if t.at < now then t.at = now + t.every end
      else
        tasks[id] = nil
      end
      call(t.p, t.fn)
    end
  end
  if handlers.tick then fire("tick", {}, 0) end
end

function D.save()
  for _, p in ipairs(plugins) do save_data(p) end
end

function D.list()
  local names = {}
  for _, p in ipairs(plugins) do if p.enabled then names[#names + 1] = p.name end end
  return table.concat(names, ", ")
end

return D
