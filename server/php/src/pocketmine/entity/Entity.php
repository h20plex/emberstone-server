<?php
namespace pocketmine\entity;

use emberstone\Bridge;
use pocketmine\level\Level;
use pocketmine\level\Location;
use pocketmine\math\Vector3;
use pocketmine\nbt\tag\Compound;
use pocketmine\Server;

/*
 * An entity: a player, or one of the game's own creatures and things (mobs, minecarts, TNT...).
 *
 * A plugin's mob (new Zombie($chunk, $nbt), Entity::createEntity("Cow", ...), or the plugin's own class
 * extending one of these) is the game's real creature of that kind (its NETWORK_ID), spawned where the
 * NBT's Pos says: it moves, fights, burns and drops items the vanilla way. This object is the plugin's
 * handle on it: its x/y/z/yaw/pitch and health follow the creature every tick, and teleport, setHealth,
 * attack, kill, close and setNameTag act on it. Players see it as soon as it exists, so spawnToAll() has
 * nothing more to send (a plugin class's own spawnTo() packets aren't needed).
 */
abstract class Entity extends Location {
    use \emberstone\Unsupported;

    const NETWORK_ID = -1;

    /* far above the game's own entity ids, so plugin-made ids (NPCs) never clash */
    public static $entityCount = 0x100000000;

    const DATA_TYPE_BYTE = 0;
    const DATA_TYPE_SHORT = 1;
    const DATA_TYPE_INT = 2;
    const DATA_TYPE_FLOAT = 3;
    const DATA_TYPE_STRING = 4;
    const DATA_TYPE_SLOT = 5;
    const DATA_TYPE_POS = 6;
    const DATA_TYPE_ROTATION = 7;
    const DATA_TYPE_LONG = 8;

    const DATA_FLAGS = 0;
    const DATA_AIR = 1;
    const DATA_NAMETAG = 2;
    const DATA_SHOW_NAMETAG = 3;
    const DATA_SILENT = 4;
    const DATA_POTION_COLOR = 7;
    const DATA_POTION_AMBIENT = 8;
    const DATA_NO_AI = 15;

    const DATA_FLAG_ONFIRE = 0;
    const DATA_FLAG_SNEAKING = 1;
    const DATA_FLAG_RIDING = 2;
    const DATA_FLAG_ACTION = 4;
    const DATA_FLAG_INVISIBLE = 5;

    /** @var array<string,string> short name / network id => class (Entity::registerEntity) */
    private static array $known = [];
    /** @var array<string,Entity> "world|id" => the plugin's object for a creature */
    private static array $byId = [];

    protected $id;
    public $closed = false;
    /** @var Compound|null */
    public $namedtag = null;
    protected $server;
    protected $ncReal = false;    /* a creature of the game's */
    protected $ncHealth = 20;
    protected $ncMaxHealth = 20;
    protected $ncNameTag = '';
    protected $ncType = 0;
    public $motionX = 0.0, $motionY = 0.0, $motionZ = 0.0;
    public $lastX = 0.0, $lastY = 0.0, $lastZ = 0.0, $lastYaw = 0.0, $lastPitch = 0.0;
    public $onGround = true;
    public $dataProperties = [];
    public $fireTicks = 0;
    public $width = 0.6, $height = 1.8, $length = 0.6;

    /**
     * PocketMine's new SomeMob(FullChunk $chunk, Compound $nbt): the game's creature of that kind appears
     * where the NBT's Pos says (the chunk must be loaded, as on PocketMine).
     */
    public function __construct(...$a) {
        $this->server = Server::getInstance();
        if (!(isset($a[0]) && is_object($a[0]) && isset($a[1]) && $a[1] instanceof Compound)) {
            $this->id = self::$entityCount++;
            return;
        }
        $nbt = $a[1];
        $level = method_exists($a[0], 'ncLevel') ? $a[0]->ncLevel() : (method_exists($a[0], 'getLevel') ? $a[0]->getLevel() : null);
        $pos = self::listOf($nbt, 'Pos');
        $rot = self::listOf($nbt, 'Rotation');
        $mot = self::listOf($nbt, 'Motion');
        parent::__construct((float) ($pos[0] ?? 0), (float) ($pos[1] ?? 64), (float) ($pos[2] ?? 0), (float) ($rot[0] ?? 0), (float) ($rot[1] ?? 0), $level);
        [$this->motionX, $this->motionY, $this->motionZ] = [(float) ($mot[0] ?? 0), (float) ($mot[1] ?? 0), (float) ($mot[2] ?? 0)];
        $this->namedtag = $nbt;
        $this->id = self::$entityCount++;
        $type = (int) static::NETWORK_ID;
        if ($type > 0 && $level instanceof Level) {
            $id = Bridge::ask('spawnmob', $level->ncWorld(), $type, $this->x, $this->y, $this->z, $this->yaw, $this->pitch)[0] ?? '0';
            if ($id !== '0' && $id !== '') {
                $this->id = (int) $id;
                $this->ncReal = true;
                $this->ncType = $type;
                self::$byId[$level->getFolderName() . '|' . $this->id] = $this;
                $this->ncRefresh();
            } else {
                Bridge::log(2, "[PocketMine] A plugin's " . (new \ReflectionClass($this))->getShortName() . " couldn't appear at " . (int) $this->x . ' ' . (int) $this->y . ' ' . (int) $this->z . ' (that part of the world isn\'t loaded, or it is a monster on Peaceful)');
            }
        }
        try { $this->initEntity(); } catch (\Throwable $e) {}
        if (isset($nbt['CustomName']) && $nbt['CustomName'] !== '') $this->setNameTag((string) $nbt['CustomName']);
    }

