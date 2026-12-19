<?php
/*
 * A YAML reader/writer for plugin.yml and plugin config files (the PHP here
 * has no yaml extension). It follows YAML 1.1 like PHP's yaml extension did:
 * yes/no/on/off are booleans. Covers maps, lists, "- key: value" items,
 * quoted strings, [flow, lists], {flow: maps}, | and > text blocks, comments.
 */
namespace emberstone;

final class Yaml {
    private array $lines;
    private int $i = 0;

    private function __construct(array $lines) { $this->lines = $lines; }

    public static function parse(string $text) {
        $text = str_replace(["\r\n", "\r", "\t"], ["\n", "\n", "    "], $text);
        if (strncmp($text, "\xEF\xBB\xBF", 3) === 0) $text = substr($text, 3);
        $p = new self(explode("\n", $text));
        if (!$p->skip()) return null;
        $first = $p->lines[$p->i];
        $t = ltrim($first);
        if ($p->indent($first) === 0 && !self::isSeq($t) && self::keySplit($t) === null)
            return self::scalar(self::stripComment($t));   /* the whole file is one value */
        return $p->block($p->indent($first));
    }

    /* ---------------- reading ---------------- */

    private function indent(string $line): int { return strlen($line) - strlen(ltrim($line, ' ')); }

    private static function isSeq(string $t): bool { return $t === '-' || strncmp($t, '- ', 2) === 0; }

    /** moves to the next line with content; false at the end */
    private function skip(): bool {
        for (; $this->i < count($this->lines); $this->i++) {
            $t = trim($this->lines[$this->i]);
            if ($t === '' || $t[0] === '#' || $t === '---' || $t === '...' || strncmp($t, '%', 1) === 0) continue;
            if (strncmp($t, '--- ', 4) === 0) { $this->lines[$this->i] = substr($t, 4); }
            return true;
        }
        return false;
    }

    private function block(int $indent) {
        if (!$this->skip()) return null;
        return self::isSeq(ltrim($this->lines[$this->i])) ? $this->seq($indent) : $this->map($indent);
    }

    private function seq(int $indent): array {
        $out = [];
        while ($this->skip()) {
            $line = $this->lines[$this->i];
            $t = ltrim($line);
            if ($this->indent($line) !== $indent || !self::isSeq($t)) break;
            $rest = ltrim(substr($t, 1));
            if ($rest === '' || $rest[0] === '#') {
                $this->i++;
                $out[] = $this->child($indent);
            } elseif ($rest[0] !== '"' && $rest[0] !== "'" && $rest[0] !== '[' && $rest[0] !== '{' && self::keySplit($rest) !== null) {
                /* "- key: value": the item is a map starting on this line */
                $col = $indent + (strlen($t) - strlen($rest));
                $this->lines[$this->i] = str_repeat(' ', $col) . $rest;
                $out[] = $this->map($col);
            } else {
                $this->i++;
                $out[] = $this->value($rest, $indent);
            }
        }
        return $out;
    }

    private function map(int $indent): array {
        $out = [];
        while ($this->skip()) {
            $line = $this->lines[$this->i];
            $t = ltrim($line);
            if ($this->indent($line) !== $indent || self::isSeq($t)) break;
            $kv = self::keySplit($t);
            $this->i++;
            if ($kv === null) continue;   /* not "key: value": skip the line */
            [$key, $rest] = $kv;
            if ($rest === '' || $rest[0] === '#') {
                /* the value is on the next lines; a list may sit at the key's own indent */
                if ($this->skip()) {
                    $next = $this->lines[$this->i];
                    if ($this->indent($next) === $indent && self::isSeq(ltrim($next))) { $out[$key] = $this->seq($indent); continue; }
                }
                $out[$key] = $this->child($indent);
            } else {
                $out[$key] = $this->value($rest, $indent);
            }
        }
        return $out;
    }

    /** the block under a key or "-" (deeper than $indent), or null */
    private function child(int $indent) {
        if (!$this->skip()) return null;
        $n = $this->indent($this->lines[$this->i]);
        return $n > $indent ? $this->block($n) : null;
    }

    private function value(string $rest, int $indent) {
        $rest = self::stripComment($rest);
        if ($rest !== '' && ($rest[0] === '|' || $rest[0] === '>')) return $this->text($rest[0] === '>', $rest, $indent);
        if ($rest !== '' && ($rest[0] === '[' || $rest[0] === '{')) {
            /* a flow list/map may go on over several lines */
            while (!self::balanced($rest) && $this->i < count($this->lines)) $rest .= ' ' . trim(self::stripComment($this->lines[$this->i++]));
        }
        return self::scalar($rest);
    }

