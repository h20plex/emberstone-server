<?php
namespace pocketmine\level\generator\populator;

use pocketmine\level\ChunkManager;
use pocketmine\utils\Random;

/* Tall grass on grass blocks. */
class TallGrass extends VariableAmountPopulator {
    public function populate(ChunkManager $level, $chunkX, $chunkZ, Random $random) {
        $n = $this->getAmount($random);
        for ($i = 0; $i < $n; ++$i) {
            $x = ($chunkX << 4) + $random->nextBoundedInt(16);
            $z = ($chunkZ << 4) + $random->nextBoundedInt(16);
            $y = self::groundAt($level, $x, $z, [2]);
            if ($y < 0 || $y >= 127 || $level->getBlockIdAt($x, $y + 1, $z) !== 0) continue;
            $level->setBlockIdAt($x, $y + 1, $z, 31);
            $level->setBlockDataAt($x, $y + 1, $z, 1);
        }
    }
}
