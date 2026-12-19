<?php
namespace pocketmine;

use emberstone\Bridge;
use pocketmine\command\CommandSender;
use pocketmine\entity\Human;
use pocketmine\inventory\PlayerInventory;
use pocketmine\level\Location;
use pocketmine\level\Position;
use pocketmine\math\Vector3;
use pocketmine\permission\Permission;
use pocketmine\utils\TextFormat;

/*
 * A player in the game. x, y, z are read from the game when asked
 * (they are not stored here), so they are always current.
 */
class Player extends Human implements CommandSender, IPlayer {
    const SURVIVAL = 0;
    const CREATIVE = 1;
    const ADVENTURE = 2;
    const SPECTATOR = 3;
    const VIEW = Player::SPECTATOR;

    private string $username;
    private string $displayName;
    private string $nameTag;
    private PlayerInventory $inventory;
    private bool $online = true;
    public $spawned = true;
    public $loggedIn = true;
    private array $permissions = [];

    public function __construct(string $name) {
        $this->username = $name;
        $this->displayName = $name;
        $this->nameTag = $name;
        $this->id = \pocketmine\entity\Entity::$entityCount++;
        $this->inventory = new PlayerInventory($this);
        unset($this->level);   /* read live: the world they are in (see __get) */
        unset($this->x, $this->y, $this->z);   /* read live through __get */
    }

    public function __get($name) {
        if ($name === 'x' || $name === 'y' || $name === 'z') {
            $p = $this->pos();
            return $p[$name === 'x' ? 0 : ($name === 'y' ? 1 : 2)];
        }
        if ($name === 'level') return $this->getLevel();
        return null;
    }

    public function __set($name, $value) {
        if ($name === 'x' || $name === 'y' || $name === 'z' || $name === 'level') return;   /* move them with teleport() */
        $this->$name = $value;
    }

    public function __isset($name) { return in_array($name, ['x', 'y', 'z', 'level'], true); }

    /* x, y, z (feet), yaw, pitch */
    private function pos(): array {
        $r = Bridge::ask('pos', $this->username);
        return count($r) >= 3 ? [(float) $r[0], (float) $r[1], (float) $r[2], (float) ($r[3] ?? 0), (float) ($r[4] ?? 0)] : [0.0, 0.0, 0.0, 0.0, 0.0];
    }

    /* ---- game messages (PocketMine's network packets) ---- */
    public function dataPacket(\pocketmine\network\protocol\DataPacket $packet, $needACK = false) {
        if (!$this->online) return false;
        if (!$packet->isEncoded) {
            $packet->encode();
            $packet->isEncoded = true;
        }
        if ($packet->ncUnsupported) {
            Bridge::unsupported('Sending ' . $packet->getName());
            return false;
        }
        Bridge::act('packet', $this->username, base64_encode($packet->buffer));
        return true;
    }
    public function directDataPacket(\pocketmine\network\protocol\DataPacket $packet, $needACK = false) { return $this->dataPacket($packet, $needACK); }

    /* the skin their game sent: 64x32 or 64x64 RGBA bytes */
    public function getSkinData() { return base64_decode(Bridge::ask('skin', $this->username)[1] ?? ''); }
    public function isSkinSlim() { return (Bridge::ask('skin', $this->username)[0] ?? '0') === '1'; }
    /** 64x32 or 64x64 RGBA bytes; everyone else in the world sees the new skin at once */
    public function setSkin($str, $isSlim = false) {
        $str = (string) $str;
        if (strlen($str) !== 8192 && strlen($str) !== 16384) return false;
        Bridge::act('skin', $this->username, $isSlim ? 1 : 0, base64_encode($str));
        return true;
    }

