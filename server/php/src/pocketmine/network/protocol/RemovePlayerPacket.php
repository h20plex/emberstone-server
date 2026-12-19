<?php
namespace pocketmine\network\protocol;

class RemovePlayerPacket extends DataPacket {
    const NETWORK_ID = Info::REMOVE_PLAYER_PACKET;
    public $eid;
    public $clientID;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid);
        $this->putLong((int) $this->clientID);
    }
}
