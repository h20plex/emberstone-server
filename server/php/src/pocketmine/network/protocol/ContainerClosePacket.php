<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's ContainerClosePacket::write (MCPE 0.11.1). */
class ContainerClosePacket extends DataPacket {
    const NETWORK_ID = Info::CONTAINER_CLOSE_PACKET;

    public $windowid;

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->windowid);
    }
}
