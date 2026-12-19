<?php
namespace pocketmine\permission;

class Permission {
    const DEFAULT_OP = "op";
    const DEFAULT_NOT_OP = "notop";
    const DEFAULT_TRUE = "true";
    const DEFAULT_FALSE = "false";

    public static $DEFAULT_PERMISSION = self::DEFAULT_OP;

    private $name;
    private $description;
    private $children = [];
    private $defaultValue;

    public static function getByName($value) {
        if (is_bool($value)) return $value ? self::DEFAULT_TRUE : self::DEFAULT_FALSE;
        switch (strtolower((string) $value)) {
            case "op": case "isop": case "operator": case "isoperator": case "admin": case "isadmin":
                return self::DEFAULT_OP;
            case "!op": case "notop": case "!operator": case "notoperator": case "!admin": case "notadmin":
                return self::DEFAULT_NOT_OP;
            case "true": return self::DEFAULT_TRUE;
            default: return self::DEFAULT_FALSE;
        }
    }

    public function __construct($name, $description = null, $defaultValue = null, array $children = []) {
        $this->name = $name;
        $this->description = $description ?? "";
        $this->defaultValue = $defaultValue ?? self::$DEFAULT_PERMISSION;
        $this->children = $children;
    }

    public function getName() { return $this->name; }
    public function &getChildren() { return $this->children; }
    public function getDefault() { return $this->defaultValue; }
    public function setDefault($value) { $this->defaultValue = $value; }
    public function getDescription() { return $this->description; }
    public function setDescription($value) { $this->description = $value; }
    public function getPermissibles() { return []; }
    public function recalculatePermissibles() {}
    public function addParent($name, $value) {}

    /** does someone with op = $op have it by default? */
    public function allows(bool $op): bool {
        switch ($this->defaultValue) {
            case self::DEFAULT_TRUE: return true;
            case self::DEFAULT_OP: return $op;
            case self::DEFAULT_NOT_OP: return !$op;
        }
        return false;
    }

    /** plugin.yml "permissions:" -> Permission[] */
    public static function loadPermissions(array $data, $default = self::DEFAULT_OP) {
        $result = [];
        foreach ($data as $key => $entry) $result[] = self::loadPermission($key, is_array($entry) ? $entry : [], $default, $result);
        return $result;
    }

    public static function loadPermission($name, array $data, $default = self::DEFAULT_OP, &$output = []) {
        $desc = $data["description"] ?? null;
        if (isset($data["default"])) $default = self::getByName($data["default"]);
        $children = [];
        if (isset($data["children"]) && is_array($data["children"])) {
            foreach ($data["children"] as $k => $v) {
                if (is_array($v)) $output[] = self::loadPermission($k, $v, $default, $output);
                $children[$k] = true;
            }
        }
        return new Permission($name, $desc, $default, $children);
    }
}