    private static function listOf($nbt, string $name): array {
        if (!isset($nbt->$name) || !is_object($nbt->$name)) return [];
        $out = [];
        foreach ($nbt->$name as $t) $out[] = is_object($t) && method_exists($t, 'getValue') ? $t->getValue() : $t;
        return $out;
    }

    /* ---- making and registering ---- */
    public static function registerEntity($className, $force = false) {
        if (!is_string($className) || !is_subclass_of($className, self::class)) return false;
        $short = (new \ReflectionClass($className))->getShortName();
        if (!$force && isset(self::$known[strtolower($short)])) return false;
        self::$known[strtolower($short)] = $className;
        if (defined("$className::NETWORK_ID") && $className::NETWORK_ID > 0) self::$known[(string) $className::NETWORK_ID] = $className;
        return true;
    }

    /** by name ("Zombie") or network id (32): the plugin's registered class, else Emberstone's */
    public static function createEntity($type, $chunk, $nbt, ...$args) {
        $key = strtolower((string) $type);
        $class = self::$known[$key] ?? null;
        if ($class === null && !is_numeric($type) && class_exists("pocketmine\\entity\\$type")) $class = "pocketmine\\entity\\$type";
        if ($class === null && is_numeric($type)) $class = self::classForType((int) $type);
        if ($class === null || (new \ReflectionClass($class))->isAbstract()) return null;
        return new $class($chunk, $nbt, ...$args);
    }

    private const TYPES = [10 => 'Chicken', 11 => 'Cow', 12 => 'Pig', 13 => 'Sheep', 14 => 'Wolf', 15 => 'Villager', 16 => 'Mooshroom',
        17 => 'Squid', 19 => 'Bat', 32 => 'Zombie', 33 => 'Creeper', 34 => 'Skeleton', 35 => 'Spider', 36 => 'PigZombie',
        37 => 'Slime', 38 => 'Enderman', 39 => 'Silverfish', 40 => 'CaveSpider', 41 => 'Ghast', 42 => 'MagmaCube',
        64 => 'Item', 65 => 'PrimedTNT', 66 => 'FallingSand', 80 => 'Arrow', 81 => 'Snowball', 82 => 'Egg', 83 => 'Painting',
        84 => 'Minecart', 90 => 'Boat'];

    public static function classForType(int $type): ?string {
        if (isset(self::$known[(string) $type])) return self::$known[(string) $type];
        $c = isset(self::TYPES[$type]) ? 'pocketmine\\entity\\' . self::TYPES[$type] : null;
        return $c !== null && class_exists($c) ? $c : null;
    }

    /** the plugin's object for a creature of the world (made the first time: a creature the game spawned) */
    public static function ncFor(Level $level, int $id, int $type, array $f): ?Entity {
        $k = $level->getFolderName() . '|' . $id;
        if (!isset(self::$byId[$k])) {
            $class = self::classForType($type) ?? Creature::class;
            if ((new \ReflectionClass($class))->isAbstract()) $class = \emberstone\GameEntity::class;
            $e = (new \ReflectionClass($class))->newInstanceWithoutConstructor();
            $e->server = Server::getInstance();
            $e->level = $level;
            $e->id = $id;
            $e->ncReal = true;
            $e->ncType = $type;
            self::$byId[$k] = $e;
        }
        self::$byId[$k]->ncSet($f);
        return self::$byId[$k];
    }