    /* ---- who they are ---- */
    public function getName() { return $this->username; }
    public function getLowerCaseName() { return strtolower($this->username); }
    public function getDisplayName() { return $this->displayName; }
    public function setDisplayName($name) { $this->displayName = (string) $name; }
    public function getNameTag() { return $this->nameTag; }
    public function setNameTag($name) { $this->nameTag = (string) $name; if ($this->online) Bridge::act('nametag', $this->username, $this->nameTag); }
    public function getClientId() { return crc32($this->username); }
    private $ncUuid = null;
    /** a UUID (pocketmine\utils\UUID), the same for a name every time */
    public function getUniqueId() { return $this->ncUuid ??= \pocketmine\utils\UUID::fromData(strtolower($this->username)); }
    public function getRawUniqueId() { return $this->getUniqueId()->toBinary(); }
    private string $ncAddress = '';
    /** login: the game has no player yet, so remember their address; not spawned until they join */
    public function ncLoggingIn(string $ip) { $this->ncAddress = $ip; $this->spawned = false; $this->loggedIn = false; }
    public function ncJoined() { $this->spawned = true; $this->loggedIn = true; }
    public function getAddress() {
        $ip = Bridge::ask('ip', $this->username)[0] ?? '';
        return $ip !== '' ? $ip : $this->ncAddress;
    }
    public function getPort() { return 19132; }
    public function getPlayer() { return $this; }
    public function getServer() { return Server::getInstance(); }
    public function isOnline() { return $this->online && (Bridge::ask('online', $this->username)[0] ?? '0') === '1'; }
    public function isConnected() { return $this->isOnline(); }
    public function isAlive() { return $this->getHealth() > 0; }
    public function ncGone() { $this->online = false; }

    /* the game's own entity id for them (what other players' games use) */
    private $realId = null;
    public function getId() {
        if ($this->realId === null && $this->online) {
            $r = (int) (Bridge::ask('eid', $this->username)[0] ?? 0);
            if ($r !== 0) $this->realId = $r;
        }
        return $this->realId ?? $this->id;
    }

    public function getFirstPlayed() { return null; }
    public function getLastPlayed() { return null; }
    public function hasPlayedBefore() { return true; }
    public function isBanned() { return Server::getInstance()->getNameBans()->isBanned($this->username); }
    public function setBanned($banned) { if ($banned) Bridge::act('run', '', 'ban ' . $this->username); else Bridge::act('run', '', 'pardon ' . $this->username); }
    public function isWhitelisted() { return Server::getInstance()->isWhitelisted($this->username); }
    public function setWhitelisted($value) { Bridge::act('run', '', 'whitelist ' . ($value ? 'add ' : 'remove ') . $this->username); }

    /* ---- ops (ops.txt, like PocketMine) and permissions ---- */
    public function isOp() { return (int) (Bridge::ask('op', $this->username)[0] ?? 0) > 0; }
    public function setOp($value) { Bridge::act('run', '', ($value ? 'op ' : 'deop ') . $this->username); }
    /** @var \pocketmine\permission\PermissionAttachment[] what plugins gave this player, oldest first */
    private array $attachments = [];
    /** @var array<string,bool> what they were given, with everything under each name: [node => yes/no] */
    private array $effective = [];
    private ?string $sentPermissions = null;

    private function ncPermissionValue(string $node) {
        return $this->effective[$node] ?? null;
    }
    public function isPermissionSet($name) {
        return $this->ncPermissionValue($name instanceof Permission ? $name->getName() : (string) $name) !== null;
    }

    public function hasPermission($name) {
        $node = $name instanceof Permission ? $name->getName() : (string) $name;
        $v = $this->ncPermissionValue($node);
        if ($v !== null) return $v;
        return Server::getInstance()->getPluginManager()->allows($node, $this->isOp());
    }

