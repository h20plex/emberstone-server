<?php
namespace pocketmine\level;

use emberstone\GenChunk;
use pocketmine\math\Vector3;

/* The chunks a world generator works on, kept in memory; blocks may be set across chunk borders. */
class SimpleChunkManager implements ChunkManager {
    /** @var GenChunk[] */
    protected array $chunks = [];
    protected $seed;

    public function __construct($seed) { $this->seed = (int) $seed; }
    public function getSeed() { return $this->seed; }

    private static function key($cx, $cz) { return ((int) $cx) . ':' . ((int) $cz); }
    public function getChunk($chunkX, $chunkZ) { return $this->chunks[self::key($chunkX, $chunkZ)] ??= new GenChunk((int) $chunkX, (int) $chunkZ); }
    public function hasChunk($chunkX, $chunkZ) { return isset($this->chunks[self::key($chunkX, $chunkZ)]); }
    public function setChunk($chunkX, $chunkZ, $chunk = null) { if ($chunk !== null) $this->chunks[self::key($chunkX, $chunkZ)] = $chunk; }
    public function unloadChunk($chunkX, $chunkZ) { unset($this->chunks[self::key($chunkX, $chunkZ)]); }
    public function cleanChunks() { $this->chunks = []; }
    public function chunkCount() { return count($this->chunks); }
    /** the oldest chunks go first */
    public function trim(int $keep) { while (count($this->chunks) > $keep) unset($this->chunks[array_key_first($this->chunks)]); }

    public function getBlockIdAt($x, $y, $z) { return $this->getChunk($x >> 4, $z >> 4)->getBlockId($x & 15, $y, $z & 15); }
    public function setBlockIdAt($x, $y, $z, $id) { $this->getChunk($x >> 4, $z >> 4)->setBlockId($x & 15, $y, $z & 15, $id); }
    public function getBlockDataAt($x, $y, $z) { return $this->getChunk($x >> 4, $z >> 4)->getBlockData($x & 15, $y, $z & 15); }
    public function setBlockDataAt($x, $y, $z, $data) { $this->getChunk($x >> 4, $z >> 4)->setBlockData($x & 15, $y, $z & 15, $data); }

    /** the first spot with room to stand, going down from the given height */
    public function getSafeSpawn($spawn = null) {
        $x = (int) floor($spawn instanceof Vector3 ? $spawn->x : 0);
        $z = (int) floor($spawn instanceof Vector3 ? $spawn->z : 0);
        for ($y = 126; $y > 0; --$y) if ($this->getBlockIdAt($x, $y, $z) !== 0) return new Vector3($x + 0.5, $y + 1, $z + 0.5);
        return new Vector3($x + 0.5, 64, $z + 0.5);
    }
}
