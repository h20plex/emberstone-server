<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's FullChunkDataPacket::write (MCPE 0.11.1). */
class FullChunkDataPacket extends DataPacket {
    const NETWORK_ID = Info::FULL_CHUNK_DATA_PACKET;

    public $chunkX;
    public $chunkZ;
    public $data = "";

    public function encode() {
        $this->reset();
        $this->putInt((int) $this->chunkX); $this->putInt((int) $this->chunkZ); $this->putInt(strlen((string) $this->data)); $this->put((string) $this->data);
    }
}
