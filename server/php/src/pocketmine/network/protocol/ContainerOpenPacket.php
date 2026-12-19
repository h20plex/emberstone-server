<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's ContainerOpenPacket::write (MCPE 0.11.1). */
class ContainerOpenPacket extends DataPacket {
    const NETWORK_ID = Info::CONTAINER_OPEN_PACKET;

    public $windowid;
    public $type;
    public $slots;
    public $x;
    public $y;
    public $z;

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->windowid); $this->putByte((int) $this->type); $this->putShort((int) $this->slots); $this->putInt((int) $this->x); $this->putInt((int) $this->y); $this->putInt((int) $this->z);
    }
}
