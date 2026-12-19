<?php
namespace pocketmine\network\protocol;

/* Not built by Emberstone yet: plugins that use it load, sending it is skipped with a warning. */
class TileEntityDataPacket extends DataPacket {
    const NETWORK_ID = Info::TILE_ENTITY_DATA_PACKET;
    public function encode() { $this->ncUnsupported = true; }
}
