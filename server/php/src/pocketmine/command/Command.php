<?php
namespace pocketmine\command;

use pocketmine\Server;
use pocketmine\utils\TextFormat;

abstract class Command {
    private $name;
    private $nextLabel;
    private $label;
    private $aliases = [];
    private $activeAliases = [];
    private $commandMap = null;
    protected $description = "";
    protected $usageMessage;
    private $permission = null;
    private $permissionMessage = null;

    public function __construct($name, $description = "", $usageMessage = null, array $aliases = []) {
        $this->name = $name;
        $this->nextLabel = $name;
        $this->label = $name;
        $this->description = (string) $description;
        $this->usageMessage = $usageMessage === null ? "/" . $name : $usageMessage;
        $this->aliases = $aliases;
        $this->activeAliases = $aliases;
    }

    abstract public function execute(CommandSender $sender, $commandLabel, array $args);

    public function getName() { return $this->name; }
    public function getPermission() { return $this->permission; }
    public function setPermission($permission) { $this->permission = $permission; }

    public function testPermission(CommandSender $target) {
        if ($this->testPermissionSilent($target)) return true;
        $target->sendMessage($this->permissionMessage ?? TextFormat::RED . "You don't have permission to use this command.");
        return false;
    }

    public function testPermissionSilent(CommandSender $target) {
        if ($this->permission === null || $this->permission === "") return true;
        foreach (explode(";", $this->permission) as $permission)
            if ($target->hasPermission($permission)) return true;
        return false;
    }

    public function getLabel() { return $this->label; }
    public function setLabel($name) { $this->nextLabel = $name; if (!$this->isRegistered()) $this->label = $name; return true; }
    public function register(CommandMap $commandMap) { $this->commandMap = $commandMap; return true; }
    public function unregister(CommandMap $commandMap) { $this->commandMap = null; $this->label = $this->nextLabel; return true; }
    public function isRegistered() { return $this->commandMap !== null; }
    public function getAliases() { return $this->activeAliases; }
    public function setAliases(array $aliases) { $this->aliases = $aliases; if (!$this->isRegistered()) $this->activeAliases = $aliases; }
    public function getPermissionMessage() { return $this->permissionMessage; }
    public function setPermissionMessage($message) { $this->permissionMessage = $message; }
    public function getDescription() { return $this->description; }
    public function setDescription($description) { $this->description = $description; }
    public function getUsage() { return $this->usageMessage; }
    public function setUsage($usage) { $this->usageMessage = $usage; }

    public static function broadcastCommandMessage(CommandSender $source, $message, $sendToSource = true) {
        if (is_object($message) && method_exists($message, 'getText')) $message = $message->getText();
        if ($sendToSource) $source->sendMessage($message);
        \emberstone\Bridge::log(0, "[" . $source->getName() . ": " . $message . "]");
    }

    public function __toString() { return $this->name; }
}
