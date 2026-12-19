<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's AdventureSettingsPacket::write (MCPE 0.11.1). */
class AdventureSettingsPacket extends DataPacket {
    const NETWORK_ID = Info::ADVENTURE_SETTINGS_PACKET;

    public $flags = 0;

    public function encode() {
        $this->reset();
        $this->putInt((int) $this->flags);
    }
}
