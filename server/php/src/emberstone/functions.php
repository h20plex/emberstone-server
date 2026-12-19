<?php
/* Global functions and classes old PocketMine plugins expect to exist. */

namespace {
    if (!function_exists('yaml_parse')) {
        function yaml_parse($input, $pos = 0, &$ndocs = null, $callbacks = []) {
            return \emberstone\Yaml::parse((string) $input);
        }
    }
    if (!function_exists('yaml_parse_file')) {
        function yaml_parse_file($file, $pos = 0, &$ndocs = null, $callbacks = []) {
            $s = @file_get_contents($file);
            return $s === false ? false : \emberstone\Yaml::parse($s);
        }
    }
    if (!function_exists('yaml_emit')) {
        function yaml_emit($data, $encoding = 0, $linebreak = 0, $callbacks = []) {
            return \emberstone\Yaml::emit($data);
        }
    }
    if (!function_exists('yaml_emit_file')) {
        function yaml_emit_file($file, $data, $encoding = 0, $linebreak = 0, $callbacks = []) {
            return file_put_contents($file, \emberstone\Yaml::emit($data)) !== false;
        }
    }

    if (!class_exists('LogLevel', false)) {
        class LogLevel {
            const EMERGENCY = 'emergency';
            const ALERT = 'alert';
            const CRITICAL = 'critical';
            const ERROR = 'error';
            const WARNING = 'warning';
            const NOTICE = 'notice';
            const INFO = 'info';
            const DEBUG = 'debug';
        }
    }
    if (!interface_exists('Logger', false)) {
        interface Logger {
            public function emergency($message);
            public function alert($message);
            public function critical($message);
            public function error($message);
            public function warning($message);
            public function notice($message);
            public function info($message);
            public function debug($message);
            public function log($level, $message);
        }
    }
    if (!interface_exists('AttachableLogger', false)) {
        interface AttachableLogger extends Logger {}
    }
}

/* PHP 5/7 behaviour old plugins rely on (see Compat.php) */
namespace emberstone {
    /** count()/sizeof() as PHP 7 did it: 0 for null, 1 for anything that isn't a list */
    function compat_count($value, $mode = COUNT_NORMAL) {
        if (is_array($value) || $value instanceof \Countable) return \count($value, $mode);
        return $value === null ? 0 : 1;
    }

    /** `@f(...)` on a built-in function: PHP 5 gave a hidden warning and null when an argument had the wrong type,
        PHP 8 stops the plugin; now it answers null again */
    function compat_quiet(string $f, ...$args) {
        try { return @$f(...$args); }
        catch (\TypeError | \ValueError | \ArgumentCountError $e) { return null; }
    }

    /** `$x[] = $v` as PHP 5 did it: an empty string becomes a list first (PHP 7.1+ stops the plugin) */
    function compat_push(&$list, $value) {
        if ($list === "") $list = [];
        $list[] = $value;
        return $value;
    }

    /* Array functions given something that isn't a list: PHP 5 warned and gave null (false for the lookups)
       and the plugin went on; PHP 8 throws. The warning goes to the log once per function. */
    function compat_not_list($fn, $value) {
        static $told = [];
        if (!isset($told[$fn])) {
            $told[$fn] = true;
            trigger_error($fn . "() expects an array, " . get_debug_type($value) . " given (old PHP only warned; going on)", E_USER_WARNING);
        }
        return null;
    }
    function compat_array_push(&$list, ...$values) { return is_array($list) ? \array_push($list, ...$values) : compat_not_list('array_push', $list); }
    function compat_array_unshift(&$list, ...$values) { return is_array($list) ? \array_unshift($list, ...$values) : compat_not_list('array_unshift', $list); }
    function compat_array_pop(&$list) { return is_array($list) ? \array_pop($list) : compat_not_list('array_pop', $list); }
    function compat_array_shift(&$list) { return is_array($list) ? \array_shift($list) : compat_not_list('array_shift', $list); }
    function compat_in_array($needle, $list, $strict = false) {
        if (is_array($list)) return \in_array($needle, $list, (bool) $strict);
        compat_not_list('in_array', $list); return false;
    }
    function compat_array_search($needle, $list, $strict = false) {
        if (is_array($list)) return \array_search($needle, $list, (bool) $strict);
        compat_not_list('array_search', $list); return false;
    }
    function compat_array_key_exists($key, $list) {
        if (is_array($list)) return \array_key_exists($key ?? '', $list);
        if (is_object($list)) return property_exists($list, (string) $key);   /* PHP 5 looked at the object's fields */
        compat_not_list('array_key_exists', $list); return false;
    }
    function compat_array_keys($list, ...$rest) { return is_array($list) ? \array_keys($list, ...$rest) : compat_not_list('array_keys', $list); }
    function compat_array_values($list) { return is_array($list) ? \array_values($list) : compat_not_list('array_values', $list); }
    function compat_array_merge(...$lists) {
        foreach ($lists as $l) if (!is_array($l)) return compat_not_list('array_merge', $l);
        return \array_merge(...$lists);
    }

    /** implode()/join() also with the list first, as PHP 5/7 allowed */
    function compat_implode($a, $b = null) {
        if ($b === null) return \implode(is_array($a) ? $a : []);
        if (is_array($a) && !is_array($b)) return \implode((string) $b, $a);
        return \implode((string) $a, is_array($b) ? $b : []);
    }
}

namespace {
    /* removed in PHP 8.0 */
    if (!function_exists('each')) {
        function each(array &$array) {
            $key = key($array);
            if ($key === null) return false;
            $value = current($array);
            next($array);
            return [1 => $value, 'value' => $value, 0 => $key, 'key' => $key];
        }
    }
    if (!function_exists('create_function')) {
        function create_function($args, $code) {
            return eval('return function(' . $args . ') {' . $code . '};');
        }
    }
}
