<?php
namespace pocketmine\event\server;


/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class QueryRegenerateEvent extends ServerEvent {
    public static $handlerList = null;
    protected $server;
    protected $timeout;
    public function __construct(...$args) {
        $this->server = $args[0] ?? null;
        $this->timeout = $args[1] ?? null;
    }
    public function getServer() { return $this->server; }
    public function setServer($value) { $this->server = $value; }
    public function getTimeout() { return $this->timeout; }
    public function setTimeout($value) { $this->timeout = $value; }
}