    public function addAttachment($plugin, $name = null, $value = null) {
        $a = new \pocketmine\permission\PermissionAttachment($plugin, $this);
        if ($name !== null) $a->setPermission($name, $value);
        $this->attachments[] = $a;
        $this->recalculatePermissions();
        return $a;
    }
    public function removeAttachment($attachment) {
        foreach ($this->attachments as $i => $a) {
            if ($a !== $attachment) continue;
            array_splice($this->attachments, $i, 1);
            $cb = $a->getRemovalCallback();
            if ($cb !== null && method_exists($cb, 'attachmentRemoved')) $cb->attachmentRemoved($a);
            $this->recalculatePermissions();
            return;
        }
    }
    public function ncSetPermission($name, $value) { $this->permissions[$name] = (bool) $value; $this->recalculatePermissions(); }
    public function ncUnsetPermission($name) { unset($this->permissions[$name]); $this->recalculatePermissions(); }

    /* As PocketMine: each name a plugin set counts for everything under it too (a child listed as false
       gets the opposite). Later attachments win. Then the server hears the result for its own names. */
    public function recalculatePermissions() {
        $pm = Server::getInstance()->getPluginManager();
        $eff = [];
        $under = function (array $children, bool $value, int $depth) use (&$under, &$eff, $pm) {
            if ($depth > 16) return;
            foreach ($children as $child => $on) {
                $v = $on ? $value : !$value;
                $eff[$child] = $v;
                $perm = $pm->getPermission($child);
                if ($perm !== null) $under($perm->getChildren(), $v, $depth + 1);
            }
        };
        $sets = [$this->permissions];
        foreach ($this->attachments as $a) $sets[] = $a->getPermissions();
        foreach ($sets as $set) foreach ($set as $node => $value) {
            $eff[$node] = (bool) $value;
            $perm = $pm->getPermission($node);
            if ($perm !== null) $under($perm->getChildren(), (bool) $value, 1);
        }
        $this->effective = $eff;
        $this->ncSendPermissions();
    }

    /** tell the server what was set for its own names (emberstone.command.kick=1 ...) */
    public function ncSendPermissions(bool $force = false) {
        $list = [];
        foreach ($this->effective as $node => $v) if (\emberstone\Permissions::isServer($node)) $list[] = $node . '=' . ($v ? 1 : 0);
        sort($list);
        $text = implode(' ', $list);
        if (!$force && $text === ($this->sentPermissions ?? '')) return;
        $this->sentPermissions = $text;
        Bridge::act('perms', $this->username, $text);
    }

    public function getEffectivePermissions() {
        $out = [];
        $last = $this->attachments ? end($this->attachments) : null;
        foreach ($this->effective as $k => $v) $out[$k] = new \pocketmine\permission\PermissionAttachmentInfo($this, $k, $last, $v);
        return $out;
    }

    /* ---- talking ---- */
    public function sendMessage($message) {
        if (is_object($message) && method_exists($message, 'getText')) $message = $message->getText();
        foreach (explode("\n", (string) $message) as $line) Bridge::act('msg', $this->username, $line);
    }
    /* the line above the hotbar that fades (tip: the one in the middle of the screen) */
    public function sendTip($message) {
        $pk = new \pocketmine\network\protocol\TextPacket;
        $pk->type = \pocketmine\network\protocol\TextPacket::TYPE_TIP;
        $pk->message = (string) $message;
        $this->dataPacket($pk);
    }
    public function sendPopup($message, $subtitle = "") {
        $pk = new \pocketmine\network\protocol\TextPacket;
        $pk->type = \pocketmine\network\protocol\TextPacket::TYPE_POPUP;
        $pk->message = (string) $message . ((string) $subtitle !== "" ? "\n" . $subtitle : "");
        $this->dataPacket($pk);
    }
    /* a message the player's game translates into their language ("%multiplayer.player.joined" ...) */
    public function sendTranslation($message, array $parameters = []) {
        $pk = new \pocketmine\network\protocol\TextPacket;
        $pk->type = \pocketmine\network\protocol\TextPacket::TYPE_TRANSLATION;
        $pk->message = (string) $message;
        $pk->parameters = array_map('strval', $parameters);
        $this->dataPacket($pk);
    }
    public function chat($message) {
        Server::getInstance()->broadcastMessage("<" . $this->displayName . "> " . $message);
        return true;
    }