    /** this world's creatures were looked at: the ones not there any more are gone */
    public static function ncForget(Level $level, array $alive) {
        $p = $level->getFolderName() . '|';
        foreach (self::$byId as $k => $e) if (strpos($k, $p) === 0 && !isset($alive[$k])) { $e->closed = true; unset(self::$byId[$k]); }
    }

    /** every tick: the plugins' creatures follow the game's */
    public static function ncTickAll() {
        $worlds = [];
        foreach (self::$byId as $e) if ($e->level instanceof Level) $worlds[$e->level->getFolderName()] = $e->level;
        foreach ($worlds as $level) $level->getEntities();
    }

    /* "type x y z yaw pitch health" */
    public function ncSet(array $f) {
        $this->lastX = $this->x; $this->lastY = $this->y; $this->lastZ = $this->z; $this->lastYaw = $this->yaw; $this->lastPitch = $this->pitch;
        $this->x = (float) $f[1]; $this->y = (float) $f[2]; $this->z = (float) $f[3];
        $this->yaw = (float) $f[4]; $this->pitch = (float) $f[5];
        $this->ncType = (int) $f[0];
        $this->ncHealth = (int) $f[6];
        if ($this->ncHealth > $this->ncMaxHealth) $this->ncMaxHealth = $this->ncHealth;
    }
    protected function ncRefresh() {
        if (!$this->ncReal || !$this->level instanceof Level) return;
        $f = Bridge::ask('mob', $this->level->ncWorld(), $this->id);
        if (count($f) < 7) { $this->closed = true; return; }
        $this->ncSet($f);
    }
    protected function ncAct(string $what, ...$args) {
        if ($this->ncReal && $this->level instanceof Level && !$this->closed) Bridge::act($what, $this->level->ncWorld(), $this->id, ...$args);
    }

    /* ---- what plugins use ---- */
    public function getId() { return $this->id; }
    public function getServer() { return $this->server ?? Server::getInstance(); }
    public function getLevel() { return $this->level; }
    public function getPosition() { return new \pocketmine\level\Position($this->x, $this->y, $this->z, $this->level); }
    public function getLocation() { return new Location($this->x, $this->y, $this->z, $this->yaw, $this->pitch, $this->level); }
    public function getName() { return (new \ReflectionClass($this))->getShortName(); }
    public function getSaveId() { return $this->getName(); }
    /** a creature with health left; things (dropped items, minecarts, TNT) are alive until they are gone */
    public function isAlive() { return !$this->closed && (!$this->ncReal || !$this->ncIsMob() || $this->ncHealth > 0); }
    protected function ncIsMob() { return $this->ncType >= 10 && $this->ncType < 63; }
    public function isClosed() { return $this->closed; }
    public function isOnGround() { return $this->onGround; }
    public function getMaxHealth() { return $this->ncMaxHealth; }
    public function setMaxHealth($amount) { $this->ncMaxHealth = (int) $amount; }
    public function getHealth() { return $this->ncReal && !$this->ncIsMob() ? $this->ncMaxHealth : $this->ncHealth; }
    public function setHealth($amount) {
        $amount = (int) $amount;
        if ($amount <= 0) { $this->kill(); return; }
        $this->ncHealth = min($amount, $this->ncMaxHealth);
        $this->ncAct('mobhealth', $this->ncHealth);
    }
    public function heal($amount, $source = null) { $this->setHealth($this->ncHealth + (int) $amount); }

    /** damage the game's way: a mob at 0 health dies with its drops (an EntityDamageEvent may be passed) */
    public function attack($damage, $source = null) {
        if (is_object($damage) && method_exists($damage, 'getFinalDamage')) { $source = $damage; $damage = $damage->getFinalDamage(); }
        if (is_object($source) && method_exists($source, 'isCancelled') && $source->isCancelled()) return;
        $cause = is_object($source) && method_exists($source, 'getCause') ? (int) $source->getCause() : 14;
        $this->ncAct('mobhurt', max(1, (int) ceil((float) $damage)), $cause);
        $this->ncRefresh();
    }
    public function kill() {
        if (!$this->ncReal) { $this->close(); return; }
        $this->ncAct('mobhurt', 1000, 14);
        $this->ncHealth = 0;
    }
    /** gone, without dying (as PocketMine's close) */
    public function close() {
        if ($this->closed) return;
        $this->ncAct('mobremove');
        $this->closed = true;
        if ($this->level instanceof Level) unset(self::$byId[$this->level->getFolderName() . '|' . $this->id]);
    }
    public function despawnFromAll() { $this->close(); }
    public function despawnFrom(\pocketmine\Player $player) {}
    public function spawnToAll() {}
    public function spawnTo(\pocketmine\Player $player) {}
    protected function initEntity() {}
    public function getBoundingBox() {
        return new \pocketmine\math\AxisAlignedBB($this->x - $this->width / 2, $this->y, $this->z - $this->width / 2, $this->x + $this->width / 2, $this->y + $this->height, $this->z + $this->width / 2);
    }
    public function entityBaseTick($tickDiff = 1) { return true; }
    public function getViewers() { return $this->level instanceof Level ? $this->level->getPlayers() : []; }
    public function onUpdate($currentTick) { return !$this->closed; }
    public function scheduleUpdate() {}
    public function getDrops() { return []; }

