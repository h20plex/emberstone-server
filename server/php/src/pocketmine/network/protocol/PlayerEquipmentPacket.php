<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's PlayerEquipmentPacket::write (MCPE 0.11.1). */
class PlayerEquipmentPacket extends DataPacket {
    const NETWORK_ID = Info::PLAYER_EQUIPMENT_PACKET;

    public $eid;
    public $item;
    public $meta;
    public $slot;
    public $selectedSlot;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); $this->putShort((int) $this->item); $this->putShort((int) $this->meta); $this->putByte((int) $this->slot); $this->putByte((int) $this->selectedSlot);
    }
}
