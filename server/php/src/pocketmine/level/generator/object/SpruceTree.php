<?php
namespace pocketmine\level\generator\object;

use pocketmine\block\Sapling;

/* a spruce tree, grown by the game */
class SpruceTree extends Tree {
    public function placeObject($level, $x, $y, $z, $random = null) { Tree::growTree($level, $x, $y, $z, $random, Sapling::SPRUCE); }
}
