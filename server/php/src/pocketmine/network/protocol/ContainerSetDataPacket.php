<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's ContainerSetDataPacket::write (MCPE 0.11.1). */
class ContainerSetDataPacket extends DataPacket {
    const NETWORK_ID = Info::CONTAINER_SET_DATA_PACKET;

    public $windowid;
    public $property;
    public $value;

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->windowid); $this->putShort((int) $this->property); $this->putShort((int) $this->value);
    }
}
