<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's RemoveEntityPacket::write (MCPE 0.11.1). */
class RemoveEntityPacket extends DataPacket {
    const NETWORK_ID = Info::REMOVE_ENTITY_PACKET;

    public $eid;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid);
    }
}
