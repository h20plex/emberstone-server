<?php
namespace pocketmine\level\generator\populator;

use pocketmine\level\ChunkManager;
use pocketmine\utils\Random;

/* Adds things (plants, ores...) to a chunk a plugin generator made. */
abstract class Populator {
    abstract public function populate(ChunkManager $level, $chunkX, $chunkZ, Random $random);
}
