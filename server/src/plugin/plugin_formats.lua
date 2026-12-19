-- Emberstone Server: text formats for Lua plugins (json, yaml, base64). Returns a table of them.
-- Embedded into the program at build time like plugin_bootstrap.lua.

local F = {}

---------------------------------------------------------------- base64
local B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
local B64_VALUE = {}
for i = 1, 64 do B64_VALUE[B64:byte(i)] = i - 1 end

F.base64 = {}
function F.base64.encode(s)
  s = tostring(s)
  local out = {}
  for i = 1, #s, 3 do
    local a, b, c = s:byte(i, i + 2)
    local n = (a << 16) | ((b or 0) << 8) | (c or 0)
    out[#out + 1] = B64:sub((n >> 18) + 1, (n >> 18) + 1) .. B64:sub(((n >> 12) & 63) + 1, ((n >> 12) & 63) + 1)
      .. (b and B64:sub(((n >> 6) & 63) + 1, ((n >> 6) & 63) + 1) or "=")
      .. (c and B64:sub((n & 63) + 1, (n & 63) + 1) or "=")
  end
  return table.concat(out)
end
function F.base64.decode(s)
  s = tostring(s):gsub("[^%w%+/]", "")
  local out, n, bits = {}, 0, 0
  for i = 1, #s do
    n = (n << 6) | B64_VALUE[s:byte(i)]
    bits = bits + 6
    if bits >= 8 then
      bits = bits - 8
      out[#out + 1] = string.char((n >> bits) & 255)
    end
  end
  return table.concat(out)
end

---------------------------------------------------------------- shared
-- a table that is a list: keys 1..n with nothing else (an empty table counts as a list unless marked as an object)
local OBJECT = setmetatable({}, { __mode = "k" })
local function is_list(t)
  if OBJECT[t] then return false end
  local n = 0
  for _ in pairs(t) do n = n + 1 end
  for i = 1, n do if t[i] == nil then return false end end
  return true
end
local function sorted_keys(t)
  local keys = {}
  for k in pairs(t) do keys[#keys + 1] = k end
  table.sort(keys, function(a, b)
    if type(a) == type(b) and (type(a) == "string" or type(a) == "number") then return a < b end
    return type(a) == "number"
  end)
  return keys
end
local function number_text(v)
  if math.type(v) == "integer" then return tostring(v) end
  if v ~= v or v == math.huge or v == -math.huge then return nil end
  if v == math.floor(v) and math.abs(v) < 1e15 then return ("%.1f"):format(v) end
  return ("%.14g"):format(v)
end

---------------------------------------------------------------- json
F.json = {}
-- marks an empty table to be written as {} instead of []
function F.json.object(t) t = t or {} OBJECT[t] = true return t end
F.json.null = setmetatable({}, { __tostring = function() return "null" end })

local ESC = { ['"'] = '\\"', ['\\'] = '\\\\', ['\b'] = '\\b', ['\f'] = '\\f', ['\n'] = '\\n', ['\r'] = '\\r', ['\t'] = '\\t' }
local function json_string(s)
  return '"' .. s:gsub('[%c"\\]', function(c) return ESC[c] or ("\\u%04x"):format(c:byte()) end) .. '"'
end

local function json_encode(v, pretty, indent, seen)
  local t = type(v)
  if v == nil or v == F.json.null then return "null" end
  if t == "boolean" then return tostring(v) end
  if t == "number" then return number_text(v) or "null" end
  if t == "string" then return json_string(v) end
  if t ~= "table" then error("json: can't write a " .. t, 0) end
  if seen[v] then error("json: a table that contains itself", 0) end
  seen[v] = true
  local inner = pretty and (indent .. "  ") or ""
  local nl = pretty and "\n" or ""
  local parts = {}
  local out
  if is_list(v) then
    for i = 1, #v do parts[i] = inner .. json_encode(v[i], pretty, inner, seen) end
    out = #parts == 0 and "[]" or ("[" .. nl .. table.concat(parts, "," .. nl) .. nl .. (pretty and indent or "") .. "]")
  else
    for _, k in ipairs(sorted_keys(v)) do
      parts[#parts + 1] = inner .. json_string(tostring(k)) .. (pretty and ": " or ":") .. json_encode(v[k], pretty, inner, seen)
    end
    out = #parts == 0 and "{}" or ("{" .. nl .. table.concat(parts, "," .. nl) .. nl .. (pretty and indent or "") .. "}")
  end
  seen[v] = nil
  return out
end
function F.json.encode(v, pretty) return json_encode(v, pretty, "", {}) end

function F.json.decode(s)
  s = tostring(s)
  local pos = 1
  local function fail(what) error(("json: %s at character %d"):format(what, pos), 0) end
  local function space() pos = s:find("[^ \t\r\n]", pos) or #s + 1 end
  local value
  local function str()
    local out = {}
    pos = pos + 1
    while true do
      local c = s:sub(pos, pos)
      if c == "" then fail("unfinished text") end
      if c == '"' then pos = pos + 1 break end
      if c == "\\" then
        local e = s:sub(pos + 1, pos + 1)
        local map = { b = "\b", f = "\f", n = "\n", r = "\r", t = "\t", ['"'] = '"', ["\\"] = "\\", ["/"] = "/" }
        if map[e] then out[#out + 1] = map[e] pos = pos + 2
        elseif e == "u" then
          local code = tonumber(s:sub(pos + 2, pos + 5), 16)
          if not code then fail("bad \\u") end
          pos = pos + 6
          if code >= 0xD800 and code <= 0xDBFF and s:sub(pos, pos + 1) == "\\u" then   -- a pair (emoji and such)
            local lo = tonumber(s:sub(pos + 2, pos + 5), 16)
            if lo and lo >= 0xDC00 and lo <= 0xDFFF then
              code = 0x10000 + ((code - 0xD800) << 10) + (lo - 0xDC00)
              pos = pos + 6
            end
          end
          out[#out + 1] = utf8.char(code)
        else fail("bad escape") end
      else
        local stop = s:find('["\\]', pos) or #s + 1
        out[#out + 1] = s:sub(pos, stop - 1)
        pos = stop
      end
    end
    return table.concat(out)
  end
  function value()
    space()
    local c = s:sub(pos, pos)
    if c == "{" then
      local t = F.json.object({})
      pos = pos + 1
      space()
      if s:sub(pos, pos) == "}" then pos = pos + 1 return t end
      while true do
        space()
        if s:sub(pos, pos) ~= '"' then fail("expected a name") end
        local k = str()
        space()
        if s:sub(pos, pos) ~= ":" then fail("expected ':'") end
        pos = pos + 1
        t[k] = value()
        space()
        c = s:sub(pos, pos)
        pos = pos + 1
        if c == "}" then return t end
        if c ~= "," then fail("expected ',' or '}'") end
      end
    elseif c == "[" then
      local t = {}
      pos = pos + 1
      space()
      if s:sub(pos, pos) == "]" then pos = pos + 1 return t end
      while true do
        local v = value()
        t[#t + 1] = v == nil and F.json.null or v
        space()
        c = s:sub(pos, pos)
        pos = pos + 1
        if c == "]" then return t end
        if c ~= "," then fail("expected ',' or ']'") end
      end
    elseif c == '"' then return str()
    elseif s:sub(pos, pos + 3) == "true" then pos = pos + 4 return true
    elseif s:sub(pos, pos + 4) == "false" then pos = pos + 5 return false
    elseif s:sub(pos, pos + 3) == "null" then pos = pos + 4 return nil
    else
      local num = s:match("^-?%d+%.?%d*[eE]?[-+]?%d*", pos)
      if not num or num == "" or num == "-" then fail("unexpected '" .. c .. "'") end
      pos = pos + #num
      return math.tointeger(tonumber(num)) or tonumber(num)
    end
  end
  local v = value()
  space()
  if pos <= #s then fail("extra text") end
  return v
end

---------------------------------------------------------------- yaml (the parts plugin.yml and config files use)
F.yaml = {}

local function yaml_scalar(text)
  local t = text:match("^%s*(.-)%s*$")
  if t == "" or t == "~" or t == "null" or t == "Null" or t == "NULL" then return nil end
  local q = t:sub(1, 1)
  if q == '"' and t:sub(-1) == '"' and #t >= 2 then
    local inner = t:sub(2, -2)
    return (inner:gsub("\\(u?)(%x?%x?%x?%x?)(.?)", function(u, hex, rest)
      if u == "u" and #hex == 4 then return utf8.char(tonumber(hex, 16)) .. rest end
      return nil
    end):gsub("\\(.)", { n = "\n", t = "\t", r = "\r", ['"'] = '"', ["\\"] = "\\", ["/"] = "/", ["0"] = "\0" }))
  end
  if q == "'" and t:sub(-1) == "'" and #t >= 2 then return (t:sub(2, -2):gsub("''", "'")) end
  if (q == '"' or q == "'") and t:sub(-1) ~= q then t = t:sub(2) end   -- a quote never closed: the text after it
  local lower = t:lower()
  if lower == "true" or lower == "yes" or lower == "on" then return true end
  if lower == "false" or lower == "no" or lower == "off" then return false end
  if t:match("^[-+]?%d+$") then return math.tointeger(tonumber(t)) or tonumber(t) end
  if t:match("^0x%x+$") then return tonumber(t:sub(3), 16) end
  if t:match("^[-+]?%d*%.%d+$") or t:match("^[-+]?%d+%.?%d*[eE][-+]?%d+$") or t:match("^[-+]?%d+%.$") then return tonumber(t) end
  return t
end

-- text up to a '#' that starts a comment (not inside quotes)
local function strip_comment(line)
  local q
  for i = 1, #line do
    local c = line:sub(i, i)
    if q then
      if c == q then q = nil end
    elseif c == '"' or c == "'" then
      if i == 1 or line:sub(i - 1, i - 1):match("[%s:%[{,%-]") then q = c end
    elseif c == "#" and (i == 1 or line:sub(i - 1, i - 1):match("%s")) then
      return line:sub(1, i - 1)
    end
  end
  return line
end

-- [a, b] and {a: b} on one line
local function flow(text)
  local pos = 1
  local item
  local function space() pos = text:find("[^%s]", pos) or #text + 1 end
  local function plain(stops)
    local start = pos
    local c = text:sub(pos, pos)
    if c == '"' or c == "'" then
      local i = pos + 1
      while i <= #text do
        local d = text:sub(i, i)
        if d == "\\" and c == '"' then i = i + 2
        elseif d == c then
          if c == "'" and text:sub(i + 1, i + 1) == "'" then i = i + 2 else break end
        else i = i + 1 end
      end
      pos = i + 1
      return yaml_scalar(text:sub(start, i))
    end
    while pos <= #text and not stops:find(text:sub(pos, pos), 1, true) do pos = pos + 1 end
    return yaml_scalar(text:sub(start, pos - 1))
  end
  function item(stops)
    space()
    local c = text:sub(pos, pos)
    if c == "[" then
      local t = {}
      pos = pos + 1
      space()
      if text:sub(pos, pos) == "]" then pos = pos + 1 return t end
      while pos <= #text do
        t[#t + 1] = item(",]")
        space()
        local d = text:sub(pos, pos)
        pos = pos + 1
        if d == "]" then break end
      end
      return t
    elseif c == "{" then
      local t = F.json.object({})
      pos = pos + 1
      space()
      if text:sub(pos, pos) == "}" then pos = pos + 1 return t end
      while pos <= #text do
        space()
        local k = plain(":,}")
        space()
        local v
        if text:sub(pos, pos) == ":" then pos = pos + 1 v = item(",}") end
        if k ~= nil then t[tostring(k)] = v end
        space()
        local d = text:sub(pos, pos)
        pos = pos + 1
        if d == "}" then break end
      end
      return t
    end
    return plain(stops)
  end
  return item("")
end

local function value_of(text)
  local t = text:match("^%s*(.-)%s*$")
  local c = t:sub(1, 1)
  if c == "[" or c == "{" then return flow(t) end
  return yaml_scalar(t)
end

-- "key: value" -> key, value text (nil if the line isn't one)
local function split_key(text)
  local c = text:sub(1, 1)
  if c == '"' or c == "'" then
    local close = text:find(c, 2, true)
    while close and c == "'" and text:sub(close + 1, close + 1) == "'" do close = text:find(c, close + 2, true) end
    if close and text:sub(close + 1, close + 1) == ":" and (close + 1 == #text or text:sub(close + 2, close + 2):match("%s")) then
      return yaml_scalar(text:sub(1, close)), text:sub(close + 2)
    end
    return nil
  end
  local k, rest = text:match("^([^:]-)%s*:%s+(.*)$")
  if not k then k = text:match("^([^:]-)%s*:$") rest = "" end
  if not k or k == "" or k:find("^[%[{]") then return nil end
  return k, rest
end

function F.yaml.decode(s)
  local lines = {}
  for raw in (tostring(s):gsub("\r\n?", "\n") .. "\n"):gmatch("([^\n]*)\n") do
    if raw:match("^%-%-%-") or raw:match("^%.%.%.") then raw = "" end
    lines[#lines + 1] = raw
  end
  local i = 1
  local block

  local function next_line()   -- the next line with content: its indent and text
    while i <= #lines do
      local text = strip_comment(lines[i]):gsub("%s+$", "")
      if text:match("%S") then
        local ind = #text:match("^ *")
        return ind, text:sub(ind + 1)
      end
      i = i + 1
    end
    return nil
  end

  -- | and > : the lines indented more than `parent`
  local function literal(parent, fold)
    local out, ind = {}, nil
    while i <= #lines do
      local raw = lines[i]
      if raw:match("^%s*$") then out[#out + 1] = "" i = i + 1
      else
        local n = #raw:match("^ *")
        if n <= parent then break end
        ind = ind or n
        out[#out + 1] = raw:sub(ind + 1)
        i = i + 1
      end
    end
    while out[#out] == "" do out[#out] = nil end
    return table.concat(out, fold and " " or "\n") .. "\n"
  end

  -- the value after "key:" or "- ": on the line itself, or the block below it
  -- [ or { left open: the next lines are part of it
  local function whole_flow(rest)
    local depth = 0
    local function count(t)
      for c in t:gsub('"[^"]*"', ""):gsub("'[^']*'", ""):gmatch("[%[%]{}]") do
        depth = depth + ((c == "[" or c == "{") and 1 or -1)
      end
    end
    count(rest)
    while depth > 0 and i <= #lines do
      local more = strip_comment(lines[i]):match("^%s*(.-)%s*$")
      i = i + 1
      rest = rest .. " " .. more
      count(more)
    end
    return rest
  end

  local function after(rest, ind, in_list)
    rest = rest:match("^%s*(.-)%s*$")
    if rest:match("^[%[{]") then rest = whole_flow(rest) end
    if rest == "|" or rest == "|-" or rest == ">" or rest == ">-" then
      local v = literal(ind, rest:sub(1, 1) == ">")
      return rest:sub(-1) == "-" and v:gsub("\n$", "") or v
    end
    if rest ~= "" then return value_of(rest) end
    local n = next_line()
    if n and (n > ind or (not in_list and n == ind and lines[i]:match("^%s*%-"))) then return block(n) end
    return nil
  end

  function block(ind)
    local n, text = next_line()
    if not n then return nil end
    if text:match("^%-$") or text:match("^%- ") then
      local list = {}
      while true do
        n, text = next_line()
        if not n or n ~= ind or not (text:match("^%-$") or text:match("^%- ")) then break end
        local rest = text:sub(2):match("^%s*(.*)$")
        local col = ind + 1 + #text:sub(2):match("^%s*")
        if split_key(rest) ~= nil or rest:match("^%-$") or rest:match("^%- ") then
          -- "- key: value" starts a map (and "- - x" a list) indented at the dash's content
          lines[i] = (" "):rep(col) .. rest
          list[#list + 1] = block(col)
        else
          i = i + 1
          local v = after(rest, ind, true)
          list[#list + 1] = v == nil and F.json.null or v
        end
      end
      return list
    end
    local map = F.json.object({})
    while true do
      n, text = next_line()
      if not n or n ~= ind then break end
      local k, rest = split_key(text)
      if k == nil then error(("yaml: can't read line %d: %s"):format(i, text), 0) end
      i = i + 1
      map[type(k) == "string" and k or tostring(k)] = after(rest, ind)
    end
    return map
  end

  local n = next_line()
  if not n then return {} end
  local _, text = next_line()
  if not split_key(text) and not text:match("^%-") then return value_of(text) end
  return block(n)
end

local function yaml_key(k)
  k = tostring(k)
  if k:match("^[%w_%-%.][%w_%-%. ]*$") and not k:match(" $") and yaml_scalar(k) == k then return k end
  return json_string(k)
end
local function yaml_text(s)
  if s == "" then return "''" end
  if yaml_scalar(s) == s and not s:match("^[%s%-%?:,%[%]{}#&%*!|>'\"%%@`]") and not s:find(": ", 1, true)
     and not s:find(" #", 1, true) and not s:match("%s$") and not s:match("[%c]") then
    return s
  end
  return json_string(s)
end
local function yaml_encode(v, ind, seen)
  local pad = (" "):rep(ind)
  local out = {}
  if seen[v] then error("yaml: a table that contains itself", 0) end
  seen[v] = true
  if is_list(v) then
    for _, x in ipairs(v) do
      if type(x) == "table" and next(x) ~= nil then
        local inner = yaml_encode(x, ind + 2, seen)
        out[#out + 1] = pad .. "-" .. inner:sub(ind + 2)
      else
        out[#out + 1] = pad .. "- " .. F.yaml.scalar(x)
      end
    end
  else
    for _, k in ipairs(sorted_keys(v)) do
      local x = v[k]
      if type(x) == "table" and next(x) ~= nil then
        out[#out + 1] = pad .. yaml_key(k) .. ":\n" .. yaml_encode(x, ind + 2, seen)
      else
        out[#out + 1] = pad .. yaml_key(k) .. ": " .. F.yaml.scalar(x)
      end
    end
  end
  seen[v] = nil
  return table.concat(out, "\n")
end
function F.yaml.scalar(x)
  local t = type(x)
  if x == nil or x == F.json.null then return "~" end
  if t == "boolean" then return tostring(x) end
  if t == "number" then return number_text(x) or "~" end
  if t == "table" then return is_list(x) and "[]" or "{}" end
  return yaml_text(tostring(x))
end
function F.yaml.encode(v)
  if type(v) ~= "table" then return F.yaml.scalar(v) .. "\n" end
  if next(v) == nil then return (is_list(v) and "[]" or "{}") .. "\n" end
  return yaml_encode(v, 0, {}) .. "\n"
end

F.is_list = is_list
return F
