<?php
namespace pocketmine\event;

abstract class Event {
    protected $eventName = null;
    private $isCancelled = false;

    final public function getEventName() { return $this->eventName ?? (new \ReflectionClass($this))->getShortName(); }

    public function isCancelled() {
        if (!($this instanceof Cancellable)) throw new \BadMethodCallException("Event is not Cancellable");
        return $this->isCancelled === true;
    }

    public function setCancelled($value = true) {
        if (!($this instanceof Cancellable)) throw new \BadMethodCallException("Event is not Cancellable");
        $this->isCancelled = (bool) $value;
    }

    public function getHandlers() { return HandlerList::getHandlerListFor(static::class); }
}