    private function text(bool $fold, string $head, int $indent): string {
        $keep = strpos($head, '+') !== false;
        $strip = strpos($head, '-') !== false;
        $lines = [];
        $base = null;
        for (; $this->i < count($this->lines); $this->i++) {
            $line = $this->lines[$this->i];
            if (trim($line) === '') { $lines[] = ''; continue; }
            $n = $this->indent($line);
            if ($n <= $indent) break;
            if ($base === null) $base = $n;
            if ($n < $base) break;
            $lines[] = substr($line, $base);
        }
        $trailing = 0;
        while ($lines && end($lines) === '') { array_pop($lines); $trailing++; }
        if ($fold) {
            $s = '';
            foreach ($lines as $k => $l) $s .= ($k === 0 ? '' : ($l === '' || $lines[$k - 1] === '' ? "\n" : ' ')) . $l;
        } else {
            $s = implode("\n", $lines);
        }
        if ($strip) return $s;
        return $s . "\n" . ($keep ? str_repeat("\n", $trailing) : '');
    }

    private static function balanced(string $s): bool {
        $depth = 0; $q = null;
        for ($k = 0, $n = strlen($s); $k < $n; $k++) {
            $c = $s[$k];
            if ($q !== null) { if ($c === '\\' && $q === '"') $k++; elseif ($c === $q) $q = null; continue; }
            if ($c === '"' || $c === "'") $q = $c;
            elseif ($c === '[' || $c === '{') $depth++;
            elseif ($c === ']' || $c === '}') $depth--;
        }
        return $depth <= 0;
    }

    /** "key: rest" -> [key, rest]; null if the line isn't a key */
    private static function keySplit(string $t): ?array {
        if ($t === '') return null;
        if ($t[0] === '"' || $t[0] === "'") {
            $end = self::quoteEnd($t, 0);
            if ($end === null) return null;
            $after = ltrim(substr($t, $end + 1));
            if ($after === '' || $after[0] !== ':') return null;
            return [self::scalar(substr($t, 0, $end + 1)), ltrim(substr($after, 1))];
        }
        if (!preg_match('/^(.*?):(?:\s|$)/', $t, $m) || $m[1] === '' || $m[1][0] === '#') return null;
        $key = rtrim($m[1]);
        if (strpos($key, ' #') !== false) return null;
        $v = self::scalar($key);
        if (is_bool($v) || $v === null) $v = $key;   /* "yes:" stays the text "yes" as a key */
        if (is_float($v)) $v = $key;
        return [$v, ltrim(substr($t, strlen($m[0])))];
    }

    private static function quoteEnd(string $s, int $start): ?int {
        $q = $s[$start];
        for ($k = $start + 1, $n = strlen($s); $k < $n; $k++) {
            if ($q === '"' && $s[$k] === '\\') { $k++; continue; }
            if ($s[$k] === $q) {
                if ($q === "'" && $k + 1 < $n && $s[$k + 1] === "'") { $k++; continue; }
                return $k;
            }
        }
        return null;
    }

    private static function stripComment(string $s): string {
        $s = trim($s);
        if ($s === '') return '';
        if ($s[0] === '#') return '';
        $q = null;
        for ($k = 0, $n = strlen($s); $k < $n; $k++) {
            $c = $s[$k];
            if ($q !== null) {
                if ($q === '"' && $c === '\\') { $k++; continue; }
                if ($c === $q) $q = null;
                continue;
            }
            if (($c === '"' || $c === "'") && ($k === 0 || strpos(" [{,:", $s[$k - 1]) !== false)) $q = $c;
            elseif ($c === '#' && $k > 0 && ($s[$k - 1] === ' ')) return rtrim(substr($s, 0, $k));
        }
        return $s;
    }

    public static function scalar(string $s) {
        $s = trim($s);
        if ($s === '' || $s === '~' || strcasecmp($s, 'null') === 0) return null;
        $c = $s[0];
        if ($c === '"' || $c === "'") {
            $end = self::quoteEnd($s, 0);
            $body = substr($s, 1, ($end ?? strlen($s)) - 1);
            if ($c === "'") return str_replace("''", "'", $body);
            return preg_replace_callback('/\\\\(u[0-9a-fA-F]{4}|x[0-9a-fA-F]{2}|.)/s', function ($m) {
                $e = $m[1];
                if ($e[0] === 'u') return mb_chr(hexdec(substr($e, 1)), 'UTF-8');
                if ($e[0] === 'x') return chr(hexdec(substr($e, 1)));
                return ['n' => "\n", 't' => "\t", 'r' => "\r", '0' => "\0", 'e' => "\e", '"' => '"', '\\' => '\\', '/' => '/', ' ' => ' '][$e] ?? $e;
            }, $body);
        }
        if ($c === '[' || $c === '{') {
            $k = 0;
            return self::flow($s, $k);
        }
        $l = strtolower($s);
        if (in_array($l, ['true', 'yes', 'on', 'y'], true)) return true;
        if (in_array($l, ['false', 'no', 'off', 'n'], true)) return false;
        if (preg_match('/^[-+]?(0|[1-9][0-9_]*)$/', $s)) {
            $n = str_replace('_', '', $s);
            return (abs((float) $n) < PHP_INT_MAX) ? (int) $n : (float) $n;
        }
        if (preg_match('/^0x[0-9a-fA-F]+$/', $s)) return hexdec($s);
        if (preg_match('/^0o?[0-7]+$/', $s)) return octdec(ltrim(substr($s, 1), 'o'));
        if (preg_match('/^[-+]?(\d[\d_]*\.\d*|\.\d+|\d[\d_]*)([eE][-+]?\d+)?$/', $s)) return (float) str_replace('_', '', $s);
        if (preg_match('/^[-+]?\.(inf|Inf|INF)$/', $s)) return $s[0] === '-' ? -INF : INF;
        if (preg_match('/^\.(nan|NaN|NAN)$/', $s)) return NAN;
        return $s;
    }

