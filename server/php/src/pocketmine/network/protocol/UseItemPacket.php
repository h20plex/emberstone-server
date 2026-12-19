<?php
namespace pocketmine\network\protocol;

/* Not built by Emberstone yet: plugins that use it load, sending it is skipped with a warning. */
class UseItemPacket extends DataPacket {
    const NETWORK_ID = Info::USE_ITEM_PACKET;
    public function encode() { $this->ncUnsupported = true; }
}
