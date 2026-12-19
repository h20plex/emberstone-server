<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's AddItemEntityPacket::write (MCPE 0.11.1). */
class AddItemEntityPacket extends DataPacket {
    const NETWORK_ID = Info::ADD_ITEM_ENTITY_PACKET;

    public $eid;
    public $item;
    public $x;
    public $y;
    public $z;
    public $speedX = 0.0;
    public $speedY = 0.0;
    public $speedZ = 0.0;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); $this->putSlot($this->item);
        $this->putFloat($this->x); $this->putFloat($this->y); $this->putFloat($this->z);
        $this->putFloat($this->speedX); $this->putFloat($this->speedY); $this->putFloat($this->speedZ);
    }
}
