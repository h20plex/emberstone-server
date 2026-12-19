<?php
namespace pocketmine\block;

use pocketmine\item\Item;
use pocketmine\level\Position;

/* A block at a place in the world. */
class Block extends Position {
    use \emberstone\Unsupported;

    const AIR = 0;
    const STONE = 1;
    const GRASS = 2;
    const DIRT = 3;
    const COBBLESTONE = 4;
    const PLANKS = 5;
    const SAPLING = 6;
    const BEDROCK = 7;
    const WATER = 8;
    const STILL_WATER = 9;
    const LAVA = 10;
    const STILL_LAVA = 11;
    const SAND = 12;
    const GRAVEL = 13;
    const GOLD_ORE = 14;
    const IRON_ORE = 15;
    const COAL_ORE = 16;
    const WOOD = 17;
    const LEAVES = 18;
    const SPONGE = 19;
    const GLASS = 20;
    const LAPIS_ORE = 21;
    const LAPIS_BLOCK = 22;
    const SANDSTONE = 24;
    const BED_BLOCK = 26;
    const POWERED_RAIL = 27;
    const COBWEB = 30;
    const TALL_GRASS = 31;
    const DEAD_BUSH = 32;
    const WOOL = 35;
    const DANDELION = 37;
    const RED_FLOWER = 38;
    const BROWN_MUSHROOM = 39;
    const RED_MUSHROOM = 40;
    const GOLD_BLOCK = 41;
    const IRON_BLOCK = 42;
    const DOUBLE_SLAB = 43;
    const SLAB = 44;
    const BRICKS = 45;
    const TNT = 46;
    const BOOKSHELF = 47;
    const MOSS_STONE = 48;
    const OBSIDIAN = 49;
    const TORCH = 50;
    const FIRE = 51;
    const MONSTER_SPAWNER = 52;
    const OAK_STAIRS = 53;
    const CHEST = 54;
    const DIAMOND_ORE = 56;
    const DIAMOND_BLOCK = 57;
    const CRAFTING_TABLE = 58;
    const WHEAT_BLOCK = 59;
    const FARMLAND = 60;
    const FURNACE = 61;
    const BURNING_FURNACE = 62;
    const SIGN_POST = 63;
    const DOOR_BLOCK = 64;
    const LADDER = 65;
    const RAIL = 66;
    const COBBLESTONE_STAIRS = 67;
    const WALL_SIGN = 68;
    const IRON_DOOR_BLOCK = 71;
    const REDSTONE_ORE = 73;
    const GLOWING_REDSTONE_ORE = 74;
    const SNOW_LAYER = 78;
    const ICE = 79;
    const SNOW_BLOCK = 80;
    const CACTUS = 81;
    const CLAY_BLOCK = 82;
    const SUGARCANE_BLOCK = 83;
    const FENCE = 85;
    const PUMPKIN = 86;
    const NETHERRACK = 87;
    const GLOWSTONE = 89;
    const LIT_PUMPKIN = 91;
    const CAKE_BLOCK = 92;
    const TRAPDOOR = 96;
    const STONE_BRICKS = 98;
    const BROWN_MUSHROOM_BLOCK = 99;
    const RED_MUSHROOM_BLOCK = 100;
    const IRON_BARS = 101;
    const GLASS_PANE = 102;
    const MELON_BLOCK = 103;
    const PUMPKIN_STEM = 104;
    const MELON_STEM = 105;
    const VINES = 106;
    const FENCE_GATE = 107;
    const BRICK_STAIRS = 108;
    const STONE_BRICK_STAIRS = 109;
    const MYCELIUM = 110;
    const WATER_LILY = 111;
    const NETHER_BRICKS = 112;
    const NETHER_BRICKS_STAIRS = 114;
    const END_PORTAL_FRAME = 120;
    const END_STONE = 121;
    const COCOA_BLOCK = 127;
    const SANDSTONE_STAIRS = 128;
    const EMERALD_ORE = 129;
    const EMERALD_BLOCK = 133;
    const SPRUCE_STAIRS = 134;
    const BIRCH_STAIRS = 135;
    const JUNGLE_STAIRS = 136;
    const COBBLESTONE_WALL = 139;
    const CARROT_BLOCK = 141;
    const POTATO_BLOCK = 142;
    const QUARTZ_BLOCK = 155;
    const QUARTZ_STAIRS = 156;
    const DOUBLE_WOOD_SLAB = 157;
    const WOOD_SLAB = 158;
    const STAINED_CLAY = 159;
    const LEAVES2 = 161;
    const WOOD2 = 162;
    const ACACIA_STAIRS = 163;
    const DARK_OAK_STAIRS = 164;
    const HAY_BALE = 170;
    const CARPET = 171;
    const HARDENED_CLAY = 172;
    const COAL_BLOCK = 173;
    const PACKED_ICE = 174;
    const PODZOL = 243;
    const BEETROOT_BLOCK = 244;
    const STONECUTTER = 245;
    const GLOWING_OBSIDIAN = 246;
    const NETHER_REACTOR = 247;
    const WOODEN_PLANKS = 5;
    const PLANK = 5;
    const LOG = 17;
    const TRUNK = 17;
    const WOODEN_STAIRS = 53;
    const WORKBENCH = 58;
    const FLOWER = 38;
    const POPPY = 38;
    const BRICK_BLOCK = 45;
    const STONE_BRICK = 98;
    const STONEBRICK = 98;
    const SNOW = 78;
    const REEDS = 83;
    const MELON = 103;
    const LIT_REDSTONE_ORE = 74;
    const WALL = 139;
    const QUARTZ = 155;
    /* more ids (Minecraft numbering), named as PocketMine plugins expect */
    const COBBLE = 4;
    const WOODEN_PLANK = 5;
    const SAPLINGS = 6;
    const LEAVE = 18;
    const BUSH = 32;
    const ROSE = 38;
    const DOUBLE_SLABS = 43;
    const SLABS = 44;
    const BRICKS_BLOCK = 45;
    const MOSSY_STONE = 48;
    const WOOD_STAIRS = 53;
    const OAK_WOOD_STAIRS = 53;
    const OAK_WOODEN_STAIRS = 53;
    const LIT_FURNACE = 62;
    const WOODEN_DOOR_BLOCK = 64;
    const WOOD_DOOR_BLOCK = 64;
    const COBBLE_STAIRS = 67;
    const SOUL_SAND = 88;
    const GLOWSTONE_BLOCK = 89;
    const JACK_O_LANTERN = 91;
    const INVISIBLE_BEDROCK = 95;
    const IRON_BAR = 101;
    const GLASS_PANEL = 102;
    const VINE = 106;
    const LILY_PAD = 111;
    const NETHER_BRICK_BLOCK = 112;
    const SPRUCE_WOOD_STAIRS = 134;
    const SPRUCE_WOODEN_STAIRS = 134;
    const BIRCH_WOOD_STAIRS = 135;
    const BIRCH_WOODEN_STAIRS = 135;
    const JUNGLE_WOOD_STAIRS = 136;
    const JUNGLE_WOODEN_STAIRS = 136;
    const COBBLE_WALL = 139;
    const STONE_WALL = 139;
    const REDSTONE_BLOCK = 152;
    const DOUBLE_WOODEN_SLAB = 157;
    const DOUBLE_WOOD_SLABS = 157;
    const DOUBLE_WOODEN_SLABS = 157;
    const WOODEN_SLAB = 158;
    const WOOD_SLABS = 158;
    const WOODEN_SLABS = 158;
    const STAINED_HARDENED_CLAY = 159;
    const LEAVE2 = 161;
    const TRUNK2 = 162;
    const LOG2 = 162;
    const ACACIA_WOOD_STAIRS = 163;
    const ACACIA_WOODEN_STAIRS = 163;
    const DARK_OAK_WOOD_STAIRS = 164;
    const DARK_OAK_WOODEN_STAIRS = 164;
    const DOUBLE_PLANT = 175;
    const FENCE_GATE_SPRUCE = 183;
    const FENCE_GATE_BIRCH = 184;
    const FENCE_GATE_JUNGLE = 185;
    const FENCE_GATE_DARK_OAK = 186;
    const FENCE_GATE_ACACIA = 187;
    const GRASS_PATH = 198;
    const UPDATE_BLOCK1 = 248;
    const UPDATE_BLOCK2 = 249;
    const RESERVED6 = 255;

