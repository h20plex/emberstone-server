<?php
namespace pocketmine\level\generator;

use pocketmine\level\ChunkManager;
use pocketmine\math\Vector3;
use pocketmine\utils\Random;

/* Stands for the game's own world generator (Mojang's, which Emberstone always uses for normal worlds). */
class Normal extends Generator {
    public function __construct(array $settings = []) {}
    public function init(ChunkManager $level, Random $random) {}
    public function generateChunk($chunkX, $chunkZ) {}
    public function populateChunk($chunkX, $chunkZ) {}
    public function getSettings() { return []; }
    public function getName() { return "normal"; }
    public function getSpawn() { return new Vector3(127.5, 128, 127.5); }
}
