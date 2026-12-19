<?php
namespace pocketmine\level\sound;

use pocketmine\math\Vector3;

/* A sound at a place; encode() gives the game message that plays it. */
abstract class Sound extends Vector3 {
    abstract public function encode();
}
