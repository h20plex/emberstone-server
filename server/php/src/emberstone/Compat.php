<?php
/*
 * Old PocketMine plugins were written for PHP 5 and 7. Today's PHP 8
 * refuses a few things those allowed, so a plugin that worked on
 * PocketMine would not even load. Each plugin file is fixed here while it
 * loads (the plugin's own files are never changed):
 *
 *   - `static $x` declared twice in one function (refused since PHP 8.3):
 *     the repeat is dropped (it never did anything)
 *   - `$text{0}` string offsets (removed in PHP 8.0): become `$text[0]`
 *   - `a ? b : c ? d : e` without brackets (refused since PHP 8.0): gets the
 *     brackets PHP 7 implied, `(a ? b : c) ? d : e`
 *   - count()/sizeof() of something that isn't a list: PHP 7 said 1 (0 for
 *     null), PHP 8 stops the plugin; now it answers like PHP 7
 *   - implode()/join() with the list first (removed in PHP 8.0)
 *   - `$x[] = v` on an empty string $x (PHP 5 made it a list): compat_push($x, v) does the same
 *   - `@f(...)` on a built-in function with an argument of the wrong type (PHP 5: hidden warning, PHP 8 stops the plugin)
 *   - NBT tags named Int / Float / String (refused as class names since PHP 7): become IntTag / FloatTag / StringTag
 *   - `$list[$player->getUniqueId()]`: an object as a key (PHP 5: warning, PHP 8 stops the plugin): the UUID's text
 *
 * A fixed copy is kept under .engine/php-compat/ and loaded instead;
 * __DIR__ and __FILE__ in it still name the plugin's real files.
 */
namespace emberstone;

final class Compat {
    private static ?string $cacheDir = null;
    /** what was fixed, per plugin file (for one log line each) */
    public static array $fixed = [];

    /* fresh each start: old copies of updated plugins don't pile up */
    public static function setCacheDir(string $dir): void {
        self::$cacheDir = rtrim($dir, '/') . '/';
        if (is_dir(self::$cacheDir)) {
            $it = new \RecursiveIteratorIterator(new \RecursiveDirectoryIterator(self::$cacheDir, \FilesystemIterator::SKIP_DOTS), \RecursiveIteratorIterator::CHILD_FIRST);
            foreach ($it as $f) $f->isDir() ? @rmdir((string) $f) : @unlink((string) $f);
        }
    }

    /** a helper process (Child.php): use the same folder, without clearing it */
    public static function useCacheDir(string $dir): void {
        self::$cacheDir = rtrim($dir, '/') . '/';
    }

    public static function cacheDir(): ?string {
        return self::$cacheDir;
    }

    /** the file PHP should load for this plugin file */
    public static function path(string $file): string {
        $src = @file_get_contents($file);
        if ($src === false) return $file;
        $notes = [];
        $out = self::fix($src, $file, $notes);
        if ($out === $src) return $file;
        $dir = self::$cacheDir ?? (sys_get_temp_dir() . '/emberstone-php-compat/');
        /* keep "/plugins/<name>/..." in the path so messages still name the plugin file */
        $rel = preg_replace('#^phar://#', '', $file);
        $p = strpos($rel, '/plugins/');
        $rel = $p !== false ? substr($rel, $p + 1) : basename($rel);
        /* the rules' own version is part of the name: a changed rule makes new copies */
        static $rules = null;
        if ($rules === null) $rules = md5((string) @filemtime(__FILE__) . (string) @filemtime(__DIR__ . '/functions.php'));
        $copy = $dir . md5($file . "\0" . $src . "\0" . $rules) . '/' . $rel;
        if (!is_file($copy)) {
            @mkdir(dirname($copy), 0777, true);
            file_put_contents($copy, $out);
        }
        /* count()/implode() alone is routine: only real fixes are worth a line */
        if ($notes && !Bridge::$silent && !isset(self::$fixed[$file]))
            Bridge::log(0, "[PocketMine] Fixed old PHP in " . Bridge::short($file) . ": " . implode(', ', array_keys($notes)));
        self::$fixed[$file] = $notes;
        return $copy;
    }

