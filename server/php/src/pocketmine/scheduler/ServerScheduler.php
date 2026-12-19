<?php
namespace pocketmine\scheduler;

use emberstone\Bridge;
use emberstone\Child;
use pocketmine\plugin\Plugin;
use pocketmine\Server;

class ServerScheduler {
    public static $WORKERS = 1;

    /** @var TaskHandler[] */
    protected $tasks = [];
    protected $ids = 1;
    protected $currentTick = 0;
    /** @var AsyncTask[] */
    private $async = [];

    public function scheduleTask(Task $task) { return $this->addTask($task, -1, -1); }

    public function scheduleAsyncTask(AsyncTask $task) {
        $task->setTaskId($this->ids++);
        $this->async[] = $task;
    }

    public function getAsyncTaskPoolSize() { return 1; }
    public function increaseAsyncTaskPoolSize($newSize) {}

    public function scheduleDelayedTask(Task $task, $delay) { return $this->addTask($task, (int) $delay, -1); }
    public function scheduleRepeatingTask(Task $task, $period) { return $this->addTask($task, -1, (int) $period); }
    public function scheduleDelayedRepeatingTask(Task $task, $delay, $period) { return $this->addTask($task, (int) $delay, (int) $period); }

    public function cancelTask($taskId) {
        if ($taskId !== null && isset($this->tasks[$taskId])) {
            $this->tasks[$taskId]->cancel();
            unset($this->tasks[$taskId]);
        }
    }

    public function cancelTasks(Plugin $plugin) {
        foreach ($this->tasks as $taskId => $task) {
            if ($task->ncOwner() === $plugin) { $task->cancel(); unset($this->tasks[$taskId]); }
        }
    }

    public function cancelAllTasks() {
        foreach ($this->tasks as $task) $task->cancel();
        $this->tasks = [];
        $this->async = [];
    }

    public function isQueued($taskId) { return isset($this->tasks[$taskId]); }

    private function addTask(Task $task, $delay, $period) {
        if ($task instanceof PluginTask && !$task->getOwner()->isEnabled())
            throw new \pocketmine\plugin\PluginException("Plugin '" . $task->getOwner()->getName() . "' is not enabled");
        if ($delay <= 0) $delay = -1;
        if ($period <= -1) $period = -1;
        elseif ($period < 1) $period = 1;
        $handler = new TaskHandler(get_class($task), $task, $this->ids++, $delay, $period);
        $handler->setNextRun($this->currentTick + ($delay > 0 ? $delay : 1));
        $task->setHandler($handler);
        $this->tasks[$handler->getTaskId()] = $handler;
        return $handler;
    }

    public function mainThreadHeartbeat($currentTick) {
        $this->currentTick = $currentTick;
        foreach ($this->tasks as $id => $handler) {
            if ($handler->isCancelled()) { unset($this->tasks[$id]); continue; }
            if ($handler->getNextRun() > $currentTick) continue;
            try {
                $handler->run($currentTick);
            } catch (\Throwable $e) {
                $owner = $handler->ncOwner();
                Bridge::log(3, "[PocketMine] Task " . $handler->getTaskName() . ($owner ? " of " . $owner->getName() : "") . " failed: " . Bridge::describe($e));
            }
            if ($handler->isRepeating() && !$handler->isCancelled()) {
                $handler->setNextRun($currentTick + $handler->getPeriod());
            } else {
                $handler->remove();
                unset($this->tasks[$id]);
            }
        }
        $this->asyncTick();
    }

    /* ---- async tasks: each in a forked copy, its result back through a socket. Windows (no fork): each in a
       fresh PHP (emberstone\Child), its result back through a file ---- */
    const ASYNC_MAX = 4;   /* at once; the rest wait */
    /** @var array[] [task, pid, socket, data] or, Windows, [task, 0, result file, '', process] */
    private $running = [];

