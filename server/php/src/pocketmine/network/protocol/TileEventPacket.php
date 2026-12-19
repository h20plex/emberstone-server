<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's TileEventPacket::write (MCPE 0.11.1). */
class TileEventPacket extends DataPacket {
    const NETWORK_ID = Info::TILE_EVENT_PACKET;

    public $x;
    public $y;
    public $z;
    public $case1;
    public $case2;

    public function encode() {
        $this->reset();
        $this->putInt((int) $this->x); $this->putInt((int) $this->y); $this->putInt((int) $this->z); $this->putInt((int) $this->case1); $this->putInt((int) $this->case2);
    }
}
