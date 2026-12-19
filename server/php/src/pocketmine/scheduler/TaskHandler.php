<?php
namespace pocketmine\scheduler;

class TaskHandler {
    protected $task;
    protected $taskId;
    protected $delay;
    protected $period;
    protected $nextRun;
    protected $cancelled = false;
    public $timingName = "";

    public function __construct($timingName, Task $task, $taskId, $delay = -1, $period = -1) {
        $this->task = $task;
        $this->taskId = $taskId;
        $this->delay = $delay;
        $this->period = $period;
        $this->timingName = $timingName ?? "Unknown";
    }

    public function isCancelled() { return $this->cancelled === true; }
    public function getNextRun() { return $this->nextRun; }
    public function setNextRun($ticks) { $this->nextRun = $ticks; }
    public function getTaskId() { return $this->taskId; }
    public function getTask() { return $this->task; }
    public function getDelay() { return $this->delay; }
    public function isDelayed() { return $this->delay > 0; }
    public function isRepeating() { return $this->period > 0; }
    public function getPeriod() { return $this->period; }

    public function cancel() {
        if (!$this->isCancelled()) {
            try { $this->task->onCancel(); } catch (\Throwable $e) { \emberstone\Bridge::log(3, "[PocketMine] task onCancel: " . \emberstone\Bridge::describe($e)); }
        }
        $this->remove();
    }

    public function remove() { $this->cancelled = true; $this->task->setHandler(null); }

    public function run($currentTick) { $this->task->onRun($currentTick); }

    public function getTaskName() { return get_class($this->task); }

    /** the plugin this task belongs to, if any */
    public function ncOwner() { return $this->task instanceof PluginTask ? $this->task->getOwner() : null; }
}
