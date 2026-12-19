<?php
namespace pocketmine\command;

use pocketmine\plugin\Plugin;

/* A command from a plugin's plugin.yml. */
class PluginCommand extends Command implements PluginIdentifiableCommand {
    private $owningPlugin;
    private $executor;

    public function __construct($name, Plugin $owner) {
        parent::__construct($name);
        $this->owningPlugin = $owner;
        $this->executor = $owner;
        $this->usageMessage = "";
    }

    public function execute(CommandSender $sender, $commandLabel, array $args) {
        if (!$this->owningPlugin->isEnabled()) return false;
        if (!$this->testPermission($sender)) return false;
        $success = $this->executor->onCommand($sender, $this, $commandLabel, $args);
        if (!$success && $this->usageMessage !== "") $sender->sendMessage("Usage: " . $this->usageMessage);
        return $success;
    }

    public function getExecutor() { return $this->executor; }
    public function setExecutor(CommandExecutor $executor) { $this->executor = $executor; }
    public function getPlugin() { return $this->owningPlugin; }
}
