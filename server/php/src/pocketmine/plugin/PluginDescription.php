<?php
namespace pocketmine\plugin;

use pocketmine\permission\Permission;

/* What plugin.yml says about a plugin. */
class PluginDescription {
    private $name;
    private $main;
    private $api = [];
    private $depend = [];
    private $softDepend = [];
    private $loadBefore = [];
    private $version;
    private $commands = [];
    private $description = null;
    private $authors = [];
    private $website = null;
    private $prefix = null;
    private $order = PluginLoadOrder::POSTWORLD;
    private $permissions = [];
    private $srcNamespacePrefix = "";

    public function __construct($yamlString) {
        $this->loadMap(is_array($yamlString) ? $yamlString : (\emberstone\Yaml::parse((string) $yamlString) ?? []));
    }

    private function loadMap(array $plugin) {
        if (!isset($plugin["name"], $plugin["version"], $plugin["main"]))
            throw new PluginException("plugin.yml needs name, version and main");
        $this->name = preg_replace("[^A-Za-z0-9 _.-]", "", (string) $plugin["name"]);
        $this->name = str_replace(" ", "_", $this->name);
        $this->version = is_float($plugin["version"]) ? rtrim(sprintf("%.10F", $plugin["version"]), "0") : (string) $plugin["version"];
        if (substr($this->version, -1) === ".") $this->version .= "0";
        $this->main = (string) $plugin["main"];
        $this->api = array_map("strval", (array) ($plugin["api"] ?? []));
        if (strpos($this->main, "pocketmine\\") === 0) throw new PluginException("main class can't be in the pocketmine namespace");
        if (isset($plugin["commands"]) && is_array($plugin["commands"])) $this->commands = $plugin["commands"];
        foreach (["depend" => "depend", "softdepend" => "softDepend", "loadbefore" => "loadBefore"] as $k => $prop)
            if (isset($plugin[$k])) $this->$prop = array_map("strval", (array) $plugin[$k]);
        $this->website = $plugin["website"] ?? null;
        $this->description = $plugin["description"] ?? null;
        $this->prefix = $plugin["prefix"] ?? null;
        $this->srcNamespacePrefix = (string) ($plugin["src-namespace-prefix"] ?? "");
        if (isset($plugin["load"])) $this->order = strtoupper((string) $plugin["load"]) === "STARTUP" ? PluginLoadOrder::STARTUP : PluginLoadOrder::POSTWORLD;
        if (isset($plugin["author"])) foreach ((array) $plugin["author"] as $a) $this->authors[] = (string) $a;   /* one name or a list */
        if (isset($plugin["authors"])) foreach ((array) $plugin["authors"] as $a) $this->authors[] = (string) $a;
        if (isset($plugin["permissions"]) && is_array($plugin["permissions"])) $this->permissions = Permission::loadPermissions($plugin["permissions"]);
    }

    public function getFullName() { return $this->name . " v" . $this->version; }
    public function getCompatibleApis() { return $this->api; }
    public function getAuthors() { return $this->authors; }
    public function getPrefix() { return $this->prefix; }
    public function getCommands() { return $this->commands; }
    public function getDepend() { return $this->depend; }
    public function getDescription() { return $this->description; }
    public function getLoadBefore() { return $this->loadBefore; }
    public function getMain() { return $this->main; }
    public function getName() { return $this->name; }
    public function getOrder() { return $this->order; }
    public function getPermissions() { return $this->permissions; }
    public function getSoftDepend() { return $this->softDepend; }
    public function getVersion() { return $this->version; }
    public function getWebsite() { return $this->website; }
    public function getSrcNamespacePrefix() { return $this->srcNamespacePrefix; }
}
