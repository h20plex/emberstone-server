<?php
namespace pocketmine\level\generator\object;

use pocketmine\block\Sapling;

/* a jungle tree, grown by the game */
class JungleTree extends Tree {
    public function placeObject($level, $x, $y, $z, $random = null) { Tree::growTree($level, $x, $y, $z, $random, Sapling::JUNGLE); }
}
