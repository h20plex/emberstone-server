<?php
namespace pocketmine\level;

/* What a world generator may touch while it builds chunks. */
interface ChunkManager {
    public function getBlockIdAt($x, $y, $z);
    public function setBlockIdAt($x, $y, $z, $id);
    public function getBlockDataAt($x, $y, $z);
    public function setBlockDataAt($x, $y, $z, $data);
    public function getChunk($chunkX, $chunkZ);
    public function getSeed();
}
