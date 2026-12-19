<?php
namespace pocketmine\network\protocol;

/* A player tapping or hitting an entity (action 1 = tap, 2 = attack). */
class InteractPacket extends DataPacket {
    const NETWORK_ID = Info::INTERACT_PACKET;
    public $action;
    public $eid;      /* who did it */
    public $target;   /* the entity */

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->action);
        $this->putLong((int) $this->target);
    }

    public function decode() {
        $this->action = $this->getByte();
        $this->target = $this->getLong();
    }
}
