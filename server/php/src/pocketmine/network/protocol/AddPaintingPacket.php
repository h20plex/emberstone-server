<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's AddPaintingPacket::write (MCPE 0.11.1). */
class AddPaintingPacket extends DataPacket {
    const NETWORK_ID = Info::ADD_PAINTING_PACKET;

    public $eid;
    public $x;
    public $y;
    public $z;
    public $direction;
    public $title;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); $this->putInt((int) $this->x); $this->putInt((int) $this->y); $this->putInt((int) $this->z); $this->putInt((int) $this->direction); $this->putString((string) $this->title);
    }
}
