<?php
namespace pocketmine\tile;

use pocketmine\level\Position;

/* A block with extra data. Emberstone has signs and chests; other tiles aren't there yet. */
abstract class Tile extends Position {
    use \emberstone\Unsupported;

    const SIGN = "Sign";
    const CHEST = "Chest";
    const FURNACE = "Furnace";

    public static $tileCount = 1;
    public $id;
    public $closed = false;
    /** @var \pocketmine\nbt\tag\Compound|null what the tile was made with */
    public $namedtag = null;
    private static $types = ['sign' => Sign::class, 'chest' => Chest::class];

    /**
     * new Sign($x, $y, $z, $level) as Emberstone makes them, or PocketMine's new Chest($chunk, $nbt):
     * the position comes from the NBT (x, y, z), the world from the chunk, and the rest of the NBT
     * (a chest's Items, a sign's Text1-4) is put in the world's own tile.
     */
    public function __construct(...$a) {
        if (isset($a[0]) && is_object($a[0]) && isset($a[1]) && $a[1] instanceof \pocketmine\nbt\tag\Compound) {
            $nbt = $a[1];
            $level = method_exists($a[0], 'ncLevel') ? $a[0]->ncLevel() : (method_exists($a[0], 'getLevel') ? $a[0]->getLevel() : null);
            parent::__construct((int) ($nbt['x'] ?? 0), (int) ($nbt['y'] ?? 0), (int) ($nbt['z'] ?? 0), $level);
            $this->namedtag = $nbt;
            $this->id = self::$tileCount++;
            $this->ncFromNBT($nbt);
            return;
        }
        parent::__construct((int) ($a[0] ?? 0), (int) ($a[1] ?? 0), (int) ($a[2] ?? 0), $a[3] ?? null);
        $this->id = self::$tileCount++;
    }

    /** a sign's lines, a chest's items: what a plugin's NBT says goes into the world's tile */
    protected function ncFromNBT($nbt) {}

    public static function createTile($type, $chunk, $nbt, ...$args) {
        $class = self::$types[strtolower((string) $type)] ?? null;
        if ($class === null) { \emberstone\Bridge::unsupported("Tile::createTile(\"$type\") (Emberstone has Sign and Chest tiles)"); return null; }
        return new $class($chunk, $nbt, ...$args);
    }
    public static function registerTile($className) {
        $short = strtolower(substr(strrchr('\\' . $className, '\\'), 1));
        if (!is_subclass_of($className, self::class)) return false;
        self::$types[$short] = $className;
        return true;
    }
    public function getSaveId() { return (new \ReflectionClass($this))->getShortName(); }
    public function getId() { return $this->id; }
    public function getBlock() { return $this->level->getBlock($this); }
    /** the world this tile is in, as the server is told it */
    public function ncWorld() { return $this->level instanceof \pocketmine\level\Level ? $this->level->ncWorld() : ''; }
    public function close() { $this->closed = true; }
    public function saveNBT() {}
    public function spawnToAll() {}
    public function spawnTo($player) {}
}
