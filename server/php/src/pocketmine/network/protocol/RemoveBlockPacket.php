<?php
namespace pocketmine\network\protocol;

/* Not built by Emberstone yet: plugins that use it load, sending it is skipped with a warning. */
class RemoveBlockPacket extends DataPacket {
    const NETWORK_ID = Info::REMOVE_BLOCK_PACKET;
    public function encode() { $this->ncUnsupported = true; }
}
