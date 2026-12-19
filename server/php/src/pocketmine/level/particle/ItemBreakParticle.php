<?php
namespace pocketmine\level\particle;

use pocketmine\math\Vector3;

class ItemBreakParticle extends GenericParticle {
    public function __construct(Vector3 $pos, \pocketmine\item\Item $item) { parent::__construct($pos, 9, ($item->getId() << 16) | $item->getDamage()); }
}
