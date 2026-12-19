<?php
namespace pocketmine\event;

class TextContainer {
    protected $text;
    public function __construct($text) { $this->text = (string) $text; }
    public function setText($text) { $this->text = (string) $text; }
    public function getText() { return $this->text; }
    public function __toString() { return $this->getText(); }
}
