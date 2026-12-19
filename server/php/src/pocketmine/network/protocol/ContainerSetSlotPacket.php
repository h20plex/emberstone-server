<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's ContainerSetSlotPacket::write (MCPE 0.11.1). */
class ContainerSetSlotPacket extends DataPacket {
    const NETWORK_ID = Info::CONTAINER_SET_SLOT_PACKET;

    public $windowid;
    public $slot;
    public $item;

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->windowid); $this->putShort((int) $this->slot); $this->putSlot($this->item);
    }
}
