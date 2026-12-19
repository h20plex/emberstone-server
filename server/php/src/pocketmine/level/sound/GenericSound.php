<?php
namespace pocketmine\level\sound;

use pocketmine\math\Vector3;
use pocketmine\network\protocol\LevelEventPacket;

class GenericSound extends Sound {
    protected $id;
    protected $pitch = 0;
    public function __construct(Vector3 $pos, $id, $pitch = 0) {
        parent::__construct($pos->x, $pos->y, $pos->z);
        $this->id = (int) $id;
        $this->pitch = (float) $pitch * 1000;
    }
    public function getPitch() { return $this->pitch / 1000; }
    public function setPitch($pitch) { $this->pitch = (float) $pitch * 1000; }
    public function encode() {
        $pk = new LevelEventPacket;
        $pk->evid = $this->id;
        $pk->x = $this->x; $pk->y = $this->y; $pk->z = $this->z;
        $pk->data = (int) $this->pitch;
        return $pk;
    }
}
