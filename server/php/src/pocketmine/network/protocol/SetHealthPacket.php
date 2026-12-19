<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's SetHealthPacket::write (MCPE 0.11.1). */
class SetHealthPacket extends DataPacket {
    const NETWORK_ID = Info::SET_HEALTH_PACKET;

    public $health;

    public function encode() {
        $this->reset();
        $this->putInt((int) $this->health);
    }
}
