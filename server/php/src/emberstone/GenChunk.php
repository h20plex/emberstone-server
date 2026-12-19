<?php
namespace emberstone;

/*
 * One 16 x 128 x 16 chunk while a plugin's world generator builds it (the methods PocketMine's chunks
 * have for generators). Kept in the game's own layout, so the server copies it straight in.
 */
class GenChunk {
    public string $ids;
    public string $data;
    private array $biomeIds;
    private array $biomeColors;
    private array $heights;
    private bool $generated = false;
    private bool $populated = false;

    public function __construct(private int $x, private int $z) {
        $this->ids = str_repeat("\0", 32768);
        $this->data = str_repeat("\0", 16384);
        $this->biomeIds = array_fill(0, 256, 1);
        $this->biomeColors = array_fill(0, 256, 0x91bd59);
        $this->heights = array_fill(0, 256, 0);
    }

    private static function at($x, $y, $z) { return ((int) $x << 11) | ((int) $z << 7) | (int) $y; }
    private static function inside($x, $y, $z) { return $x >= 0 && $x < 16 && $z >= 0 && $z < 16 && $y >= 0 && $y < 128; }

    public function getX() { return $this->x; }
    public function getZ() { return $this->z; }
    public function setX($x) { $this->x = (int) $x; }
    public function setZ($z) { $this->z = (int) $z; }
    public function isGenerated() { return $this->generated; }
    public function setGenerated($value = true) { $this->generated = (bool) $value; }
    public function isPopulated() { return $this->populated; }
    public function setPopulated($value = true) { $this->populated = (bool) $value; }
    public function getProvider() { return null; }
    public function setProvider($provider) {}

    public function getBlockId($x, $y, $z) { return self::inside($x, $y, $z) ? ord($this->ids[self::at($x, $y, $z)]) : 0; }
    public function setBlockId($x, $y, $z, $id) {
        if (self::inside($x, $y, $z)) $this->ids[self::at($x, $y, $z)] = chr(((int) $id) & 0xff);
    }
    public function getBlockData($x, $y, $z) {
        if (!self::inside($x, $y, $z)) return 0;
        $i = self::at($x, $y, $z);
        $b = ord($this->data[$i >> 1]);
        return ($i & 1) ? $b >> 4 : $b & 0x0f;
    }
    public function setBlockData($x, $y, $z, $data) {
        if (!self::inside($x, $y, $z)) return;
        $i = self::at($x, $y, $z);
        $b = ord($this->data[$i >> 1]);
        $d = ((int) $data) & 0x0f;
        $this->data[$i >> 1] = chr(($i & 1) ? (($b & 0x0f) | ($d << 4)) : (($b & 0xf0) | $d));
    }
    public function getFullBlock($x, $y, $z) { return ($this->getBlockId($x, $y, $z) << 4) | $this->getBlockData($x, $y, $z); }
    public function getBlock($x, $y, $z, &$blockId = null, &$meta = null) {
        $blockId = $this->getBlockId($x, $y, $z);
        $meta = $this->getBlockData($x, $y, $z);
        return ($blockId << 4) | $meta;
    }
    public function setBlock($x, $y, $z, $blockId = null, $meta = null) {
        if ($blockId !== null) $this->setBlockId($x, $y, $z, $blockId);
        if ($meta !== null) $this->setBlockData($x, $y, $z, $meta);
        return true;
    }

    public function getBiomeId($x, $z) { return $this->biomeIds[(($z & 15) << 4) | ($x & 15)]; }
    public function setBiomeId($x, $z, $biomeId) { $this->biomeIds[(($z & 15) << 4) | ($x & 15)] = (int) $biomeId; }
    public function getBiomeColor($x, $z) {
        $c = $this->biomeColors[(($z & 15) << 4) | ($x & 15)];
        return [$c >> 16, ($c >> 8) & 0xff, $c & 0xff];
    }
    public function setBiomeColor($x, $z, $R, $G, $B) {
        $this->biomeColors[(($z & 15) << 4) | ($x & 15)] = (($R & 0xff) << 16) | (($G & 0xff) << 8) | ($B & 0xff);
    }

    public function getHighestBlockAt($x, $z) {
        for ($y = 127; $y >= 0; --$y) if ($this->getBlockId($x, $y, $z) !== 0) return $y;
        return 0;
    }
    public function getHeightMap($x, $z) { return $this->heights[(($z & 15) << 4) | ($x & 15)]; }
    public function setHeightMap($x, $z, $value) { $this->heights[(($z & 15) << 4) | ($x & 15)] = (int) $value; }
    public function recalculateHeightMap() { for ($z = 0; $z < 16; ++$z) for ($x = 0; $x < 16; ++$x) $this->setHeightMap($x, $z, $this->getHighestBlockAt($x, $z) + 1); }

    /* light is the game's: it works it out once the chunk is in the world */
    public function getBlockSkyLight($x, $y, $z) { return 15; }
    public function setBlockSkyLight($x, $y, $z, $level) {}
    public function getBlockLight($x, $y, $z) { return 0; }
    public function setBlockLight($x, $y, $z, $level) {}
    public function populateSkyLight() {}
    public function getEntities() { return []; }
    public function getTiles() { return []; }
}
