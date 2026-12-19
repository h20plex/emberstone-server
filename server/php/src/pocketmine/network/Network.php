<?php
namespace pocketmine\network;

use pocketmine\Server;
use emberstone\Bridge;

/* PocketMine 1.5's network constants; Emberstone's real networking is the game's own. */
class Network {
    const BROADCAST_UPDATE_INTERVAL = 1000;

    const CHANNEL_NONE = 0;
    const CHANNEL_PRIORITY = 1;
    const CHANNEL_WORLD_CHUNKS = 2;
    const CHANNEL_MOVEMENT = 3;
    const CHANNEL_BLOCKS = 4;
    const CHANNEL_WORLD_EVENTS = 5;
    const CHANNEL_ENTITY_SPAWNING = 6;
    const CHANNEL_TEXT = 7;
    const CHANNEL_END = 31;

    public static $BATCH_THRESHOLD = 512;

    public function getServer() { return Server::getInstance(); }
    private $name = null;
    public function getName() { return $this->name ?? Server::getInstance()->getMotd(); }
    /* the name players see in their world list, changed live */
    public function setName($name) {
        $name = str_replace(["\t", "\n", "\r"], " ", (string) $name);
        if ($name === $this->name) return;
        $this->name = $name;
        Bridge::act('name', $name);
    }
    public function getUpload() { return 0; }
    public function getDownload() { return 0; }
    public function resetStatistics() {}
    public function blockAddress($address, $timeout = 300) {}
}
