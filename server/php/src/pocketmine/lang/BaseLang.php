<?php
namespace pocketmine\lang;

/* The server's language. Emberstone's messages are English; plugins ask for the name or code
   (EconomyAPI picks its own message file from it) and may translate a message key. */
class BaseLang {
    const FALLBACK_LANGUAGE = "eng";
    protected $langName;

    public function __construct($lang = self::FALLBACK_LANGUAGE, $path = null, $fallback = self::FALLBACK_LANGUAGE) {
        $this->langName = strtolower((string) $lang);
    }
    public function getName() { return "English"; }
    public function getLang() { return $this->langName; }
    public function get($id) { return $id; }
    public function translateString($str, array $params = [], $onlyPrefix = null) {
        foreach ($params as $i => $p) $str = str_replace("{%$i}", (string) $p, $str);
        return $str;
    }
    public function translate($c) { return is_object($c) && method_exists($c, 'getText') ? $c->getText() : (string) $c; }
}
