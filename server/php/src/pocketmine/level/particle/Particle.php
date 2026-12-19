<?php
namespace pocketmine\level\particle;

use pocketmine\math\Vector3;

/* Something drawn in the air for a moment; encode() gives the game message(s) that show it. */
abstract class Particle extends Vector3 {
    /** @return \pocketmine\network\protocol\DataPacket|\pocketmine\network\protocol\DataPacket[] */
    abstract public function encode();
}