    public function kick($reason = "", $isAdmin = true) {
        Bridge::act('kick', $this->username, $reason === "" ? "Kicked" : TextFormat::clean($reason));
        return true;
    }
    public function close($message = "", $reason = "generic reason", $notify = true) { $this->kick($reason); }

    /* ---- where they are ---- */
    public function getX() { return $this->pos()[0]; }
    public function getY() { return $this->pos()[1]; }
    public function getZ() { return $this->pos()[2]; }
    public function getPosition() { $p = $this->pos(); return new Position($p[0], $p[1], $p[2], $this->getLevel()); }
    public function getLocation() { $p = $this->pos(); return new Location($p[0], $p[1], $p[2], $p[3], $p[4], $this->getLevel()); }
    /* the world they are in */
    public function getLevel() {
        $s = Server::getInstance();
        $f = $this->online ? (Bridge::ask('world', $this->username)[0] ?? '') : '';
        return $f === '' ? $s->getDefaultLevel() : $s->ncLevel($f);
    }
    public function getYaw() { return $this->pos()[3]; }
    public function getPitch() { return $this->pos()[4]; }
    /* which way they face: 0 = +x (south), 1 = +z (west), 2 = -x (north), 3 = -z (east), as PocketMine counts */
    public function getDirection() {
        $r = fmod($this->getYaw() - 90, 360);
        if ($r < 0) $r += 360.0;
        if ($r < 45 || $r >= 315) return 2;
        if ($r < 135) return 3;
        if ($r < 225) return 0;
        return 1;
    }

    /* ---- the game's entity data (byte values and flags; the game sends changes to everyone who sees them) ---- */
    public function getDataProperty($id) {
        $v = (int) (Bridge::ask('databyte', $this->username, (int) $id)[0] ?? -1);
        return $v < 0 ? null : $v;
    }
    public function setDataProperty($id, $type, $value) {
        if ((int) $id === \pocketmine\entity\Entity::DATA_NAMETAG) { $this->setNameTag((string) $value); return true; }
        if ((int) $type !== \pocketmine\entity\Entity::DATA_TYPE_BYTE) { Bridge::unsupported('Player::setDataProperty() for that type'); return false; }
        Bridge::act('databyte', $this->username, (int) $id, ((int) $value) & 0xff);
        return true;
    }
    public function getDataFlag($propertyId, $id) { return (((int) $this->getDataProperty($propertyId)) & (1 << (int) $id)) !== 0; }
    public function setDataFlag($propertyId, $id, $value = true, $type = \pocketmine\entity\Entity::DATA_TYPE_BYTE) {
        $now = (int) $this->getDataProperty($propertyId);
        $new = $value ? ($now | (1 << (int) $id)) : ($now & ~(1 << (int) $id));
        if ($new !== $now) $this->setDataProperty($propertyId, $type, $new);
    }

