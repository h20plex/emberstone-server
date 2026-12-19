<?php
namespace pocketmine\plugin;

use pocketmine\command\Command;
use pocketmine\command\CommandSender;
use pocketmine\command\PluginCommand;
use pocketmine\Server;
use pocketmine\utils\Config;

abstract class PluginBase implements Plugin {
    private $loader;
    private $server;
    private $isEnabled = false;
    private $initialized = false;
    private $description;
    private $dataFolder;
    private $config;
    private $configFile;
    private $file;
    private $logger;

    public function onLoad() {}
    public function onEnable() {}
    public function onDisable() {}

    /** called by Emberstone right after the plugin object is made */
    final public function ncInit($loader, Server $server, PluginDescription $description, $dataFolder, $file) {
        if ($this->initialized) return;
        $this->initialized = true;
        $this->loader = $loader;
        $this->server = $server;
        $this->description = $description;
        $this->dataFolder = rtrim($dataFolder, "\\/") . "/";
        $this->file = rtrim($file, "\\/") . "/";
        $this->configFile = $this->dataFolder . "config.yml";
        $this->logger = new PluginLogger($this);
    }

    final public function isInitialized() { return $this->initialized; }
    final public function isEnabled() { return $this->isEnabled === true; }
    final public function isDisabled() { return $this->isEnabled === false; }

    final public function setEnabled($boolean = true) {
        if ($this->isEnabled !== $boolean) {
            $this->isEnabled = $boolean;
            if ($boolean) $this->onEnable(); else $this->onDisable();
        }
    }

    final public function getDataFolder() { return $this->dataFolder; }
    final public function getDescription() { return $this->description; }
    public function getLogger() { return $this->logger; }
    final public function getServer() { return $this->server; }
    final public function getName() { return $this->description->getName(); }
    final public function getFullName() { return $this->description->getFullName(); }
    protected function getFile() { return $this->file; }
    public function getPluginLoader() { return $this->loader; }
    protected function isPhar() { return strpos($this->file, "phar://") === 0; }

    public function getCommand($name) {
        foreach ([$name, strtolower($this->getName()) . ":" . $name] as $label) {
            $command = $this->getServer()->getPluginCommand($label);
            if ($command instanceof PluginCommand && $command->getPlugin() === $this) return $command;
        }
        return null;
    }

    public function onCommand(CommandSender $sender, Command $command, $label, array $args) { return false; }

    public function getResource($filename) {
        $filename = rtrim(str_replace("\\", "/", $filename), "/");
        $path = $this->file . "resources/" . $filename;
        return file_exists($path) ? fopen($path, "rb") : null;
    }

    public function saveResource($filename, $replace = false) {
        if (trim($filename) === "") return false;
        if (($resource = $this->getResource($filename)) === null) return false;
        $out = $this->dataFolder . $filename;
        if (!file_exists(dirname($out))) mkdir(dirname($out), 0755, true);
        if (file_exists($out) && $replace !== true) { fclose($resource); return false; }
        $fp = fopen($out, "wb");
        $ret = stream_copy_to_stream($resource, $fp) > 0;
        fclose($fp);
        fclose($resource);
        return $ret;
    }

    public function getResources() {
        $resources = [];
        $dir = $this->file . "resources/";
        if (is_dir($dir)) {
            $it = new \RecursiveIteratorIterator(new \RecursiveDirectoryIterator($dir, \FilesystemIterator::SKIP_DOTS));
            foreach ($it as $file) $resources[] = $file;
        }
        return $resources;
    }

    public function getConfig() {
        if (!isset($this->config)) $this->reloadConfig();
        return $this->config;
    }

    public function saveConfig() {
        if ($this->getConfig()->save() === false) $this->getLogger()->critical("Could not save config to " . $this->configFile);
    }

    public function saveDefaultConfig() {
        if (!file_exists($this->configFile)) $this->saveResource("config.yml", false);
    }

    public function reloadConfig() {
        $this->config = new Config($this->configFile);
        if (($configStream = $this->getResource("config.yml")) !== null) {
            $defaults = \emberstone\Yaml::parse(Config::fixYAMLIndexes(stream_get_contents($configStream)));
            if (is_array($defaults)) $this->config->setDefaults($defaults);
            fclose($configStream);
        }
    }
}
