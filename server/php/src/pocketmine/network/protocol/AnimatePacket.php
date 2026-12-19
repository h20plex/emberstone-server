<?php
namespace pocketmine\network\protocol;

class AnimatePacket extends DataPacket {
    const NETWORK_ID = Info::ANIMATE_PACKET;
    public $action;   /* 1 = swing arm */
    public $eid;

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->action);
        $this->putLong((int) $this->eid);
    }

    public function decode() {
        $this->action = $this->getByte();
        $this->eid = $this->getLong();
    }
}
