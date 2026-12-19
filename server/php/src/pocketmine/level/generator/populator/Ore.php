<?php
namespace pocketmine\level\generator\populator;

use pocketmine\level\ChunkManager;
use pocketmine\utils\Random;

/* Ore veins: blobs of the ore's block that replace stone. */
class Ore extends Populator {
    /** @var \pocketmine\level\generator\object\OreType[] */
    private $oreTypes = [];
    public function setOreTypes(array $types) { $this->oreTypes = $types; }

    public function populate(ChunkManager $level, $chunkX, $chunkZ, Random $random) {
        foreach ($this->oreTypes as $type) {
            $id = is_object($type->material) ? $type->material->getId() : (int) $type->material;
            $meta = is_object($type->material) ? $type->material->getDamage() : 0;
            for ($i = 0; $i < $type->clusterCount; ++$i) {
                $x = ($chunkX << 4) + $random->nextBoundedInt(16);
                $z = ($chunkZ << 4) + $random->nextBoundedInt(16);
                $y = $random->nextRange(max(0, $type->minHeight), max(0, min(127, $type->maxHeight)));
                $this->vein($level, $random, $x, $y, $z, $type->clusterSize, $id, $meta);
            }
        }
    }

    /* a short wandering line of small balls, about `size` blocks in all */
    private function vein(ChunkManager $level, Random $random, $x, $y, $z, $size, $id, $meta) {
        $left = max(1, $size);
        $steps = max(1, (int) ceil($size / 4));
        $dx = $random->nextSignedFloat(); $dy = $random->nextSignedFloat() * 0.5; $dz = $random->nextSignedFloat();
        for ($s = 0; $s < $steps && $left > 0; ++$s) {
            $r = 1 + ($size > 8 ? 1 : 0);
            for ($xx = -$r; $xx <= $r && $left > 0; ++$xx) for ($yy = -$r; $yy <= $r && $left > 0; ++$yy) for ($zz = -$r; $zz <= $r && $left > 0; ++$zz) {
                if ($xx * $xx + $yy * $yy + $zz * $zz > $r * $r || $random->nextBoundedInt(3) === 0) continue;
                $bx = (int) round($x + $xx); $by = (int) round($y + $yy); $bz = (int) round($z + $zz);
                if ($by < 1 || $by > 127 || $level->getBlockIdAt($bx, $by, $bz) !== 1) continue;
                $level->setBlockIdAt($bx, $by, $bz, $id);
                $level->setBlockDataAt($bx, $by, $bz, $meta);
                --$left;
            }
            $x += $dx * 2; $y += $dy * 2; $z += $dz * 2;
        }
    }
}
