# Builds api.json for the docs page from the PHP layer: every class plugins can use, with its public methods.
import os, re, json, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'php', 'src', 'pocketmine')
FIRED = set('''PlayerPreLoginEvent PlayerLoginEvent PlayerJoinEvent PlayerQuitEvent PlayerChatEvent PlayerCommandPreprocessEvent
PlayerInteractEvent PlayerMoveEvent PlayerDeathEvent PlayerRespawnEvent PlayerDropItemEvent PlayerItemHeldEvent PlayerGameModeChangeEvent
BlockBreakEvent BlockPlaceEvent BlockUpdateEvent SignChangeEvent EntityDamageEvent EntityDamageByEntityEvent EntityRegainHealthEvent
EntityLevelChangeEvent InventoryTransactionEvent LevelInitEvent LevelLoadEvent LevelUnloadEvent DataPacketReceiveEvent ServerCommandEvent
PluginEnableEvent PluginDisableEvent'''.split())
TRIVIAL = re.compile(r'^(return\s*(null|false|true|\[\]|array\(\)|0|\'\'|""|-1|\$this)?\s*;)?$')

def match(s, i, o, c):
    d = 0
    for j in range(i, len(s)):
        if s[j] == o: d += 1
        elif s[j] == c:
            d -= 1
            if d == 0: return j
    return len(s) - 1

def strip_comments(s):
    s = re.sub(r'/\*.*?\*/', '', s, flags=re.S)
    return re.sub(r'(?m)^\s*//.*$|(?<=[;{}])\s*//[^\n]*', '', s)

def methods(src):
    out = []
    for m in re.finditer(r'public\s+(static\s+)?function\s+&?(\w+)\s*\(', src):
        name = m.group(2)
        if name.startswith('nc') or name.startswith('__') and name != '__construct': continue
        p0 = m.end() - 1
        p1 = match(src, p0, '(', ')')
        params = ' '.join(src[p0 + 1:p1].split())
        params = re.sub(r'(?<![\w$])\??\\?[A-Za-z_][\w\\]*(\[\])?\s+(?=&?\$)', '', params)   # drop type hints
        rest = src[p1 + 1:p1 + 200]
        b = rest.find('{'); semi = rest.find(';')
        stub = False
        if b >= 0 and (semi < 0 or b < semi):
            bs = p1 + 1 + b
            body = src[bs + 1:match(src, bs, '{', '}')].strip()
            stub = bool(TRIVIAL.match(body))
        out.append({'n': name, 'a': params, 's': 1 if m.group(1) else 0, 'x': 1 if stub else 0})
    return out

classes = []
for dp, dn, fn in os.walk(ROOT):
    for f in sorted(fn):
        if not f.endswith('.php'): continue
        path = os.path.join(dp, f)
        rel = os.path.relpath(path, ROOT)
        folder = os.path.dirname(rel).replace(os.sep, '\\')
        src = strip_comments(open(path, encoding='utf-8', errors='replace').read())
        m = re.search(r'^\s*(abstract\s+|final\s+)?(class|interface|trait)\s+(\w+)(\s+extends\s+([\w\\]+))?(\s+implements\s+([\w\\, ]+))?', src, re.M)
        if not m: continue
        ns = 'pocketmine' + ('\\' + folder if folder else '')
        # individual block/item classes: listed by id table instead, unless they add methods
        ms = methods(src)
        kind = m.group(2) + (' (abstract)' if m.group(1) and 'abstract' in m.group(1) else '')
        c = {'ns': ns, 'c': m.group(3), 'k': kind, 'e': (m.group(5) or '').split('\\')[-1], 'm': ms}
        if m.group(3).endswith('Event') and folder.startswith('event'):
            c['f'] = 1 if m.group(3) in FIRED else 0
        classes.append(c)
classes.sort(key=lambda c: (c['ns'], c['c']))

def consts(rel, filt=None):
    out = []
    for n, v in re.findall(r'const\s+(\w+)\s*=\s*([0-9xXa-fA-F]+)\s*;', open(os.path.join(ROOT, rel)).read()):
        if filt and not filt(n): continue
        out.append([n, int(v, 0)])
    return out

blocks = consts('block/Block.php')
items = consts('item/Item.php')
effects = consts('entity/Effect.php')
info = consts('network/protocol/Info.php', lambda n: n.endswith('_PACKET'))
pk_by = {re.sub(r'_', '', n[:-7]).lower(): v for n, v in info}
packets = []
for f in sorted(os.listdir(os.path.join(ROOT, 'network/protocol'))):
    if not f.endswith('Packet.php') or f in ('DataPacket.php',): continue
    name = f[:-4]
    src = strip_comments(open(os.path.join(ROOT, 'network/protocol', f)).read())
    enc = re.search(r'function\s+encode\s*\(\s*\)\s*\{', src)
    works = False
    if enc:
        bs = enc.end() - 1
        body = src[bs + 1:match(src, bs, '{', '}')].strip()
        works = 'put' in body
    packets.append([name, pk_by.get(name[:-6].lower(), None), 1 if works else 0])
particles = sorted(f[:-4] for f in os.listdir(os.path.join(ROOT, 'level/particle')) if f.endswith('.php') and f != 'Particle.php')
sounds = sorted(f[:-4] for f in os.listdir(os.path.join(ROOT, 'level/sound')) if f.endswith('.php') and f != 'Sound.php')
data = {'classes': classes, 'blocks': blocks, 'items': items, 'effects': effects, 'packets': packets,
        'particles': particles, 'sounds': sounds}
json.dump(data, open(os.path.join(os.path.dirname(__file__), 'api.json'), 'w'), separators=(',', ':'))
print(len(classes), 'classes,', sum(len(c['m']) for c in classes), 'methods,', sum(c['x'] for cl in classes for c in cl['m']), 'stand-ins;',
      len(blocks), 'blocks', len(items), 'items', len(effects), 'effects', len(packets), 'packets', sum(p[2] for p in packets), 'encode;',
      len(particles), 'particles', len(sounds), 'sounds')