    /** PocketMine 1.4 plugins add [id, meta] here for the creative menu; this client builds its own menu */
    public static $creative = [];

    protected $id;
    protected $meta = 0;

    public function __construct($id, $meta = 0) {
        parent::__construct(0, 0, 0, null);
        $this->id = (int) $id;
        $this->meta = (int) $meta;
    }

    /** the class for each block id (Dirt, Chest... / IronSword, Bow...); PocketMine 1.4 plugins read and extend this */
    public static $list = [
        self::ACACIA_WOOD_STAIRS => AcaciaWoodStairs::class,
        self::AIR => Air::class,
        self::BED_BLOCK => Bed::class,
        self::BEDROCK => Bedrock::class,
        self::BEETROOT_BLOCK => Beetroot::class,
        self::BIRCH_WOOD_STAIRS => BirchWoodStairs::class,
        self::BOOKSHELF => Bookshelf::class,
        self::BRICK_STAIRS => BrickStairs::class,
        self::BRICKS_BLOCK => Bricks::class,
        self::BROWN_MUSHROOM => BrownMushroom::class,
        self::BROWN_MUSHROOM_BLOCK => BrownMushroomSolid::class,
        self::BURNING_FURNACE => BurningFurnace::class,
        self::CACTUS => Cactus::class,
        self::CAKE_BLOCK => Cake::class,
        self::CARPET => Carpet::class,
        self::CARROT_BLOCK => Carrot::class,
        self::CHEST => Chest::class,
        self::CLAY_BLOCK => Clay::class,
        self::COAL_BLOCK => Coal::class,
        self::COAL_ORE => CoalOre::class,
        self::COBBLESTONE => Cobblestone::class,
        self::COBBLESTONE_STAIRS => CobblestoneStairs::class,
        self::COBWEB => Cobweb::class,
        self::DANDELION => Dandelion::class,
        self::DARK_OAK_WOOD_STAIRS => DarkOakWoodStairs::class,
        self::DEAD_BUSH => DeadBush::class,
        self::DIAMOND_BLOCK => Diamond::class,
        self::DIAMOND_ORE => DiamondOre::class,
        self::DIRT => Dirt::class,
        self::DOUBLE_PLANT => DoublePlant::class,
        self::DOUBLE_SLAB => DoubleSlab::class,
        self::DOUBLE_PLANT => DoubleTallGrass::class,
        self::DOUBLE_WOOD_SLAB => DoubleWoodSlab::class,
        self::EMERALD_BLOCK => Emerald::class,
        self::EMERALD_ORE => EmeraldOre::class,
        self::END_PORTAL_FRAME => EndPortalFrame::class,
        self::END_STONE => EndStone::class,
        self::FARMLAND => Farmland::class,
        self::FENCE => Fence::class,
        self::FENCE_GATE => FenceGate::class,
        self::FENCE_GATE_ACACIA => FenceGateAcacia::class,
        self::FENCE_GATE_BIRCH => FenceGateBirch::class,
        self::FENCE_GATE_DARK_OAK => FenceGateDarkOak::class,
        self::FENCE_GATE_JUNGLE => FenceGateJungle::class,
        self::FENCE_GATE_SPRUCE => FenceGateSpruce::class,
        self::FIRE => Fire::class,
        self::RED_FLOWER => Flower::class,
        self::FURNACE => Furnace::class,
        self::GLASS => Glass::class,
        self::GLASS_PANE => GlassPane::class,
        self::GLOWING_OBSIDIAN => GlowingObsidian::class,
        self::GLOWING_REDSTONE_ORE => GlowingRedstoneOre::class,
        self::GLOWSTONE_BLOCK => Glowstone::class,
        self::GOLD_BLOCK => Gold::class,
        self::GOLD_ORE => GoldOre::class,
        self::GRASS => Grass::class,
        self::GRASS_PATH => GrassPath::class,
        self::GRAVEL => Gravel::class,
        self::HARDENED_CLAY => HardenedClay::class,
        self::HAY_BALE => HayBale::class,
        self::ICE => Ice::class,
        self::INVISIBLE_BEDROCK => InvisibleBedrock::class,
        self::IRON_BLOCK => Iron::class,
        self::IRON_BARS => IronBars::class,
        self::IRON_DOOR_BLOCK => IronDoor::class,
        self::IRON_ORE => IronOre::class,
        self::JUNGLE_WOOD_STAIRS => JungleWoodStairs::class,
        self::LADDER => Ladder::class,
        self::LAPIS_BLOCK => Lapis::class,
        self::LAPIS_ORE => LapisOre::class,
        self::LAVA => Lava::class,
        self::LEAVES => Leaves::class,
        self::LEAVES2 => Leaves2::class,
        self::LIT_PUMPKIN => LitPumpkin::class,
        self::MELON_BLOCK => Melon::class,
        self::MELON_STEM => MelonStem::class,
        self::MONSTER_SPAWNER => MonsterSpawner::class,
        self::MOSS_STONE => MossStone::class,
        self::MYCELIUM => Mycelium::class,
        self::NETHER_BRICKS => NetherBrick::class,
        self::NETHER_BRICKS_STAIRS => NetherBrickStairs::class,
        self::NETHER_REACTOR => NetherReactor::class,
        self::NETHERRACK => Netherrack::class,
        self::OBSIDIAN => Obsidian::class,
        self::WOODEN_PLANKS => Planks::class,
        self::PODZOL => Podzol::class,
        self::POTATO_BLOCK => Potato::class,
        self::POWERED_RAIL => PoweredRail::class,
        self::PUMPKIN => Pumpkin::class,
        self::PUMPKIN_STEM => PumpkinStem::class,
        self::QUARTZ_BLOCK => Quartz::class,
        self::QUARTZ_STAIRS => QuartzStairs::class,
        self::RAIL => Rail::class,
        self::RED_MUSHROOM => RedMushroom::class,
        self::RED_MUSHROOM_BLOCK => RedMushroomSolid::class,
        self::REDSTONE_BLOCK => Redstone::class,
        self::REDSTONE_ORE => RedstoneOre::class,
        self::SAND => Sand::class,
        self::SANDSTONE => Sandstone::class,
        self::SANDSTONE_STAIRS => SandstoneStairs::class,
        self::SAPLING => Sapling::class,
        self::SIGN_POST => SignPost::class,
        self::SLAB => Slab::class,
        self::SNOW_BLOCK => Snow::class,
        self::SNOW_LAYER => SnowLayer::class,
        self::SOUL_SAND => SoulSand::class,
        self::SPONGE => Sponge::class,
        self::SPRUCE_WOOD_STAIRS => SpruceWoodStairs::class,
        self::STAINED_CLAY => StainedClay::class,
        self::STILL_LAVA => StillLava::class,
        self::STILL_WATER => StillWater::class,
        self::STONE => Stone::class,
        self::STONE_BRICK_STAIRS => StoneBrickStairs::class,
        self::STONE_BRICKS => StoneBricks::class,
        self::STONE_WALL => StoneWall::class,
        self::STONECUTTER => Stonecutter::class,
        self::SUGARCANE_BLOCK => Sugarcane::class,
        self::TNT => TNT::class,
        self::TALL_GRASS => TallGrass::class,
        self::TORCH => Torch::class,
        self::TRAPDOOR => Trapdoor::class,
        self::UPDATE_BLOCK1 => UpdateBlock1::class,
        self::UPDATE_BLOCK2 => UpdateBlock2::class,
        self::VINE => Vine::class,
        self::WALL_SIGN => WallSign::class,
        self::WATER => Water::class,
        self::WATER_LILY => WaterLily::class,
        self::WHEAT_BLOCK => Wheat::class,
        self::WOOD => Wood::class,
        self::WOOD2 => Wood2::class,
        self::WOOD_DOOR_BLOCK => WoodDoor::class,
        self::WOOD_SLAB => WoodSlab::class,
        self::WOOD_STAIRS => WoodStairs::class,
        self::WOOL => Wool::class,
        self::WORKBENCH => Workbench::class,
        self::RESERVED6 => reserved6::class
    ];

