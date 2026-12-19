<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's RespawnPacket::write (MCPE 0.11.1). */
class RespawnPacket extends DataPacket {
    const NETWORK_ID = Info::RESPAWN_PACKET;

    public $x;
    public $y;
    public $z;

    public function encode() {
        $this->reset();
        $this->putFloat($this->x); $this->putFloat($this->y); $this->putFloat($this->z);
    }
}
