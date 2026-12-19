<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's ContainerSetContentPacket::write (MCPE 0.11.1). */
class ContainerSetContentPacket extends DataPacket {
    const NETWORK_ID = Info::CONTAINER_SET_CONTENT_PACKET;
    const SPECIAL_INVENTORY = 0;
    const SPECIAL_ARMOR = 0x78;
    const SPECIAL_CREATIVE = 0x79;

    public $windowid;
    public $slots = [];
    public $hotbar = [];

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->windowid);
        $this->putShort(count($this->slots));
        foreach ($this->slots as $item) $this->putSlot($item);
        if ((int) $this->windowid === self::SPECIAL_INVENTORY && count($this->hotbar) > 0) {
            $this->putShort(count($this->hotbar));
            foreach ($this->hotbar as $slot) $this->putInt((int) $slot);
        } else {
            $this->putShort(0);
        }
    }
}
