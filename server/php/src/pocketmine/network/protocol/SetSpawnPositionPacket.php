<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's SetSpawnPositionPacket::write (MCPE 0.11.1). */
class SetSpawnPositionPacket extends DataPacket {
    const NETWORK_ID = Info::SET_SPAWN_POSITION_PACKET;

    public $x;
    public $y;
    public $z;

    public function encode() {
        $this->reset();
        $this->putInt((int) $this->x); $this->putInt((int) $this->z); $this->putByte((int) $this->y);
    }
}
