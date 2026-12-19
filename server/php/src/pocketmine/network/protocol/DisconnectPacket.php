<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's DisconnectPacket::write (MCPE 0.11.1). */
class DisconnectPacket extends DataPacket {
    const NETWORK_ID = Info::DISCONNECT_PACKET;

    public $message = "";

    public function encode() {
        $this->reset();
        $this->putString((string) $this->message);
    }
}
