<?php
namespace pocketmine\level\generator;

use pocketmine\level\SimpleChunkManager;

/* The older name of what a generator works on (plugins for API 1.0 to 1.11 use it). */
class GenerationChunkManager extends SimpleChunkManager {
    public function getId() { return 0; }
}
