<?php
namespace pocketmine\scheduler;

use emberstone\Bridge;

/* PocketMine refuses a callback that can't be called and the plugin fails to start; Emberstone takes it, warns once,
   and skips that one timer, so the rest of the plugin still works. */
class CallbackTask extends Task {
    protected $callable;
    protected $args;
    private $warned = false;

    public function __construct($callable, array $args = []) {
        $this->callable = $callable;
        $this->args = $args;
        $this->args[] = $this;
    }

    public function getCallable() { return $this->callable; }
    public function onRun($currentTicks) {
        if (!is_callable($this->callable)) {
            if (!$this->warned) {
                $this->warned = true;
                $what = is_array($this->callable) ? (is_object($this->callable[0] ?? null) ? get_class($this->callable[0]) : (string) ($this->callable[0] ?? '?')) . '::' . ($this->callable[1] ?? '?') : (is_string($this->callable) ? $this->callable : 'callback');
                Bridge::log(2, "[PocketMine] A timer calls $what(), which doesn't exist: skipped");
            }
            return;
        }
        call_user_func_array($this->callable, $this->args);
    }
}
