<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's SetDifficultyPacket::write (MCPE 0.11.1). */
class SetDifficultyPacket extends DataPacket {
    const NETWORK_ID = Info::SET_DIFFICULTY_PACKET;

    public $difficulty;

    public function encode() {
        $this->reset();
        $this->putInt((int) $this->difficulty);
    }
}
