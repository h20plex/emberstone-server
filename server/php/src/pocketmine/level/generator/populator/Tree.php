<?php
namespace pocketmine\level\generator\populator;

use pocketmine\block\Sapling;
use pocketmine\level\ChunkManager;
use pocketmine\level\generator\object\Tree as TreeObject;
use pocketmine\utils\Random;

/* Trees on grass and dirt. */
class Tree extends VariableAmountPopulator {
    private $type;
    public function __construct($type = Sapling::OAK) { $this->type = $type; }

    public function populate(ChunkManager $level, $chunkX, $chunkZ, Random $random) {
        $n = $this->getAmount($random);
        for ($i = 0; $i < $n; ++$i) {
            $x = ($chunkX << 4) + $random->nextBoundedInt(16);
            $z = ($chunkZ << 4) + $random->nextBoundedInt(16);
            $y = self::groundAt($level, $x, $z);
            if ($y < 0 || $y > 120) continue;
            TreeObject::growTree($level, $x, $y + 1, $z, $random, $this->type);
        }
    }
}