    public static function fix(string $src, string $file, array &$notes): string {
        $tokens = token_get_all($src);
        $n = count($tokens);
        $text = [];
        $id = [];
        foreach ($tokens as $i => $t) {
            if (is_array($t)) { $id[$i] = $t[0]; $text[$i] = $t[1]; }
            else { $id[$i] = $t; $text[$i] = $t; }
        }
        $pre = array_fill(0, $n, '');   /* text put before token i */
        $changed = false;

        $sig = function (int $i, int $dir) use ($id, $n) {   /* next/previous token that isn't space or a comment */
            for ($i += $dir; $i >= 0 && $i < $n; $i += $dir)
                if (!in_array($id[$i], [T_WHITESPACE, T_COMMENT, T_DOC_COMMENT], true)) return $i;
            return -1;
        };
        $blank = function (int $from, int $to) use (&$text) {   /* remove code, keep the line count */
            for ($k = $from; $k <= $to; $k++) $text[$k] = str_repeat("\n", substr_count($text[$k], "\n"));
        };

        /* 1. duplicate `static $x` in one function */
        $frames = [];          /* each '{': ['fn' => bool, 'statics' => &set] */
        $pendingFn = false;
        $fnStatics = [];       /* stack of sets, one per function body */
        for ($i = 0; $i < $n; $i++) {
            $t = $id[$i];
            if ($t === T_FUNCTION || $t === T_FN) { $pendingFn = true; continue; }
            if ($t === ';' && $pendingFn && !self::inParens($id, $i)) $pendingFn = false;
            if ($t === '{' || $t === T_CURLY_OPEN || $t === T_DOLLAR_OPEN_CURLY_BRACES) {
                $isFn = $pendingFn && $t === '{';
                if ($isFn) { $pendingFn = false; $fnStatics[] = []; }
                $frames[] = $isFn;
                continue;
            }
            if ($t === '}') {
                if (array_pop($frames)) array_pop($fnStatics);
                continue;
            }
            if ($t === T_STATIC && $fnStatics) {
                $j = $sig($i, 1);
                $p = $sig($i, -1);
                if ($j < 0 || $id[$j] !== T_VARIABLE) continue;
                if ($p >= 0 && in_array($id[$p], [T_NEW, T_DOUBLE_COLON, T_INSTANCEOF], true)) continue;
                /* the whole statement: static $a = ..., $b = ...; */
                $depth = 0; $vars = []; $end = -1;
                for ($k = $j; $k < $n; $k++) {
                    if (in_array($id[$k], ['(', '[', '{'], true)) $depth++;
                    elseif (in_array($id[$k], [')', ']', '}'], true)) $depth--;
                    elseif ($depth === 0 && $id[$k] === ';') { $end = $k; break; }
                    if ($depth === 0 && $id[$k] === T_VARIABLE && ($k === $j || $id[$sig($k, -1)] === ',')) $vars[] = $text[$k];
                }
                if ($end < 0) continue;
                $top = count($fnStatics) - 1;
                $dups = array_filter($vars, fn($v) => isset($fnStatics[$top][$v]));
                foreach ($vars as $v) $fnStatics[$top][$v] = true;
                if ($dups && count($dups) === count($vars)) {
                    $blank($i, $end);
                    $changed = true;
                    $notes['static declared twice'] = true;
                }
                $i = $end;
            }
        }

        /* 2. $text{0} -> $text[0] */
        for ($i = 0; $i + 1 < $n; $i++) {
            if ($id[$i + 1] !== '{') continue;
            $t = $id[$i];
            $prev = $sig($i, -1);
            $ok = $t === T_VARIABLE || $t === ']' || ($t === T_STRING && $prev >= 0 && in_array($id[$prev], [T_OBJECT_OPERATOR, T_NULLSAFE_OBJECT_OPERATOR], true));
            if (!$ok) continue;
            if ($t === T_VARIABLE && $prev >= 0 && in_array($id[$prev], [T_GLOBAL, T_STATIC], true)) continue;
            $depth = 0;
            for ($k = $i + 1; $k < $n; $k++) {
                if ($id[$k] === '{' || $id[$k] === T_CURLY_OPEN || $id[$k] === T_DOLLAR_OPEN_CURLY_BRACES) $depth++;
                elseif ($id[$k] === '}' && --$depth === 0) break;
            }
            if ($k >= $n) continue;
            $text[$i + 1] = '['; $text[$k] = ']';
            $changed = true;
            $notes['$text{0} string offsets'] = true;
        }

        /* 3. a ? b : c ? d : e  ->  (a ? b : c) ? d : e */
        $boundary = [';', ',', '=', '{', '}', T_DOUBLE_ARROW, T_RETURN, T_ECHO, T_PRINT, T_LOGICAL_AND, T_LOGICAL_OR, T_LOGICAL_XOR,
                     T_PLUS_EQUAL, T_MINUS_EQUAL, T_MUL_EQUAL, T_DIV_EQUAL, T_CONCAT_EQUAL, T_MOD_EQUAL, T_AND_EQUAL, T_OR_EQUAL,
                     T_XOR_EQUAL, T_SL_EQUAL, T_SR_EQUAL, T_POW_EQUAL, T_COALESCE_EQUAL, T_YIELD, T_THROW, T_OPEN_TAG, T_CASE, T_INLINE_HTML];
        $st = [['start' => 0, 'pending' => 0, 'colon' => false, 'cond' => 0]];
        for ($i = 0; $i < $n; $i++) {
            $t = $id[$i];
            $top = count($st) - 1;
            if ($t === '(' || $t === '[') { $st[] = ['start' => $i + 1, 'pending' => 0, 'colon' => false, 'cond' => $i + 1]; continue; }
            if (($t === ')' || $t === ']') && $top > 0) { array_pop($st); continue; }
            if (in_array($t, $boundary, true)) { $st[$top] = ['start' => $i + 1, 'pending' => 0, 'colon' => false, 'cond' => $i + 1]; continue; }
            if ($t === '?') {
                if ($st[$top]['pending'] === 0 && $st[$top]['colon']) {
                    $pre[$st[$top]['cond']] .= '(';
                    $pre[$i] .= ')';
                    $changed = true;
                    $notes['a ? b : c ? d : e without brackets'] = true;
                } elseif ($st[$top]['pending'] === 0) {
                    $st[$top]['cond'] = $st[$top]['start'];
                }
                $st[$top]['pending']++;
                $st[$top]['colon'] = false;
                continue;
            }
            if ($t === ':' && $st[$top]['pending'] > 0) {
                if (--$st[$top]['pending'] === 0) $st[$top]['colon'] = true;
            }
        }

        /* 4 + 5. count()/sizeof() and implode()/join() like PHP 7, array functions like PHP 5 */
        $calls = ['count' => '\\emberstone\\compat_count', 'sizeof' => '\\emberstone\\compat_count',
                  'implode' => '\\emberstone\\compat_implode', 'join' => '\\emberstone\\compat_implode',
                  /* PHP 5 gave these a warning and null when the list wasn't one; PHP 8 stops the plugin */
                  'array_push' => '\\emberstone\\compat_array_push', 'array_unshift' => '\\emberstone\\compat_array_unshift',
                  'array_pop' => '\\emberstone\\compat_array_pop', 'array_shift' => '\\emberstone\\compat_array_shift',
                  'in_array' => '\\emberstone\\compat_in_array', 'array_search' => '\\emberstone\\compat_array_search',
                  'array_key_exists' => '\\emberstone\\compat_array_key_exists', 'array_keys' => '\\emberstone\\compat_array_keys',
                  'array_values' => '\\emberstone\\compat_array_values', 'array_merge' => '\\emberstone\\compat_array_merge'];
        for ($i = 0; $i < $n; $i++) {
            $name = $id[$i] === T_STRING ? strtolower($text[$i]) : ($id[$i] === T_NAME_FULLY_QUALIFIED ? strtolower(ltrim($text[$i], '\\')) : null);
            if ($name === null || !isset($calls[$name])) continue;
            $j = $sig($i, 1);
            if ($j < 0 || $id[$j] !== '(') continue;
            $p = $sig($i, -1);
            if ($p >= 0 && in_array($id[$p], [T_FUNCTION, T_OBJECT_OPERATOR, T_NULLSAFE_OBJECT_OPERATOR, T_DOUBLE_COLON, T_NEW, T_CONST, T_USE], true)) continue;
            $text[$i] = $calls[$name];
            $changed = true;
        }

        /* 6. PocketMine 1.5's NBT tags Int, Float and String: PHP 7+ refuses those class names, so Emberstone calls them
              IntTag, FloatTag and StringTag; the plugin's names are switched while it loads */
        $reserved = ['int' => 'IntTag', 'float' => 'FloatTag', 'string' => 'StringTag'];
        $bare = [];
        for ($i = 0; $i < $n; $i++) {
            if ($id[$i] !== T_NAME_QUALIFIED && $id[$i] !== T_NAME_FULLY_QUALIFIED) continue;
            $name = ltrim($text[$i], '\\');
            if (stripos($name, 'pocketmine\\nbt\\tag\\') !== 0) continue;
            $last = substr($name, strrpos($name, '\\') + 1);
            if (!isset($reserved[strtolower($last)])) continue;
            $text[$i] = substr($text[$i], 0, strlen($text[$i]) - strlen($last)) . $reserved[strtolower($last)];
            $changed = true;
            $notes['NBT tag named ' . $last] = true;
            /* imported without "as": the short name is used bare further down */
            $j = $sig($i, 1);
            if ($j >= 0 && $id[$j] !== T_AS) $bare[$last] = $reserved[strtolower($last)];
            elseif ($j >= 0) { $k = $sig($j, 1); if ($k >= 0 && isset($reserved[strtolower($text[$k])])) { $bare[$text[$k]] = $reserved[strtolower($text[$k])]; } }
        }
        if ($bare) {
            for ($i = 0; $i < $n; $i++) {
                if ($id[$i] !== T_STRING || !isset($bare[$text[$i]])) continue;
                $p = $sig($i, -1);
                if ($p >= 0 && in_array($id[$p], [T_OBJECT_OPERATOR, T_NULLSAFE_OBJECT_OPERATOR, T_DOUBLE_COLON, T_FUNCTION, T_CONST], true)) continue;
                $text[$i] = $bare[$text[$i]];
            }
        }

        /* 7. `$x[] = v`: PHP 5 turned an empty string $x into a list, PHP 7.1+ stops; becomes compat_push($x, v) */
        for ($i = 0; $i < $n; $i++) {
            if ($id[$i] !== '[') continue;
            $c = $sig($i, 1);
            if ($c < 0 || $id[$c] !== ']') continue;
            $eq = $sig($c, 1);
            if ($eq < 0 || $id[$eq] !== '=') continue;
            $v0 = $sig($eq, 1);
            if ($v0 < 0 || $text[$v0] === '&') continue;
            /* the list being added to: $a, $a['k'], $this->p, Foo::$p, chains of those */
            $start = -1;
            $p = $sig($i, -1);
            while ($p >= 0) {
                if ($id[$p] === ']' || $id[$p] === '}') {
                    $open = $id[$p] === ']' ? '[' : '{';
                    $d = 0;
                    for ($k = $p; $k >= 0; $k--) {
                        if ($id[$k] === $id[$p]) $d++;
                        elseif ($id[$k] === $open || ($open === '{' && ($id[$k] === T_CURLY_OPEN || $id[$k] === T_DOLLAR_OPEN_CURLY_BRACES))) { if (--$d === 0) break; }
                    }
                    if ($k < 0) { $start = -1; break; }
                    $p = $sig($k, -1);
                    continue;
                }
                if ($id[$p] === T_VARIABLE || $id[$p] === T_STRING) {
                    $start = $p;
                    $q = $sig($p, -1);
                    if ($q >= 0 && in_array($id[$q], [T_OBJECT_OPERATOR, T_NULLSAFE_OBJECT_OPERATOR, T_DOUBLE_COLON], true)) { $p = $sig($q, -1); continue; }
                    if ($q >= 0 && $id[$q] === '$') { $start = $q; }
                    break;
                }
                $start = -1;
                break;
            }
            if ($start < 0 || ($id[$start] !== T_VARIABLE && $id[$start] !== T_STRING && $id[$start] !== '$')) continue;
            $b = $sig($start, -1);
            if ($b >= 0 && (in_array($id[$b], [T_AS, T_LIST, T_GLOBAL, T_STATIC], true) || $text[$b] === '&')) continue;
            /* the value: up to ; , ) ] } at this depth */
            $d = 0; $end = -1;
            for ($k = $v0; $k < $n; $k++) {
                $t = $id[$k];
                if ($t === '(' || $t === '[' || $t === '{' || $t === T_CURLY_OPEN || $t === T_DOLLAR_OPEN_CURLY_BRACES) $d++;
                elseif ($t === ')' || $t === ']' || $t === '}') { if ($d === 0) { $end = $k; break; } $d--; }
                elseif (($t === ';' || $t === ',' || $t === T_CLOSE_TAG) && $d === 0) { $end = $k; break; }
            }
            if ($end < 0) continue;
            $pre[$start] = '\\emberstone\\compat_push(' . $pre[$start];
            for ($k = $i; $k <= $eq; $k++) $text[$k] = str_repeat("\n", substr_count($text[$k], "\n"));
            $text[$eq] .= ', ';
            $pre[$end] = ')' . $pre[$end];
            $changed = true;
        }

        /* 8. `@f(...)` on a built-in: PHP 5 only warned (hidden by @) about a wrong argument type, PHP 8 stops the plugin */
        for ($i = 0; $i < $n; $i++) {
            $name = $id[$i] === T_STRING ? $text[$i] : ($id[$i] === T_NAME_FULLY_QUALIFIED ? ltrim($text[$i], '\\') : null);
            if ($name === null) continue;
            $p = $sig($i, -1);
            if ($p < 0 || $id[$p] !== '@') continue;
            $j = $sig($i, 1);
            if ($j < 0 || $id[$j] !== '(') continue;
            if (!function_exists($name)) continue;
            $rf = new \ReflectionFunction($name);
            if (!$rf->isInternal()) continue;
            $byRef = false;
            foreach ($rf->getParameters() as $prm) if ($prm->isPassedByReference()) { $byRef = true; break; }
            if ($byRef) continue;   /* out-arguments (preg_match's $m...) can't pass through */
            $k = $sig($j, 1);
            $text[$i] = '\\emberstone\\compat_quiet';
            $text[$j] = '(' . var_export($rf->getName(), true) . ($k >= 0 && $id[$k] === ')' ? '' : ', ');
            $changed = true;
            $notes['@f() calls answer like PHP 5'] = true;
        }

        /* 9. a player's getUniqueId() as a list key: it is a UUID object since PocketMine 1.5, and an object as a key
              was only a warning in PHP 5 (PHP 8 stops the plugin); the key becomes the UUID's text */
        for ($i = 0; $i < $n; $i++) {
            if ($id[$i] !== T_STRING || strcasecmp($text[$i], 'getUniqueId') !== 0) continue;
            $p = $sig($i, -1);
            if ($p < 0 || ($id[$p] !== T_OBJECT_OPERATOR && $id[$p] !== T_NULLSAFE_OBJECT_OPERATOR)) continue;
            $a = $sig($i, 1); $b = $a >= 0 ? $sig($a, 1) : -1; $c = $b >= 0 ? $sig($b, 1) : -1;
            if ($a < 0 || $id[$a] !== '(' || $id[$b] !== ')' || $c < 0 || $id[$c] !== ']') continue;
            /* back to the '[' this key is in: only a chain ($a->b()->c, Foo::$x...) may come between */
            $k = $p; $depth = 0; $open = -1;
            while (($k = $sig($k, -1)) >= 0) {
                $t = $id[$k];
                if ($t === ')' || $t === ']') { $depth++; continue; }
                if ($t === '(' || $t === '[') {
                    if ($depth === 0) { if ($t === '[') $open = $k; break; }
                    $depth--;
                    continue;
                }
                if ($depth > 0) continue;
                if (!in_array($t, [T_VARIABLE, T_STRING, T_OBJECT_OPERATOR, T_NULLSAFE_OBJECT_OPERATOR, T_DOUBLE_COLON, T_NAME_QUALIFIED, T_NAME_FULLY_QUALIFIED, T_STATIC], true)) break;
            }
            if ($open < 0) continue;
            $pre[$sig($open, 1)] .= '(string) ';
            $changed = true;
            $notes['UUID as a list key'] = true;
        }

        if (!$changed) return $src;

        /* __DIR__ / __FILE__ must still name the real plugin file */
        $real = $file;
        for ($i = 0; $i < $n; $i++) {
            if ($id[$i] === T_DIR) $text[$i] = var_export(dirname($real), true);
            elseif ($id[$i] === T_FILE) $text[$i] = var_export($real, true);
        }

        $out = '';
        for ($i = 0; $i < $n; $i++) $out .= $pre[$i] . $text[$i];
        return $out;
    }

    /* is token i inside ( ) ? (a `;` there doesn't end a function header) */
    private static function inParens(array $id, int $i): bool {
        $d = 0;
        for ($k = $i - 1; $k >= 0; $k--) {
            if ($id[$k] === ')') $d++;
            elseif ($id[$k] === '(') { if ($d === 0) return true; $d--; }
            elseif ($id[$k] === '{' || $id[$k] === '}') return false;
        }
        return false;
    }
}