    /** [a, b, {c: d}] and {a: 1, b: [2]} */
    private static function flow(string $s, int &$k) {
        $n = strlen($s);
        $ws = function () use ($s, &$k, $n) { while ($k < $n && ($s[$k] === ' ' || $s[$k] === "\n")) $k++; };
        $ws();
        if ($k >= $n) return null;
        $open = $s[$k];
        if ($open === '[' || $open === '{') {
            $close = $open === '[' ? ']' : '}';
            $out = [];
            $k++;
            for (;;) {
                $ws();
                if ($k >= $n) break;
                if ($s[$k] === $close) { $k++; break; }
                if ($s[$k] === ',') { $k++; continue; }
                if ($open === '[') {
                    $out[] = self::flow($s, $k);
                } else {
                    $key = self::flowToken($s, $k, true);
                    $ws();
                    if ($k < $n && $s[$k] === ':') { $k++; $out[is_scalar($key) && !is_bool($key) ? $key : (string) $key] = self::flow($s, $k); }
                    else $out[$key] = null;
                }
            }
            return $out;
        }
        return self::flowToken($s, $k, false);
    }

    private static function flowToken(string $s, int &$k, bool $isKey) {
        $n = strlen($s);
        while ($k < $n && $s[$k] === ' ') $k++;
        if ($k < $n && ($s[$k] === '"' || $s[$k] === "'")) {
            $end = self::quoteEnd($s, $k) ?? $n - 1;
            $v = self::scalar(substr($s, $k, $end - $k + 1));
            $k = $end + 1;
            return $v;
        }
        if ($k < $n && ($s[$k] === '[' || $s[$k] === '{')) return self::flow($s, $k);
        $start = $k;
        while ($k < $n && strpos(',]}', $s[$k]) === false && !($s[$k] === ':' && ($k + 1 >= $n || strpos(' ,]}', $s[$k + 1]) !== false))) $k++;
        $raw = trim(substr($s, $start, $k - $start));
        return $isKey ? $raw : self::scalar($raw);
    }

    /* ---------------- writing ---------------- */

    public static function emit($data): string {
        if (!is_array($data)) return "--- " . self::emitScalar($data) . "\n...\n";
        if ($data === []) return "--- []\n...\n";
        return "---\n" . self::emitBlock($data, 0) . "...\n";
    }

    private static function emitBlock(array $data, int $indent): string {
        $pad = str_repeat(' ', $indent);
        $out = '';
        $list = array_is_list($data);
        foreach ($data as $k => $v) {
            $head = $list ? $pad . '-' : $pad . self::emitKey($k) . ':';
            if (is_object($v)) $v = (array) $v;
            if (is_array($v) && $v !== []) {
                $out .= $head . "\n" . self::emitBlock($v, $indent + 2);
            } else {
                $out .= $head . ' ' . (is_array($v) ? '[]' : self::emitScalar($v)) . "\n";
            }
        }
        return $out;
    }

    private static function emitKey($k): string {
        if (is_int($k)) return (string) $k;
        return self::needsQuotes((string) $k) ? self::quote((string) $k) : (string) $k;
    }

    private static function emitScalar($v): string {
        if ($v === null) return '~';
        if ($v === true) return 'true';
        if ($v === false) return 'false';
        if (is_int($v)) return (string) $v;
        if (is_float($v)) {
            if (is_nan($v)) return '.nan';
            if (is_infinite($v)) return $v > 0 ? '.inf' : '-.inf';
            $s = (string) $v;
            return preg_match('/[.eE]/', $s) ? $s : $s . '.0';
        }
        $s = (string) $v;
        return self::needsQuotes($s) ? self::quote($s) : $s;
    }

    private static function needsQuotes(string $s): bool {
        if ($s === '' || trim($s) !== $s) return true;
        if (!is_string(self::scalar($s))) return true;   /* would read back as a number, bool or null */
        if (strpbrk($s[0], "-?:,[]{}#&*!|>'\"%@`") !== false) return true;
        return strpos($s, ': ') !== false || strpos($s, ' #') !== false || substr($s, -1) === ':' || preg_match('/[\x00-\x1f]/', $s);
    }

    private static function quote(string $s): string {
        return '"' . str_replace(['\\', '"', "\n", "\t", "\r"], ['\\\\', '\\"', '\\n', '\\t', '\\r'], $s) . '"';
    }
}
