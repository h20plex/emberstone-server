<?php
namespace pocketmine\event\player;

use pocketmine\event\Event;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerCreationEvent extends Event {
    public static $handlerList = null;
    protected $interface;
    protected $clientId;
    protected $address;
    protected $port;
    protected $baseClass;
    protected $playerClass;
    public function __construct(...$args) {
        $this->interface = $args[0] ?? null;
        $this->clientId = $args[1] ?? null;
        $this->address = $args[2] ?? null;
        $this->port = $args[3] ?? null;
        $this->baseClass = $args[4] ?? null;
        $this->playerClass = $args[5] ?? null;
    }
    public function getInterface() { return $this->interface; }
    public function setInterface($value) { $this->interface = $value; }
    public function getClientId() { return $this->clientId; }
    public function setClientId($value) { $this->clientId = $value; }
    public function getAddress() { return $this->address; }
    public function setAddress($value) { $this->address = $value; }
    public function getPort() { return $this->port; }
    public function setPort($value) { $this->port = $value; }
    public function getBaseClass() { return $this->baseClass; }
    public function setBaseClass($value) { $this->baseClass = $value; }
    public function getPlayerClass() { return $this->playerClass; }
    public function setPlayerClass($value) { $this->playerClass = $value; }
}