    /* ---- what they look at ---- */
    public function getEyeHeight() { return 1.62; }
    /** unit vector of where they look (PocketMine's yaw and pitch) */
    public function getDirectionVector() {
        $y = -sin(deg2rad($this->getPitch()));
        $xz = cos(deg2rad($this->getPitch()));
        return new Vector3(-$xz * sin(deg2rad($this->getYaw())), $y, $xz * cos(deg2rad($this->getYaw())));
    }
    /**
     * the blocks along their view from their eyes, up to the first one that isn't air (or isn't in $transparent,
     * ids => anything); with $maxLength, only that many of the last ones
     */
    public function getLineOfSight($maxDistance, $maxLength = 0, array $transparent = []) {
        $maxDistance = min(120, max(1, (int) $maxDistance));
        /* ids as keys (PocketMine) or as a plain list of ids, as plugins also pass them (EssentialsPE) */
        if ($transparent && array_is_list($transparent)) $transparent = array_fill_keys(array_map('intval', $transparent), true);
        $p = $this->pos();
        $level = $this->getLevel();
        $d = $this->getDirectionVector();
        $o = [$p[0], $p[1] + $this->getEyeHeight(), $p[2]];
        $dir = [$d->x, $d->y, $d->z];
        $cell = array_map(fn($v) => (int) floor($v), $o);
        $step = []; $next = []; $delta = [];
        for ($i = 0; $i < 3; $i++) {   /* walk the grid cell by cell along the ray */
            $step[$i] = $dir[$i] > 0 ? 1 : ($dir[$i] < 0 ? -1 : 0);
            $delta[$i] = $dir[$i] != 0 ? abs(1 / $dir[$i]) : INF;
            $edge = $step[$i] > 0 ? $cell[$i] + 1 - $o[$i] : $o[$i] - $cell[$i];
            $next[$i] = $dir[$i] != 0 ? $edge * $delta[$i] : INF;
        }
        $blocks = [];
        while (true) {
            $i = $next[0] < $next[1] ? ($next[0] < $next[2] ? 0 : 2) : ($next[1] < $next[2] ? 1 : 2);
            if ($next[$i] > $maxDistance) break;
            $cell[$i] += $step[$i];
            $next[$i] += $delta[$i];
            if ($cell[1] < 0 || $cell[1] > 127) break;
            $block = $level->getBlock(new Vector3($cell[0], $cell[1], $cell[2]));
            $blocks[] = $block;
            if ($maxLength !== 0 && count($blocks) > $maxLength) array_shift($blocks);
            $id = $block->getId();
            if ($transparent ? !isset($transparent[$id]) : $id !== 0) break;
        }
        return $blocks;
    }
    public function getTargetBlock($maxDistance, array $transparent = []) {
        $b = $this->getLineOfSight($maxDistance, 1, $transparent);
        return $b[0] ?? null;
    }

    public function teleport(Vector3 $pos, $yaw = null, $pitch = null) {
        if ($yaw === null && $pos instanceof Location) { $yaw = $pos->getYaw(); $pitch = $pos->getPitch(); }
        if ($pos instanceof \pocketmine\level\Position && $pos->level instanceof \pocketmine\level\Level && $pos->level !== $this->getLevel()) {
            /* into another world: they arrive there at the end of this tick */
            $ev = class_exists(\pocketmine\event\entity\EntityLevelChangeEvent::class)
                ? new \pocketmine\event\entity\EntityLevelChangeEvent($this, $this->getLevel(), $pos->level) : null;
            if ($ev) { Server::getInstance()->getPluginManager()->callEvent($ev); if ($ev->isCancelled()) return false; }
            Bridge::act('worldtp', $this->username, $pos->level->getFolderName(), $pos->getX(), $pos->getY(), $pos->getZ(),
                        $yaw === null ? 0.0 : (float) $yaw, $pitch === null ? 0.0 : (float) $pitch);
            return true;
        }
        Bridge::act('tp', $this->username, $pos->getX(), $pos->getY(), $pos->getZ(), $yaw === null ? '' : (float) $yaw, $pitch === null ? '' : (float) $pitch);
        return true;
    }
    /* moves them and turns their head (cameras, cutscenes) */
    public function setPositionAndRotation(Vector3 $pos, $yaw, $pitch) { return $this->teleport($pos, $yaw, $pitch); }
    public function setRotation($yaw, $pitch) { return $this->teleport($this, $yaw, $pitch); }
    public function teleportImmediate(Vector3 $pos, $yaw = null, $pitch = null) { return $this->teleport($pos, $yaw, $pitch); }
    /* their own respawn point (a bed, /spawnpoint or a plugin), else their world's spawn */
    public function getSpawn() {
        $r = Bridge::ask('pspawn', $this->username);
        if (count($r) >= 4 && $r[0] !== '') {
            $server = Server::getInstance();
            $level = $server->getLevelByName($r[0]);
            if ($level === null && $server->loadLevel($r[0])) $level = $server->getLevelByName($r[0]);
            if ($level !== null) return new Position((int) $r[1] + 0.5, (int) $r[2], (int) $r[3] + 0.5, $level);
        }
        return $this->getLevel()->getSpawnLocation();
    }
    /* a Position keeps its world; a Vector3 is in the world they are in now */
    public function setSpawn(Vector3 $pos) {
        $level = ($pos instanceof Position && $pos->level !== null) ? $pos->level : $this->getLevel();
        Bridge::act('pspawn', $this->username, $level->getFolderName(), (int) floor($pos->getX()), (int) floor($pos->getY()), (int) floor($pos->getZ()));
    }

