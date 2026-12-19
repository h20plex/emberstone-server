<?php
namespace pocketmine\command;

use emberstone\Bridge;
use pocketmine\Server;

/* The server window. */
class ConsoleCommandSender implements CommandSender {
    public function sendMessage($message) {
        if (is_object($message) && method_exists($message, 'getText')) $message = $message->getText();
        Bridge::log(0, (string) $message);
    }
    public function getServer() { return Server::getInstance(); }
    public function getName() { return "CONSOLE"; }
    public function isOp() { return true; }
    public function setOp($value) {}
    public function isPermissionSet($name) { return true; }
    public function hasPermission($name) { return true; }
    public function addAttachment($plugin, $name = null, $value = null) { return null; }
    public function recalculatePermissions() {}
    public function getEffectivePermissions() { return []; }
    public function isPlayer() { return false; }
}
