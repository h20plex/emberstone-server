<?php
namespace pocketmine\network\protocol;

/* Pushes entities: [[eid, motionX, motionY, motionZ], ...] (blocks per tick). */
class SetEntityMotionPacket extends DataPacket {
    const NETWORK_ID = Info::SET_ENTITY_MOTION_PACKET;
    public $entities = [];

    public function encode() {
        $this->reset();
        $this->putInt(count($this->entities));
        foreach ($this->entities as $d) {
            $this->putLong((int) $d[0]);
            $this->putFloat($d[1]); $this->putFloat($d[2]); $this->putFloat($d[3]);
        }
    }
}