    public function teleport(Vector3 $pos, $yaw = null, $pitch = null) {
        $yaw = $yaw ?? ($pos instanceof Location ? $pos->yaw : $this->yaw);
        $pitch = $pitch ?? ($pos instanceof Location ? $pos->pitch : $this->pitch);
        if ($pos instanceof \pocketmine\level\Position && $pos->getLevel() !== null && $pos->getLevel() !== $this->level) {
            /* into another world: the game saves it and loads it there; it gets a new id there */
            if (!$this->ncReal || !$this->level instanceof Level || $this->closed) return false;
            $to = $pos->getLevel();
            $id = Bridge::ask('mobworld', $this->level->ncWorld(), $this->id, $to->getFolderName(), $pos->x, $pos->y, $pos->z, $yaw, $pitch)[0] ?? '';
            if ($id === '') return false;
            unset(self::$byId[$this->level->getFolderName() . '|' . $this->id]);
            $this->id = (int) $id;
            $this->level = $to;
            self::$byId[$to->getFolderName() . '|' . $this->id] = $this;
            $this->x = $pos->x; $this->y = $pos->y; $this->z = $pos->z; $this->yaw = $yaw; $this->pitch = $pitch;
            return true;
        }
        $this->ncAct('mobmove', $pos->x, $pos->y, $pos->z, $yaw, $pitch);
        $this->x = $pos->x; $this->y = $pos->y; $this->z = $pos->z; $this->yaw = $yaw; $this->pitch = $pitch;
        return true;
    }
    public function setPosition(Vector3 $pos) { return $this->teleport($pos); }
    public function setPositionAndRotation(Vector3 $pos, $yaw, $pitch) { return $this->teleport($pos, $yaw, $pitch); }
    public function setRotation($yaw, $pitch) { return $this->teleport(new Vector3($this->x, $this->y, $this->z), $yaw, $pitch); }
    public function getMotion() { return new Vector3($this->motionX, $this->motionY, $this->motionZ); }
    public function setMotion(Vector3 $motion) { $this->motionX = $motion->x; $this->motionY = $motion->y; $this->motionZ = $motion->z; return true; }

    public function getNameTag() { return $this->ncNameTag; }
    public function setNameTag($name) { $this->ncNameTag = (string) $name; $this->ncAct('mobtag', (string) $name); }
    public function isNameTagVisible() { return true; }
    public function setNameTagVisible($value = true) { $this->ncAct('mobdata', self::DATA_SHOW_NAMETAG, $value ? 1 : 0); }
    public function getDataProperty($id) { return $this->dataProperties[$id][1] ?? null; }
    public function setDataProperty($id, $type, $value) {
        $this->dataProperties[$id] = [$type, $value];
        if ($id === self::DATA_NAMETAG) $this->setNameTag($value);
        elseif ($type === self::DATA_TYPE_BYTE) $this->ncAct('mobdata', $id, (int) $value);
        return true;
    }
    public function getDataFlag($propertyId, $id) { return (((int) ($this->getDataProperty($propertyId) ?? 0)) & (1 << $id)) > 0; }
    public function setDataFlag($propertyId, $id, $value = true, $type = self::DATA_TYPE_BYTE) {
        $flags = (int) ($this->getDataProperty($propertyId) ?? 0);
        $flags = $value ? ($flags | (1 << $id)) : ($flags & ~(1 << $id));
        $this->setDataProperty($propertyId, $type, $flags);
    }
    public function setOnFire($seconds) { $this->fireTicks = (int) $seconds * 20; }
    public function extinguish() { $this->fireTicks = 0; }
    public function saveNBT() {}
}