    private function asyncTick() {
        foreach ($this->running as $k => &$r) {   /* finished ones */
            if (isset($r[4])) {
                $st = @proc_get_status($r[4]);
                if ($st && $st['running']) continue;
                @proc_close($r[4]);
                $got = @unserialize((string) @file_get_contents($r[2]));
                @unlink($r[2]);
                $task = $r[0];
                unset($this->running[$k]);
                if (is_array($got) && ($got[0] ?? '') === 'ok') $this->asyncDone($task, $got[1]);
                else Bridge::log(3, "[PocketMine] Async task " . get_class($task) . " failed: " . (is_array($got) ? $got[1] : "it stopped"));
                continue;
            }
            $chunk = @fread($r[2], 65536);
            if ($chunk !== false && $chunk !== '') $r[3] .= $chunk;
            if (!feof($r[2])) continue;
            fclose($r[2]);
            pcntl_waitpid($r[1], $status);
            $got = @unserialize($r[3]);
            $task = $r[0];
            unset($this->running[$k]);
            if (is_array($got) && ($got[0] ?? '') === 'ok') $this->asyncDone($task, $got[1]);
            else Bridge::log(3, "[PocketMine] Async task " . get_class($task) . " failed: " . (is_array($got) ? $got[1] : "it stopped"));
        }
        unset($r);
        while ($this->async && count($this->running) < self::ASYNC_MAX) {
            $task = array_shift($this->async);
            if (!$this->asyncStart($task)) {   /* no helper possible: on this tick, as before */
                try { $task->run(); $this->asyncDone($task, $task->ncResult()); }
                catch (\Throwable $e) { Bridge::log(3, "[PocketMine] Async task " . get_class($task) . " failed: " . Bridge::describe($e)); }
            }
        }
    }

    private function asyncDone(AsyncTask $task, $result) {
        $task->ncFinish($result);
        try { $task->onCompletion(Server::getInstance()); }
        catch (\Throwable $e) { Bridge::log(3, "[PocketMine] Async task " . get_class($task) . " failed: " . Bridge::describe($e)); }
    }

    private function asyncStart(AsyncTask $task): bool {
        if (!Child::canFork()) return $this->asyncChild($task);
        $pair = @stream_socket_pair(STREAM_PF_UNIX, STREAM_SOCK_STREAM, STREAM_IPPROTO_IP);
        if (!$pair) return false;
        $pid = pcntl_fork();
        if ($pid === -1) { fclose($pair[0]); fclose($pair[1]); return false; }
        if ($pid === 0) {   /* the copy: run it, send the result, vanish (no shutdown code, nothing said to the server) */
            Bridge::$silent = true;
            while (ob_get_level()) @ob_end_clean();
            fclose($pair[0]);
            try { $task->run(); $out = ['ok', $task->ncResult()]; }
            catch (\Throwable $e) { $out = ['fail', Bridge::describe($e)]; }
            try { $data = serialize($out); } catch (\Throwable $e) { $data = serialize(['fail', "its result can't be passed back"]); }
            fwrite($pair[1], $data);
            fclose($pair[1]);
            posix_kill(posix_getpid(), SIGKILL);
        }
        fclose($pair[1]);
        stream_set_blocking($pair[0], false);
        $this->running[] = [$task, $pid, $pair[0], ''];
        return true;
    }

    /** Windows: the task (serialized, as PocketMine's threads copied it) runs in a fresh PHP */
    private function asyncChild(AsyncTask $task): bool {
        try { $data = serialize($task); } catch (\Throwable $e) { return false; }   /* holds something that can't be copied */
        $file = tempnam(sys_get_temp_dir(), 'ncat');
        $c = Child::spawn('async', ['task' => $data, 'out' => $file], true);
        if ($c === null) { @unlink($file); return false; }
        fclose($c[1]);
        $this->running[] = [$task, 0, $file, '', $c[0]];
        return true;
    }

    /** the fresh helper's side (Child.php, job 'async') */
    public static function childAsync(array $in): void {
        $out = (string) ($in['out'] ?? '');
        try {
            $task = @unserialize((string) ($in['task'] ?? ''));
            if (!$task instanceof AsyncTask) throw new \RuntimeException("it could not be passed to the helper process");
            $task->run();
            $res = ['ok', $task->ncResult()];
        } catch (\Throwable $e) {
            $res = ['fail', Bridge::describe($e)];
        }
        try { $data = serialize($res); } catch (\Throwable $e) { $data = serialize(['fail', "its result can't be passed back"]); }
        file_put_contents($out, $data);
    }
}
