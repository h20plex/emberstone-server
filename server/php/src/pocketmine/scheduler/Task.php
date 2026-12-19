<?php
namespace pocketmine\scheduler;

abstract class Task {
    private $taskHandler = null;

    final public function getHandler() { return $this->taskHandler; }
    final public function getTaskId() { return $this->taskHandler !== null ? $this->taskHandler->getTaskId() : -1; }
    final public function setHandler($taskHandler) { if ($this->taskHandler === null || $taskHandler === null) $this->taskHandler = $taskHandler; }

    abstract public function onRun($currentTick);
    public function onCancel() {}
}
