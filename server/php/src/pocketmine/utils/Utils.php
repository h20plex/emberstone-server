<?php
namespace pocketmine\utils;

class Utils {
    public static $online = true;
    public static $os;

    public static function getOS($recalculate = false) { return 'linux'; }

    public static function getMachineUniqueId($extra = "") {
        return new UUIDish(md5('emberstone' . php_uname() . $extra));
    }

    public static function getIP($force = false) { return '0.0.0.0'; }

    public static function getURL($page, $timeout = 10, array $extraHeaders = []) {
        $ctx = stream_context_create(['http' => ['timeout' => $timeout, 'header' => implode("\r\n", $extraHeaders)]]);
        $r = @file_get_contents($page, false, $ctx);
        return $r === false ? false : $r;
    }

    public static function postURL($page, $args, $timeout = 10, array $extraHeaders = []) {
        $body = is_array($args) ? http_build_query($args) : (string) $args;
        $ctx = stream_context_create(['http' => ['method' => 'POST', 'timeout' => $timeout,
            'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $extraHeaders)), 'content' => $body]]);
        $r = @file_get_contents($page, false, $ctx);
        return $r === false ? false : $r;
    }

    public static function getRandomBytes($length = 16, $secure = true, $raw = true, $startEntropy = "", &$rounds = 0, &$drop = 0) {
        $b = random_bytes(max(1, (int) $length));
        return $raw ? $b : bin2hex($b);
    }

    /* UUID text (8-4-4-4-12) from 16 bytes, with the version digit set */
    public static function toUUID($data, $version = 2, $fixed = "8") {
        if (strlen($data) !== 16) $data = md5((string) $data, true);
        $hex = bin2hex($data);
        return substr($hex, 0, 8) . "-" . substr($hex, 8, 4) . "-" . hexdec($version) . substr($hex, 13, 3) . "-" . $fixed . substr($hex, 17, 3) . "-" . substr($hex, 20, 12);
    }
    public static function dataToUUID(...$params) { return self::toUUID(md5(implode($params), true), 3); }
    public static function randomUUID() { return self::toUUID(random_bytes(16), 4); }

    public static function hexdump($bin) { return bin2hex($bin); }
    public static function printable($str) { return preg_replace('#([^\x20-\x7E])#', '.', (string) $str); }
}

final class UUIDish {
    private string $hex;
    public function __construct(string $hex) { $this->hex = $hex; }
    public function toString() { return $this->hex; }
    public function __toString() { return $this->hex; }
}
