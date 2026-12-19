<?php
namespace pocketmine\network\protocol;

use pocketmine\utils\Binary;

/* Layout read from the game's SetEntityDataPacket::write (MCPE 0.11.1). */
class SetEntityDataPacket extends DataPacket {
    const NETWORK_ID = Info::SET_ENTITY_DATA_PACKET;

    public $eid;
    public $metadata = [];

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); $this->put(Binary::writeMetadata($this->metadata));
    }
}
