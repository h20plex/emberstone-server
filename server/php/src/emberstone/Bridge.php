<?php
/*
 * Messages to and from the server, one line each, fields split by tabs
 * (tab, new line and backslash inside a field are \t, \n, \\).
 *   A ...  an action for the server (no answer)
 *   ? ...  a question; the server answers with a V line
 *   R ...  our answer to the server's message
 */
namespace emberstone;

use pocketmine\Server;

final class Bridge {
    /** @var resource */ private static $in;
    /** @var resource */ private static $out;
    /** in a test-load child process: say nothing to the server */
    public static bool $silent = false;
    private static array $warned = [];

    public static function enc($s): string {
        return str_replace(["\\", "\t", "\n", "\r"], ["\\\\", "\\t", "\\n", ""], (string) $s);
    }

    public static function dec(string $s): string {
        return preg_replace_callback('/\\\\(.)/s', fn($m) => $m[1] === 't' ? "\t" : ($m[1] === 'n' ? "\n" : $m[1]), $s);
    }

    public static function send(array $fields): void {
        if (self::$silent) return;
        fwrite(self::$out, implode("\t", array_map([self::class, 'enc'], $fields)) . "\n");
    }

    public static function read(): ?array {
        $line = fgets(self::$in);
        if ($line === false) return null;
        return array_map([self::class, 'dec'], explode("\t", rtrim($line, "\r\n")));
    }

    public static function act(...$fields): void {
        self::send(array_merge(['A'], array_map('strval', $fields)));
    }

    /** @return string[] the values of the server's V answer */
    public static function ask(...$fields): array {
        if (self::$silent) return [];
        self::send(array_merge(['?'], array_map('strval', $fields)));
        $r = self::read();
        if ($r === null) exit(0);
        $r = array_slice($r, 1);
        return $r === [''] ? [] : $r;
    }

    /** level: 0 normal, 1 good, 2 warning, 3 error */
    public static function log(int $level, string $text): void {
        /* anonymous classes' names hold a zero byte then the file: show "class@anonymous" */
        $text = preg_replace('/@anonymous\x00\S*/', '@anonymous', $text);
        $text = str_replace("\0", '', $text);
        foreach (explode("\n", \pocketmine\utils\TextFormat::clean($text)) as $line)
            if ($line !== '') self::act('log', $level, $line);
    }

    /** a PocketMine feature Emberstone doesn't have yet: said once, never fatal */
    public static function unsupported(string $what): void {
        if (isset(self::$warned[$what])) return;
        self::$warned[$what] = true;
        self::log(2, "[PocketMine] $what is not available in Emberstone yet (ignored)");
    }

    public static function short(string $file): string {
        $file = str_replace('\\', '/', preg_replace('#^phar://#', '', $file));   /* Windows paths use backslashes */
        $p = strpos($file, '/plugins/');
        return $p !== false ? substr($file, $p + 9) : basename($file);
    }

    public static function describe(\Throwable $e): string {
        return get_class($e) . ': ' . $e->getMessage() . ' (' . self::short($e->getFile()) . ':' . $e->getLine() . ')';
    }

    public static function run(): void {
        self::$in = STDIN;
        self::$out = STDOUT;
        /* a plugin's echo/print must not break the message lines: it goes to the log */
        ob_start(function ($buf) {
            if (!self::$silent) self::log(0, rtrim($buf, "\n"));
            return '';
        }, 1);
        set_error_handler(function ($no, $str, $file, $line) {
            if (!(error_reporting() & $no)) return false;
            if ($no & (E_DEPRECATED | E_USER_DEPRECATED | E_NOTICE | E_USER_NOTICE)) return true;
            self::log(2, "[PocketMine] PHP warning: $str (" . self::short($file) . ":$line)");
            return true;
        });
        register_shutdown_function(function () {
            $e = error_get_last();
            if ($e && ($e['type'] & (E_ERROR | E_PARSE | E_CORE_ERROR | E_COMPILE_ERROR)))
                self::log(3, "[PocketMine] PHP stopped: {$e['message']} (" . self::short($e['file']) . ":{$e['line']})");
        });

        while (($m = self::read()) !== null) {
            $r = ['1'];
            try {
                $r = self::handle($m);
            } catch (\Throwable $e) {
                self::log(3, '[PocketMine] ' . self::describe($e));
            }
            self::send(array_merge(['R'], array_map('strval', $r)));
            if ($m[0] === 'Q') break;
        }
    }

    private static function handle(array $m): array {
        switch ($m[0]) {
            case 'start':
                Server::ncBoot($m[1], $m[2], (int) $m[3], (int) $m[4], $m[5], $m[6]);
                return ['1'];
            case 'E': return Server::getInstance()->ncEvent($m[1], $m[2] ?? '', $m[3] ?? '');
            case 'X': return [Server::getInstance()->ncCommand($m[1], $m[2], $m[3] ?? '') ? '1' : '0'];
            case 'T': Server::getInstance()->ncTick(); return [];
            case 'L': return [Server::getInstance()->ncList()];
            case 'H': return [Server::getInstance()->ncHelp($m[1] ?? '')];
            case 'G': return [Server::getInstance()->ncGenerate($m[1], (int) ($m[2] ?? 0), $m[3] ?? '')];
            case 'Q': Server::getInstance()->ncShutdown(); return [];
        }
        return ['1'];
    }
}
