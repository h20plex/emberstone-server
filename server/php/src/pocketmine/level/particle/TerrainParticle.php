<?php
namespace pocketmine\level\particle;

use pocketmine\math\Vector3;

class TerrainParticle extends GenericParticle {
    public function __construct(Vector3 $pos, \pocketmine\block\Block $b) { parent::__construct($pos, 15, ($b->getDamage() << 8) | $b->getId()); }
}
