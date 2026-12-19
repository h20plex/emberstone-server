<?php
namespace pocketmine;

use emberstone\Bridge;

class OfflinePlayer implements IPlayer {
    use \emberstone\Unsupported;

    private $name;

    public function __construct(Server $server, $name) { $this->name = $name; }

    public function isOnline() { return $this->getPlayer() !== null; }
    public function getName() { return $this->name; }
    public function getServer() { return Server::getInstance(); }
    public function isOp() { return (int) (Bridge::ask('op', $this->name)[0] ?? 0) > 0; }
    public function setOp($value) { Bridge::act('run', '', ($value ? 'op ' : 'deop ') . $this->name); }
    public function isBanned() { return Server::getInstance()->getNameBans()->isBanned($this->name); }
    public function setBanned($banned) {
        Bridge::act('run', '', ($banned ? 'ban ' : 'pardon ') . $this->name);
    }
    public function isWhitelisted() { return Server::getInstance()->isWhitelisted($this->name); }
    public function setWhitelisted($value) { Bridge::act('run', '', 'whitelist ' . ($value ? 'add ' : 'remove ') . $this->name); }
    public function getPlayer() { return Server::getInstance()->getPlayerExact($this->name); }
    public function getFirstPlayed() { return null; }
    public function getLastPlayed() { return null; }
    public function hasPlayedBefore() { return is_file(Server::getInstance()->getDataPath() . 'players/' . $this->name . '.json'); }
}