    /* ---- game mode, health, items ---- */
    public function getGamemode() { return (int) (Bridge::ask('mode', $this->username)[0] ?? 0); }
    public function setGamemode($gm) {
        $gm = (int) $gm;
        if ($gm < 0 || $gm > 3) return false;
        $ev = new \pocketmine\event\player\PlayerGameModeChangeEvent($this, $gm);
        Server::getInstance()->getPluginManager()->callEvent($ev);
        if ($ev->isCancelled()) return false;
        Bridge::act('mode', $this->username, $gm);
        return true;
    }
    public function isSurvival() { return $this->getGamemode() === 0; }
    public function isCreative() { return $this->getGamemode() === 1; }
    public function isAdventure() { return $this->getGamemode() === 2; }
    public function isSpectator() { return $this->getGamemode() === 3; }

    /* flying outside Creative: the game's own "may fly" (a double jump starts flying), as PocketMine's AdventureSettings flag */
    public function getAllowFlight() { return (int) (Bridge::ask('mayfly', $this->username)[0] ?? 0) === 1; }
    public function setAllowFlight($value) {
        Bridge::act('fly', $this->username, $value ? 1 : 0);
    }

    /* ---- effects ---- */
    private array $effects = [];
    public function addEffect(\pocketmine\entity\Effect $effect) {
        $this->effects[$effect->getId()] = $effect;
        Bridge::act('effect', $this->username, $effect->getId(), max(1, $effect->getDuration()), $effect->getAmplifier());
        return true;
    }
    public function removeEffect($effectId) {
        unset($this->effects[(int) $effectId]);
        Bridge::act('noeffects', $this->username);   /* the game removes them together */
        foreach ($this->effects as $e) Bridge::act('effect', $this->username, $e->getId(), max(1, $e->getDuration()), $e->getAmplifier());
    }
    public function removeAllEffects() { $this->effects = []; Bridge::act('noeffects', $this->username); }
    public function getEffects() { return $this->effects; }
    public function getEffect($effectId) { return $this->effects[(int) $effectId] ?? null; }
    public function hasEffect($effectId) { return isset($this->effects[(int) $effectId]); }
    public function hasEffects() { return $this->effects !== []; }

    /* ---- who they can see ---- */
    private array $hiddenPlayers = [];   /* lower-case name => true: players this one can't see */
    public function hidePlayer(Player $player) {
        $key = strtolower($player->getName());
        if ($player === $this || isset($this->hiddenPlayers[$key])) return;
        $this->hiddenPlayers[$key] = true;
        $pk = new \pocketmine\network\protocol\RemovePlayerPacket();
        $pk->eid = $player->getId();
        $pk->clientID = $player->getId();
        $this->dataPacket($pk);
    }
    public function showPlayer(Player $player) {
        $key = strtolower($player->getName());
        if (!isset($this->hiddenPlayers[$key])) return;
        unset($this->hiddenPlayers[$key]);
        if ($player->isOnline()) Bridge::act('show', $this->username, $player->getName());
    }
    public function canSee(Player $player) { return !isset($this->hiddenPlayers[strtolower($player->getName())]); }

