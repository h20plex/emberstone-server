<?php
namespace pocketmine\utils;

use emberstone\Yaml;

/* PocketMine's config files: YAML, JSON, .properties, serialized, or one name per line. */
class Config {
    const DETECT = -1;
    const PROPERTIES = 0;
    const CNF = Config::PROPERTIES;
    const JSON = 1;
    const YAML = 2;
    const SERIALIZED = 4;
    const ENUM = 5;
    const ENUMERATION = Config::ENUM;

    public static $formats = [
        'properties' => Config::PROPERTIES, 'cnf' => Config::CNF, 'conf' => Config::CNF, 'config' => Config::CNF,
        'json' => Config::JSON, 'js' => Config::JSON, 'yml' => Config::YAML, 'yaml' => Config::YAML,
        'sl' => Config::SERIALIZED, 'serialize' => Config::SERIALIZED, 'txt' => Config::ENUM, 'list' => Config::ENUM, 'enum' => Config::ENUM,
    ];

    private $config = [];
    private $nestedCache = [];
    private $file;
    private $correct = false;
    private $type = Config::DETECT;

    public function __construct($file, $type = Config::DETECT, $default = [], &$correct = null) {
        $this->load($file, $type, $default);
        $correct = $this->correct;
    }

    public function reload() {
        $this->config = [];
        $this->nestedCache = [];
        $this->correct = false;
        $this->load($this->file, $this->type);
    }

    public static function fixYAMLIndexes($str) {
        return preg_replace("#^([ ]*)([a-zA-Z_]{1}[ ]*)\\:$#m", "$1\"$2\":", $str);
    }

    public function load($file, $type = Config::DETECT, $default = []) {
        $this->file = $file;
        $this->type = (int) $type;
        if ($this->type === Config::DETECT) {
            $ext = strtolower(pathinfo($file, PATHINFO_EXTENSION));
            $this->type = self::$formats[$ext] ?? Config::YAML;
        }
        if (!is_array($default)) $default = [];
        if (!file_exists($file)) {
            $this->config = $default;
            $this->save();
        } else {
            $content = (string) file_get_contents($file);
            switch ($this->type) {
                case Config::PROPERTIES: $this->config = $this->parseProperties($content); break;
                case Config::JSON: $this->config = json_decode($content, true); break;
                case Config::YAML: $this->config = Yaml::parse($content); break;
                case Config::SERIALIZED: $this->config = @unserialize($content); break;
                case Config::ENUM: $this->config = $this->parseList($content); break;
                default: $this->correct = false; return false;
            }
            if (!is_array($this->config)) $this->config = $default;
            if ($this->fillDefaults($default, $this->config) > 0) $this->save();
        }
        $this->correct = true;
        return true;
    }

    public function check() { return $this->correct; }

    public function save($async = false) {
        if (!$this->correct && file_exists((string) $this->file) && $this->type === Config::DETECT) return false;
        switch ($this->type) {
            case Config::PROPERTIES: $content = $this->writeProperties(); break;
            case Config::JSON: $content = json_encode($this->config, JSON_PRETTY_PRINT | JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE); break;
            case Config::SERIALIZED: $content = serialize($this->config); break;
            case Config::ENUM: $content = implode("\r\n", array_keys($this->config)); break;
            default: $content = Yaml::emit($this->config);
        }
        $dir = dirname((string) $this->file);
        if (!is_dir($dir)) @mkdir($dir, 0777, true);
        return @file_put_contents($this->file, $content) !== false;
    }

    public function __get($k) { return $this->get($k); }
    public function __set($k, $v) { $this->set($k, $v); }
    public function __isset($k) { return $this->exists($k); }
    public function __unset($k) { $this->remove($k); }

    public function setNested($key, $value) {
        $vars = explode('.', $key);
        $base = array_shift($vars);
        if (!isset($this->config[$base]) || !is_array($this->config[$base])) $this->config[$base] = [];
        $base = &$this->config[$base];
        while (count($vars) > 0) {
            $baseKey = array_shift($vars);
            if (!isset($base[$baseKey]) || !is_array($base[$baseKey])) $base[$baseKey] = [];
            $base = &$base[$baseKey];
        }
        $base = $value;
        $this->nestedCache = [];
    }

    public function getNested($key, $default = null) {
        if (array_key_exists($key, $this->nestedCache)) return $this->nestedCache[$key];
        $vars = explode('.', $key);
        $base = array_shift($vars);
        if (!isset($this->config[$base])) return $default;
        $base = $this->config[$base];
        while (count($vars) > 0) {
            $baseKey = array_shift($vars);
            if (is_array($base) && isset($base[$baseKey])) $base = $base[$baseKey];
            else return $default;
        }
        return $this->nestedCache[$key] = $base;
    }

    public function get($k, $default = false) {
        return ($this->correct && isset($this->config[$k])) ? $this->config[$k] : $default;
    }

    public function set($k, $v = true) {
        $this->config[$k] = $v;
        foreach ($this->nestedCache as $nestedKey => $nvalue)
            if (substr($nestedKey, 0, strlen($k) + 1) === ($k . '.')) unset($this->nestedCache[$nestedKey]);
    }

    public function setAll($v) { $this->config = is_array($v) ? $v : []; $this->nestedCache = []; }

    public function exists($k, $lowercase = false) {
        if ($lowercase) return isset(array_change_key_case($this->config, CASE_LOWER)[strtolower($k)]);
        return isset($this->config[$k]);
    }

    public function remove($k) { unset($this->config[$k]); $this->nestedCache = []; }

    public function getAll($keys = false) { return $keys ? array_keys($this->config) : $this->config; }

    public function setDefaults(array $defaults) { $this->fillDefaults($defaults, $this->config); }

    private function fillDefaults($default, &$data) {
        $changed = 0;
        foreach ($default as $k => $v) {
            if (is_array($v)) {
                if (!isset($data[$k]) || !is_array($data[$k])) $data[$k] = [];
                $changed += $this->fillDefaults($v, $data[$k]);
            } elseif (!isset($data[$k])) {
                $data[$k] = $v;
                ++$changed;
            }
        }
        return $changed;
    }

    private function parseList($content) {
        $out = [];
        foreach (explode("\n", trim(str_replace("\r\n", "\n", $content))) as $v) {
            $v = trim($v);
            if ($v === '') continue;
            $out[$v] = true;
        }
        return $out;
    }

    private function writeProperties() {
        $content = "#Properties Config file\r\n#" . date('D M j H:i:s T Y') . "\r\n";
        foreach ($this->config as $k => $v) {
            if (is_bool($v)) $v = $v ? 'on' : 'off';
            elseif (is_array($v)) $v = implode(';', $v);
            $content .= $k . '=' . $v . "\r\n";
        }
        return $content;
    }

    private function parseProperties($content) {
        $out = [];
        if (preg_match_all('/^\s*([a-zA-Z0-9\-_\.]+)[ \t]*=([^\r\n]*)/um', $content, $matches) > 0) {
            foreach ($matches[1] as $i => $k) {
                $v = trim($matches[2][$i]);
                switch (strtolower($v)) {
                    case 'on': case 'true': case 'yes': $v = true; break;
                    case 'off': case 'false': case 'no': $v = false; break;
                }
                $out[$k] = $v;
            }
        }
        return $out;
    }
}
