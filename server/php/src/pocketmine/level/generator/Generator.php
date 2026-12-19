<?php
namespace pocketmine\level\generator;

use pocketmine\level\ChunkManager;
use pocketmine\utils\Random;

/* A plugin's world generator. Registering works; worlds built from plugin generators come later (Emberstone will
   feed what the generator makes into the game's own chunks). Until then the game's generator is used. */
abstract class Generator {
    private static $list = [];

    public static function addGenerator($object, $name) {
        if (is_subclass_of($object, Generator::class) && !isset(self::$list[$name = strtolower((string) $name)])) {
            self::$list[$name] = $object;
            return true;
        }
        return false;
    }
    public static function getGeneratorList() { return array_keys(self::$list); }
    public static function getGenerator($name) { return self::$list[strtolower((string) $name)] ?? Normal::class; }
    public static function getGeneratorName($class) {
        foreach (self::$list as $name => $c) if ($c === $class) return $name;
        return "unknown";
    }

    abstract public function __construct(array $settings = []);
    abstract public function init(ChunkManager $level, Random $random);
    abstract public function generateChunk($chunkX, $chunkZ);
    abstract public function populateChunk($chunkX, $chunkZ);
    abstract public function getSettings();
    abstract public function getName();
    abstract public function getSpawn();
}
