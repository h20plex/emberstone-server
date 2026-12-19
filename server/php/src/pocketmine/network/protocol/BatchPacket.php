<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's BatchPacket::write (MCPE 0.11.1). */
class BatchPacket extends DataPacket {
    const NETWORK_ID = Info::BATCH_PACKET;

    public $payload = "";

    public function encode() {
        $this->reset();
        $this->putInt(strlen((string) $this->payload)); $this->put((string) $this->payload);
    }
}
