<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's SetEntityLinkPacket::write (MCPE 0.11.1). */
class SetEntityLinkPacket extends DataPacket {
    const NETWORK_ID = Info::SET_ENTITY_LINK_PACKET;
    const TYPE_REMOVE = 0;
    const TYPE_RIDE = 1;
    const TYPE_PASSENGER = 2;

    public $from;
    public $to;
    public $type;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->from); $this->putLong((int) $this->to); $this->putByte((int) $this->type);
    }
}