    public static function get($id, $meta = 0, ?Position $pos = null) {
        $cls = self::$list[(int) $id] ?? null;
        $b = $cls !== null ? new $cls((int) $meta) : new Block($id, $meta);
        if ($pos !== null) $b->position($pos);
        return $b;
    }

    public function position(Position $v) {
        $this->x = (int) $v->x;
        $this->y = (int) $v->y;
        $this->z = (int) $v->z;
        $this->level = $v->level;
    }

    public function getId() { return $this->id; }
    public function getDamage() { return $this->meta; }
    public function setDamage($meta) { $this->meta = $meta & 0x0f; }
    public function getName() { return Item::nameOf($this->id); }
    public function isSolid() { return !in_array($this->id, [0, 6, 8, 9, 10, 11, 27, 28, 30, 31, 32, 37, 38, 39, 40, 50, 51, 59, 63, 65, 66, 68, 70, 72, 78, 83, 104, 105, 106, 111, 141, 142, 171, 175, 244], true); }
    public function isTransparent() { return !$this->isSolid(); }
    public function canBeReplaced() { return in_array($this->id, [0, 8, 9, 10, 11, 31, 51, 78, 106], true); }
    public function getHardness() { return 1; }
    public function getBoundingBox() { return null; }
    public function getDrops(Item $item) { return [[$this->id, $this->meta, 1]]; }
    public function getSide($side, $step = 1) {
        $v = Position::getSide($side, $step);
        return $this->getLevel()->getBlock($v);
    }
    public function __toString() { return "Block[" . $this->getName() . "] (" . $this->id . ":" . $this->meta . ")"; }
}
