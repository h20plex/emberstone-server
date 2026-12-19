<?php
namespace pocketmine\utils;

/* Chat colors and styles (the § codes MCPE understands). */
abstract class TextFormat {
    const ESCAPE = "\xc2\xa7";
    const BLACK = self::ESCAPE . "0";
    const DARK_BLUE = self::ESCAPE . "1";
    const DARK_GREEN = self::ESCAPE . "2";
    const DARK_AQUA = self::ESCAPE . "3";
    const DARK_RED = self::ESCAPE . "4";
    const DARK_PURPLE = self::ESCAPE . "5";
    const GOLD = self::ESCAPE . "6";
    const GRAY = self::ESCAPE . "7";
    const DARK_GRAY = self::ESCAPE . "8";
    const BLUE = self::ESCAPE . "9";
    const GREEN = self::ESCAPE . "a";
    const AQUA = self::ESCAPE . "b";
    const RED = self::ESCAPE . "c";
    const LIGHT_PURPLE = self::ESCAPE . "d";
    const YELLOW = self::ESCAPE . "e";
    const WHITE = self::ESCAPE . "f";
    const OBFUSCATED = self::ESCAPE . "k";
    const BOLD = self::ESCAPE . "l";
    const STRIKETHROUGH = self::ESCAPE . "m";
    const UNDERLINE = self::ESCAPE . "n";
    const ITALIC = self::ESCAPE . "o";
    const RESET = self::ESCAPE . "r";

    public static function tokenize($string) {
        return preg_split("/(" . self::ESCAPE . "[0123456789abcdefklmnor])/u", $string, -1, PREG_SPLIT_NO_EMPTY | PREG_SPLIT_DELIM_CAPTURE);
    }

    public static function clean($string, $removeFormat = true) {
        $string = (string) $string;
        if ($removeFormat) $string = preg_replace("/" . self::ESCAPE . "[0123456789abcdefklmnor]/u", "", $string);
        return str_replace("\x1b", "", $string);
    }

    /* "&a" style codes some plugins use in their configs */
    public static function colorize($string, $placeholder = "&") {
        return preg_replace('/' . preg_quote($placeholder, '/') . '([0-9a-fk-or])/u', self::ESCAPE . '$1', (string) $string);
    }

    public static function toANSI($string) { return self::clean($string); }
    public static function toHTML($string) { return htmlspecialchars(self::clean($string)); }
    public static function toJSON($string) { return json_encode(['text' => self::clean($string)]); }
}
