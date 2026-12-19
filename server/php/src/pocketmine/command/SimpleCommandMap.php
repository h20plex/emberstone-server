<?php
namespace pocketmine\command;

use emberstone\Bridge;
use pocketmine\Server;

/*
 * Plugin commands. Each one is also told to the server, so players can use
 * it in chat and it shows in help. Commands that aren't from PocketMine
 * plugins (the server's own and Lua plugins') run on the server.
 */
class SimpleCommandMap implements CommandMap {
    /** @var Command[] lower-case label => command */
    protected $knownCommands = [];
    private $serverLoaded = false;
    /* PocketMine's own command names: a plugin gets these only the PocketMine way (setLabel + unregister).
       The server's other commands (/world, /pvp...) PocketMine didn't have, so a plugin's command of that name wins. */
    const POCKETMINE_NAMES = ['version', 'ver', 'about', 'plugins', 'pl', 'seed', 'help', '?', 'stop', 'tell', 'w', 'msg',
        'defaultgamemode', 'ban', 'ban-ip', 'banlist', 'pardon', 'pardon-ip', 'say', 'me', 'list', 'difficulty', 'kick',
        'op', 'deop', 'whitelist', 'save-on', 'save-off', 'save-all', 'give', 'effect', 'enchant', 'particle', 'gamemode',
        'kill', 'suicide', 'spawnpoint', 'setworldspawn', 'tp', 'teleport', 'time', 'timings', 'reload', 'status'];

    /* the server's own commands, as PocketMine's map has its own */
    private function loadServerCommands() {
        if ($this->serverLoaded) return;
        $this->serverLoaded = true;
        $f = Bridge::ask('servercmds');
        for ($i = 0; $i + 3 < count($f); $i += 4) {
            $aliases = $f[$i + 1] === '' ? [] : explode(' ', $f[$i + 1]);
            $c = new \emberstone\ServerCommand($f[$i], $f[$i + 3], $f[$i + 2], $aliases);
            $c->setPermission('emberstone.command.' . $f[$i]);
            foreach (array_merge([$f[$i]], $aliases) as $label)
                if (!isset($this->knownCommands[strtolower($label)])) $this->knownCommands[strtolower($label)] = $c;
            $c->register($this);
        }
    }

    public function registerAll($fallbackPrefix, array $commands) {
        foreach ($commands as $command) $this->register($fallbackPrefix, $command);
    }

    public function register($fallbackPrefix, Command $command, $label = null) {
        $this->loadServerCommands();
        $label = strtolower(trim($label ?? $command->getName()));
        $registered = $this->add($label, $command, false);
        foreach ($command->getAliases() as $alias) $this->add(strtolower($alias), $command, true);
        $command->register($this);
        return $registered;
    }

    private function add(string $label, Command $command, bool $alias): bool {
        if ($label === '' || strpos($label, ' ') !== false) return false;
        $takeOver = 0;
        if (isset($this->knownCommands[$label])) {
            $old = $this->knownCommands[$label];
            /* as PocketMine: the name is free once its command was renamed away (setLabel + unregister) */
            $free = !$old->isRegistered() || (strtolower((string) $old->getLabel()) !== $label && !in_array($label, array_map('strtolower', $old->getAliases()), true))
                || ($old instanceof \emberstone\ServerCommand && !in_array($label, self::POCKETMINE_NAMES, true));
            if (!$free) {
                if ($alias) return false;
                if ($old instanceof \emberstone\ServerCommand) Bridge::log(2, "[PocketMine] /$label is the server's own command; the plugin's isn't used");
                else Bridge::log(2, "[PocketMine] Two plugins use /$label; the first one keeps it");
                return false;
            }
            $takeOver = $old instanceof \emberstone\ServerCommand ? 1 : 0;
        }
        $this->knownCommands[$label] = $command;
        $opOnly = !Server::getInstance()->getPluginManager()->commandForEveryone($command);
        Bridge::act('cmd', $label, $opOnly ? 1 : 0, $alias ? "same as /" . $command->getName() : $command->getDescription(), $command->getUsage(), $takeOver);
        return true;
    }

    public function dispatch(CommandSender $sender, $commandLine) {
        $args = array_values(array_filter(explode(" ", trim((string) $commandLine)), fn($a) => $a !== ''));
        if (!$args) return false;
        $label = strtolower(array_shift($args));
        if (isset($this->knownCommands[$label]) && !$this->knownCommands[$label] instanceof \emberstone\ServerCommand) {
            $target = $this->knownCommands[$label];
            try {
                $target->execute($sender, $label, $args);
            } catch (\Throwable $e) {
                $sender->sendMessage("An error happened while running that command.");
                Bridge::log(3, "[PocketMine] /$label: " . Bridge::describe($e));
            }
            return true;
        }
        /* the server's own command, or a Lua plugin's: run it on the server */
        Bridge::act('run', $sender instanceof \pocketmine\Player ? $sender->getName() : '', ltrim(trim((string) $commandLine), '/'));
        return true;
    }

    public function clearCommands() { $this->knownCommands = []; }
    public function getCommand($name) { $this->loadServerCommands(); return $this->knownCommands[strtolower($name)] ?? null; }
    public function getCommands() { $this->loadServerCommands(); return $this->knownCommands; }
    public function unregister(Command $command) {
        foreach ($this->knownCommands as $k => $c) if ($c === $command) unset($this->knownCommands[$k]);
        return true;
    }
}
