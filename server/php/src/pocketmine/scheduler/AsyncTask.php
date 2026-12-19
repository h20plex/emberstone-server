<?php
namespace pocketmine\scheduler;

use pocketmine\Server;

/*
 * Runs in the background, as on PocketMine: onRun in a copy of PHP (it can't change the server from there, as on
 * PocketMine's worker threads), then onCompletion back on the main side with the result. Inline if PHP can't fork.
 */
abstract class AsyncTask {
    private $result = null;
    private $serialized = false;
    private $taskId = null;
    private $finished = false;

    public function run() {
        $this->result = null;
        $this->onRun();
        $this->finished = true;
    }

    public function isFinished() { return $this->finished; }
    public function isRunning() { return !$this->finished; }
    public function isTerminated() { return false; }
    public function isCrashed() { return false; }
    /** @internal the background copy's result, back on the main side */
    public function ncResult() { return $this->result; }
    /** @internal */
    public function ncFinish($result) { $this->result = $result; $this->finished = true; }
    public function getResult() { return $this->serialized ? unserialize($this->result) : $this->result; }
    public function hasResult() { return $this->result !== null; }
    public function setResult($result, $serialize = true) { $this->result = $result; $this->serialized = false; }
    public function setTaskId($taskId) { $this->taskId = $taskId; }
    public function getTaskId() { return $this->taskId; }
    public function isGarbage() { return $this->finished; }
    public function getFromThreadStore($identifier) { return null; }
    public function saveToThreadStore($identifier, $value) {}

    abstract public function onRun();
    public function onCompletion(Server $server) {}
}
