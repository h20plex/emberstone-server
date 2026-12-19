<?php
namespace pocketmine\event;

class TranslationContainer extends TextContainer {
    protected $params = [];
    public function __construct($text, array $params = []) { parent::__construct($text); $this->params = $params; }
    public function getParameters() { return $this->params; }
    public function getText() { return $this->params ? parent::getText() . " " . implode(" ", $this->params) : parent::getText(); }
}
