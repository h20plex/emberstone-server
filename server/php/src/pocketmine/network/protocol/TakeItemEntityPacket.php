<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's TakeItemEntityPacket::write (MCPE 0.11.1). */
class TakeItemEntityPacket extends DataPacket {
    const NETWORK_ID = Info::TAKE_ITEM_ENTITY_PACKET;

    public $target;
    public $eid;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->target); $this->putLong((int) $this->eid);
    }
}