    /* ---- pushing them (blocks per tick, like PocketMine) ---- */
    /* the push a hit gives: away along (x, z), and `base` up (Minecraft's own knockback) */
    public function knockBack($attacker, $damage, $x, $z, $base = 0.4) {
        $f = sqrt($x * $x + $z * $z);
        if ($f <= 0) return;
        $f = 1 / $f;
        $m = new Vector3($x * $f * $base, $base, $z * $f * $base);
        $this->setMotion($m);
    }
    public function getMotion() { return new Vector3(0, 0, 0); }
    public function setMotion(Vector3 $motion) {
        Bridge::act('grace', $this->username);   /* the movement checks: this is the server's doing */
        $pk = new \pocketmine\network\protocol\SetEntityMotionPacket();
        $pk->entities = [[$this->getId(), $motion->x, $motion->y, $motion->z]];
        $this->dataPacket($pk);
        return true;
    }

    public function getHealth() { return (int) (Bridge::ask('health', $this->username)[0] ?? 20); }
    public function setHealth($amount) {
        if (!$this->online) return;
        $amount = (int) ceil($amount);
        if ($amount > $this->getMaxHealth()) $amount = $this->getMaxHealth();
        Bridge::act('health', $this->username, $amount);
    }
    public function heal($amount, $source = null) {
        $ev = $source instanceof \pocketmine\event\entity\EntityRegainHealthEvent ? $source : new \pocketmine\event\entity\EntityRegainHealthEvent($this, $amount, \pocketmine\event\entity\EntityRegainHealthEvent::CAUSE_CUSTOM);
        Server::getInstance()->getPluginManager()->callEvent($ev);
        if ($ev->isCancelled()) return;
        $this->setHealth($this->getHealth() + $ev->getAmount());
    }
    private $maxHealth = 20;
    public function getMaxHealth() { return $this->maxHealth; }
    /* the game's players always have 20; a higher number is kept for plugins but hearts stop at 10 */
    public function setMaxHealth($amount) {
        $amount = (int) $amount;
        if ($amount > 20) Bridge::unsupported('Max health above 20');
        $this->maxHealth = max(1, min(20, $amount));
        if ($this->getHealth() > $this->maxHealth) $this->setHealth($this->maxHealth);
    }
    public function isDead() { return !$this->isAlive(); }

    /* ---- fighting ---- */
    private $lastDamageCause = null;
    public function getLastDamageCause() { return $this->lastDamageCause; }
    public function setLastDamageCause(\pocketmine\event\entity\EntityDamageEvent $type) { $this->lastDamageCause = $type; }

    /* damage from a plugin: the event first, then the game's own hurt (armor, red flash, death) */
    public function attack($damage, $source = \pocketmine\event\entity\EntityDamageEvent::CAUSE_MAGIC) {
        if (!$this->online) return;
        if (!($source instanceof \pocketmine\event\entity\EntityDamageEvent))   /* older plugins pass the cause number */
            $source = new \pocketmine\event\entity\EntityDamageEvent($this, (int) $source, $damage);
        Server::getInstance()->getPluginManager()->callEvent($source);
        if ($source->isCancelled()) return;
        $this->lastDamageCause = $source;
        $final = (int) round($source->getFinalDamage());
        if ($final > 0) Bridge::act('hurt', $this->username, $final, (int) $source->getCause());
    }
    public function kill() {
        if (!$this->online || !$this->isAlive()) return;
        Bridge::act('health', $this->username, 0);
    }

    /* fire, in seconds like PocketMine (the game counts ticks) */
    public function setOnFire($seconds) {
        $ticks = (int) ($seconds * 20);
        if ($ticks > $this->getFireTicks()) Bridge::act('fire', $this->username, $ticks);
    }
    public function getFireTicks() { return (int) (Bridge::ask('fire', $this->username)[0] ?? 0); }
    public function setFireTicks($ticks) { Bridge::act('fire', $this->username, max(0, (int) $ticks)); }
    public function isOnFire() { return $this->getFireTicks() > 0; }
    public function extinguish() { Bridge::act('fire', $this->username, 0); }
    public function getInventory() { return $this->inventory; }

    public function isSleeping() { return false; }
    public function isSneaking() { return false; }
    public function isOnGround() { return true; }
    public function getViewDistance() { return 4; }
    public function getPing() { return 0; }

    public function __toString() { return $this->username; }
}
