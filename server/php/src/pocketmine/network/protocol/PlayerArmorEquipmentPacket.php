<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's PlayerArmorEquipmentPacket::write (MCPE 0.11.1). */
class PlayerArmorEquipmentPacket extends DataPacket {
    const NETWORK_ID = Info::PLAYER_ARMOR_EQUIPMENT_PACKET;

    public $eid;
    public $slots = [0, 0, 0, 0];

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); for ($i = 0; $i < 4; ++$i) $this->putByte((int) ($this->slots[$i] ?? 0));
    }
}
