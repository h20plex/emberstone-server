<?php
namespace emberstone;

use pocketmine\command\CommandSender;
use pocketmine\command\defaults\VanillaCommand;

/*
 * One of the server's own commands (/gamemode, /tell...), in the command map
 * as on PocketMine: running it runs it on the server. A plugin can take its
 * name over the PocketMine way (setLabel, unregister, then its own command).
 */
class ServerCommand extends VanillaCommand {
    public function execute(CommandSender $sender, $commandLabel, array $args) {
        Bridge::act('run', $sender instanceof \pocketmine\Player ? $sender->getName() : '', trim($commandLabel . ' ' . implode(' ', $args)));
        return true;
    }
}
