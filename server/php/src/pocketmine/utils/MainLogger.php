<?php
namespace pocketmine\utils;

use emberstone\Bridge;

/* The server window. Plugin loggers add "[PluginName] " in front. */
class MainLogger implements \AttachableLogger {
    protected static $logger = null;
    protected string $prefix = '';
    protected bool $debug = false;

    public function __construct(string $prefix = '') {
        $this->prefix = $prefix;
        if (static::$logger === null) static::$logger = $this;
    }

    public static function getLogger() { return static::$logger ?? new MainLogger(); }

    public function emergency($message) { Bridge::log(3, $this->prefix . $message); }
    public function alert($message) { Bridge::log(3, $this->prefix . $message); }
    public function critical($message) { Bridge::log(3, $this->prefix . $message); }
    public function error($message) { Bridge::log(3, $this->prefix . $message); }
    public function warning($message) { Bridge::log(2, $this->prefix . $message); }
    public function notice($message) { Bridge::log(0, $this->prefix . $message); }
    public function info($message) { Bridge::log(0, $this->prefix . $message); }
    public function debug($message) { if ($this->debug) Bridge::log(0, $this->prefix . '[debug] ' . $message); }
    public function setLogDebug($on) { $this->debug = (bool) $on; }

    public function log($level, $message) {
        switch ($level) {
            case \LogLevel::EMERGENCY: case \LogLevel::ALERT: case \LogLevel::CRITICAL: case \LogLevel::ERROR:
                $this->error($message); break;
            case \LogLevel::WARNING: $this->warning($message); break;
            case \LogLevel::DEBUG: $this->debug($message); break;
            default: $this->info($message);
        }
    }

    public function logException(\Throwable $e, $trace = null) { $this->error(Bridge::describe($e)); }

    public function addAttachment($attachment) {}
    public function removeAttachment($attachment) {}
    public function removeAttachments() {}
    public function getAttachments() { return []; }
}
