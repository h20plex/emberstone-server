<?php
namespace pocketmine\permission;

use emberstone\Bridge;

/* banned-players.txt / banned-ips.txt ("name | reason"); changes go through the server's ban commands. */
class BanList {
    private $file;
    private $ip;

    public function __construct($file, bool $ip = false) { $this->file = $file; $this->ip = $ip; }

    public function getEntries() {
        $out = [];
        foreach (@file($this->file, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
            $line = trim($line);
            if ($line === '' || $line[0] === '#') continue;
            $parts = array_map('trim', explode('|', $line, 2));
            $out[strtolower($parts[0])] = $parts[1] ?? '';
        }
        return $out;
    }

    public function isEnabled() { return true; }
    public function setEnabled($flag) {}
    public function isBanned($name) { return isset($this->getEntries()[strtolower((string) $name)]); }
    public function addBan($target, $reason = null, $expires = null, $source = null) {
        Bridge::act('run', '', ($this->ip ? 'ban-ip ' : 'ban ') . $target . ($reason ? ' ' . $reason : ''));
    }
    public function remove($name) { Bridge::act('run', '', ($this->ip ? 'pardon-ip ' : 'pardon ') . $name); }
    public function load() {}
    public function save($flag = true) {}
}
