<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's HurtArmorPacket::write (MCPE 0.11.1). */
class HurtArmorPacket extends DataPacket {
    const NETWORK_ID = Info::HURT_ARMOR_PACKET;

    public $health;

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->health);
    }
}
