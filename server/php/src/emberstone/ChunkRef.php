<?php
namespace emberstone;

use pocketmine\level\Level;

/* Level::getChunk(): one 16 x 16 column of a world, read and changed through the world itself
   (the game keeps the real chunk). Plugins mostly pass it on to Tile::createTile or ask its position. */
class ChunkRef {
    public function __construct(private Level $level, private int $x, private int $z) {}

    public function getX() { return $this->x; }
    public function getZ() { return $this->z; }
    public function ncLevel() { return $this->level; }
    public function getProvider() { return $this->level->getProvider(); }
    public function isGenerated() { return true; }
    public function isPopulated() { return true; }
    public function isLoaded() { return true; }
    public function load($generate = true) { return true; }
    public function unload($save = true, $safe = true) { return true; }

    private function wx($x) { return ($this->x << 4) + ((int) $x & 15); }
    private function wz($z) { return ($this->z << 4) + ((int) $z & 15); }
    public function getBlockId($x, $y, $z) { return $this->level->getBlockIdAt($this->wx($x), $y, $this->wz($z)); }
    public function getBlockData($x, $y, $z) { return $this->level->getBlockDataAt($this->wx($x), $y, $this->wz($z)); }
    public function setBlockId($x, $y, $z, $id) { $this->level->setBlockIdAt($this->wx($x), $y, $this->wz($z), $id); }
    public function setBlockData($x, $y, $z, $data) { $this->level->setBlockDataAt($this->wx($x), $y, $this->wz($z), $data); }
    public function getHighestBlockAt($x, $z) { return $this->level->getHighestBlockAt($this->wx($x), $this->wz($z)); }
    public function getTiles() { return $this->level->getChunkTiles($this->x, $this->z); }
    public function getEntities() {
        return array_filter($this->level->getEntities(), fn($e) => ((int) floor($e->x) >> 4) === $this->x && ((int) floor($e->z) >> 4) === $this->z);
    }
}
