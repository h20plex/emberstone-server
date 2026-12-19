<?php
namespace pocketmine\level\particle;

use pocketmine\math\Vector3;
use pocketmine\network\protocol\LevelEventPacket;

/* One of the client's particle kinds, by its number (numbers checked against the game's particle table). */
class GenericParticle extends Particle {
    protected $id;
    protected $data;
    public function __construct(Vector3 $pos, $id, $data = 0) {
        parent::__construct($pos->x, $pos->y, $pos->z);
        $this->id = $id & 0xfff;
        $this->data = $data;
    }
    public function encode() {
        $pk = new LevelEventPacket;
        $pk->evid = LevelEventPacket::EVENT_ADD_PARTICLE_MASK | $this->id;
        $pk->x = $this->x; $pk->y = $this->y; $pk->z = $this->z;
        $pk->data = (int) $this->data;
        return $pk;
    }
}
