/* ============================================================================
 * hearth_data.c — Static 16-Color Zone Palettes, 5-Zone Maps & Story Cutscenes
 * Pure ANSI C89/C99 — compiles cleanly on Linux, Windows, macOS, Genesis & SNES.
 * ============================================================================ */

#include "hearth_data.h"

void hearth_memset(void *dst, uint8_t val, uint16_t len) {
    uint8_t *p = (uint8_t *)dst;
#if defined(HEARTH_TARGET_SNES)
    uint16_t wval;
    uint16_t *wp;
    if (len >= 2u) {
        wval = (uint16_t)(((uint16_t)val << 8) | (uint16_t)val);
        wp = (uint16_t *)dst;
        while (len >= 2u) {
            *wp++ = wval;
            len -= 2u;
        }
        p = (uint8_t *)wp;
    }
    if (len != 0u) {
        *p = val;
    }
#else
    uint16_t i;
    for (i = 0; i < len; i++) {
        p[i] = val;
    }
#endif
}

/* 4 x 16-Color Master Indexed Sub-Palettes (Index 0 = Transparent) */
const uint32_t HEARTH_PALETTES_RGB[4][16] = {
    /* Palette 0: Default Pastoral Terrain & Architecture (Windmill Hamlet) */
    {
        0x000000u, 0x1B241Eu, 0x2F5C39u, 0x4A884Eu,
        0x74B461u, 0xA8D678u, 0x7A5438u, 0xB88454u,
        0xDFBA84u, 0x4C5868u, 0x8591A0u, 0xC4CBD4u,
        0x2D699Eu, 0x4D9CD0u, 0x9AD8F4u, 0xB5483Au
    },
    /* Palette 1: Hero, Pip & Familiars */
    {
        0x000000u, 0x1F171Au, 0xF5D2B2u, 0xD49C76u,
        0x6B3E26u, 0x9C613Bu, 0x2F6E49u, 0x4FA167u,
        0xB84333u, 0xE86A4Au, 0xE8B43Cu, 0xFFF1A8u,
        0x3B5998u, 0x67B7E8u, 0xDDF5FFu, 0x4A362Cu
    },
    /* Palette 2: Villagers (Humans, Mouse Folk, Pig Folk) & Props */
    {
        0x000000u, 0x1D1B22u, 0xF3D1B0u, 0xCE9874u,
        0xE6E2D8u, 0xA5A29Eu, 0xC4852Du, 0xE8B852u,
        0x385888u, 0x5C84B8u, 0xC45A6Eu, 0x68432Eu,
        0xA87248u, 0x52386Eu, 0x9E76CCu, 0xF4E7C8u
    },
    /* Palette 3: Enemies, Bosses, Shadow Grandma & Combat FX */
    {
        0x000000u, 0x191421u, 0x462A5Eu, 0x7E4AA8u,
        0xC48AF0u, 0xEAE0C8u, 0x335A36u, 0x578E4Au,
        0x8BC45Eu, 0x8E2D36u, 0xE04E4Eu, 0xF5B841u,
        0xFFF6CCu, 0x3E4656u, 0x748094u, 0x5AD2F4u
    }
};

/* 10 x 16-Color Dynamic Zone & Time-of-Day Terrain Palettes (Loaded into PAL0) */
const uint32_t HEARTH_ZONE_PALETTES_RGB[ZPAL_COUNT][16] = {
    /* ZPAL_HAMLET (0): Vivid Sunlit Meadow & Azure Creek */
    {
        0x000000u, 0x1B241Eu, 0x2F5C39u, 0x4A884Eu,
        0x74B461u, 0xA8D678u, 0x7A5438u, 0xB88454u,
        0xDFBA84u, 0x4C5868u, 0x8591A0u, 0xC4CBD4u,
        0x2D699Eu, 0x4D9CD0u, 0x9AD8F4u, 0xB5483Au
    },
    /* ZPAL_ALDERBROOK (1): Crisp Autumn Mountain Afternoon (Ochre, Slate, Spruce & Crimson Maple) */
    {
        0x000000u, 0x1D1920u, 0x284234u, 0x5E6B38u,
        0x9E843Cu, 0xDC9E3Au, 0x633B28u, 0x9C633Bu,
        0xE5C48Au, 0x3E4452u, 0x6E7584u, 0xC6CDD6u,
        0x275478u, 0x4A86B2u, 0xB8E0F2u, 0xC4402Eu
    },
    /* ZPAL_WHISKERBURGH (2): Bright Ghibli Mouse Market (Cream, Terracotta & Cheese-Gold) */
    {
        0x000000u, 0x261E1Cu, 0x3B6842u, 0x5B9458u,
        0x8AC06Cu, 0xC2E088u, 0x8A5838u, 0xCCA068u,
        0xF2D492u, 0x6A5C56u, 0xB2A290u, 0xE6D8C0u,
        0x28769Cu, 0x4AAAD0u, 0xA6E4F8u, 0xD4583Cu
    },
    /* ZPAL_SEWERS (3): Dark Lantern-Lit Sunken Sewers (Deep Slate, Moss & Amber Glow) */
    {
        0x000000u, 0x0C1016u, 0x162228u, 0x203438u,
        0x2D4B46u, 0x447260u, 0x362C28u, 0x564A3Eu,
        0xF0B848u, 0x1E2634u, 0x384658u, 0x627488u,
        0x143E44u, 0x22686Au, 0x5AD8CCu, 0xE89038u
    },
    /* ZPAL_BOARHOLD (4): Sandstone Citadel, Forged Iron & Brass Braziers */
    {
        0x000000u, 0x1E1618u, 0x4A3832u, 0x6E5242u,
        0x9C7254u, 0xC89C70u, 0x583228u, 0x985A3Eu,
        0xE8B44Cu, 0x363240u, 0x645E70u, 0xA69EA8u,
        0x522638u, 0x8E3842u, 0xF09648u, 0xC83E38u
    },
    /* ZPAL_SHADOW (5): Eerie Violet Twilight (Age-5 Shadow Grandmother Vision!) */
    {
        0x000000u, 0x140E22u, 0x281B42u, 0x3E2A62u,
        0x583E80u, 0x8462AAu, 0x3E2640u, 0x644068u,
        0xA078A8u, 0x2A223Cu, 0x52466Au, 0x8A7EA4u,
        0x221A48u, 0x3C2E74u, 0x8A6ED0u, 0xC84272u
    },
    /* ZPAL_AUTUMN_MORNING (6): Rose-Gold Mountain Dawn Mist */
    {
        0x000000u, 0x221C2Au, 0x2C463Cu, 0x627248u,
        0xA89252u, 0xE6B05Cu, 0x6A4234u, 0xA8724Cu,
        0xF4D4A4u, 0x4A4860u, 0x828098u, 0xE2D8E4u,
        0x3C628Cu, 0x6A96C0u, 0xD8ECF8u, 0xD65842u
    },
    /* ZPAL_AUTUMN_DUSK (7): Copper-Amber Alpine Sunset & Glowing Lamps */
    {
        0x000000u, 0x1E1420u, 0x283630u, 0x5E4C32u,
        0x9C6834u, 0xE8963Cu, 0x582E24u, 0x944C30u,
        0xFFE088u, 0x3C3046u, 0x6C5A72u, 0xC89E9Au,
        0x343866u, 0x685E8Cu, 0xE8B49Cu, 0xD8442Eu
    },
    /* ZPAL_AUTUMN_NIGHT (8): Moonlit Indigo Ridge, Silver Rapids & Warm Lanterns */
    {
        0x000000u, 0x0E121Eu, 0x1B2E32u, 0x2E4048u,
        0x485862u, 0x7A8478u, 0x2C2434u, 0x4C3E4Eu,
        0xF4C458u, 0x222C44u, 0x465674u, 0xB0C2DCu,
        0x183258u, 0x325E92u, 0x9AC8ECu, 0xB85242u
    },
    /* ZPAL_COTTAGE_INTERIOR (9): Cozy Honey Cedar Planks, Hearthstone & Burgundy Rug */
    {
        0x000000u, 0x1E1412u, 0x2F4B38u, 0x52744Au,
        0x8CA25Eu, 0xDCAA4Eu, 0x683C22u, 0xA4683Cu,
        0xECD096u, 0x484246u, 0x7C7478u, 0xCCC4BAu,
        0x2A486Eu, 0x527EA8u, 0xB4D8EEu, 0xBA3C32u
    },
    /* ZPAL_EVERTALE_WORLD (10): Storybook Continent (Emerald Hills, Cerulean Sea, Limestone & Terracotta) */
    {
        0x000000u, 0x172420u, 0x295A3Au, 0x478A4Du,
        0x72BA5Eu, 0xB2DC7Au, 0x7A5638u, 0xC49458u,
        0xF2D488u, 0x4B5A6Eu, 0x90A0B2u, 0xEEF0F2u,
        0x1D5C94u, 0x3D92CCu, 0xA6E0F8u, 0xCC523Au
    },
    /* ZPAL_SUNHILL_MARKET (11): Sunlit Hilltop Limestone, Terracotta Awnings & Royal Gold */
    {
        0x000000u, 0x221C22u, 0x31623Eu, 0x529252u,
        0x82BE68u, 0xBEE088u, 0x825438u, 0xC48A54u,
        0xF4D68Eu, 0x626068u, 0xACA8A4u, 0xEFEAE0u,
        0x2B72A8u, 0x54A4DCu, 0xB8E6FAu, 0xCC503Au
    },
    /* ZPAL_DESERT (12): Sands of Babana — Sun-Baked Amber Dunes, Sandstone & Oasis Jade */
    {
        0x000000u, 0x2A1A14u, 0x3A6838u, 0x5C984Au,
        0x98C464u, 0xE6C668u, 0x9A582Au, 0xD89644u,
        0xFAD882u, 0x7A563Cu, 0xB88A5Cu, 0xF4E2B8u,
        0x1D6888u, 0x38A8B8u, 0xA8E8E8u, 0xD45232u
    },
    /* ZPAL_PARADISE (13): Suncrest Paradise — Turquoise Shallows, Coral Pink & Palm Green */
    {
        0x000000u, 0x16262Cu, 0x226846u, 0x3AA05Cu,
        0x6ED478u, 0xC2F092u, 0x8E603Au, 0xD8A868u,
        0xFCE8B2u, 0x4E6876u, 0x98B8C4u, 0xF4F6F0u,
        0x16789Eu, 0x2CC2D4u, 0x9AF4F6u, 0xF06A78u
    },
    /* ZPAL_FROST (14): Frostmere North — Crisp Snowfields, Ice Cyan & Festive Evergreen */
    {
        0x000000u, 0x182032u, 0x224E42u, 0x387860u,
        0x72A898u, 0xD8EEF8u, 0x6C4838u, 0xA47658u,
        0xF4DC9Au, 0x4A6284u, 0x94B8D8u, 0xF6FBFFu,
        0x225288u, 0x4C8EC8u, 0xB8E8FFu, 0xD43844u
    },
    /* ZPAL_JUNGLE (15): Canopy Wilds — Deep Rainforest Emerald, Jade River & Cedar Platforms */
    {
        0x000000u, 0x12221Cu, 0x1A4E32u, 0x2E7A44u,
        0x52AA58u, 0x92D66Cu, 0x684228u, 0xA86E3Eu,
        0xE4BA72u, 0x3C524Eu, 0x708C82u, 0xC8DCCAu,
        0x18666Au, 0x2EA096u, 0x8CE4CCu, 0xDC6238u
    },
    /* ZPAL_VOLCANO (16): Cinderpeak Caldera — Basalt Charcoal, Crimson Magma & Embers */
    {
        0x000000u, 0x181014u, 0x362426u, 0x563834u,
        0x825444u, 0xC67E4Au, 0x4A2622u, 0x883C2Au,
        0xF8B844u, 0x2E2A32u, 0x5C545Cu, 0xA89C9Cu,
        0x8A1E1Cu, 0xE04624u, 0xFFCC44u, 0xFF6828u
    },
    /* ZPAL_TECH (17): Aetheris Citadel — Ivory Alloy, Cobalt Steel & Electric Cyan */
    {
        0x000000u, 0x121828u, 0x223858u, 0x3A5A84u,
        0x5E88B8u, 0xA8D4F4u, 0x48526Cu, 0x7C8CA8u,
        0xDCE6F4u, 0x2A3248u, 0x627494u, 0xF2F7FFu,
        0x16568Au, 0x24B4DCu, 0x8EF6FFu, 0xD858E0u
    },
    /* ZPAL_SWAMP (18): Briarmire Swamp — Peat Moss, Bubbling Teal Bog & Witch Lanterns */
    {
        0x000000u, 0x121C1Au, 0x1E362Au, 0x325838u,
        0x507E44u, 0x7CA854u, 0x5A3D2Cu, 0x846044u,
        0xB48E68u, 0x363A44u, 0x5A606Au, 0xB8C0BCu,
        0x143836u, 0x225E52u, 0x7EC090u, 0xF4B844u
    },
    /* ZPAL_GRAVEYARD (19): Memorial Hill — Cold Slate, Mossy Headstones & Amber Vigil Lamps */
    {
        0x000000u, 0x0F161Au, 0x1C2E2Bu, 0x2F463Du,
        0x496352u, 0x6E8672u, 0x282226u, 0x463A40u,
        0x9A8A8Cu, 0x343848u, 0x646B7Cu, 0xCCD4E0u,
        0x16223Au, 0x283E5Eu, 0x7A94AEu, 0xF6B846u
    }
};

const char * const HEARTH_ZONE_NAMES[ZONE_COUNT] = {
    "Alderbrook",
    "Windmill Hamlet",
    "Whiskerburgh",
    "Sunken Sewers",
    "Boarhold Citadel",
    "Rowan's Cottage",
    "Whispering Woods",
    "Hollow Glade",
    "Evertale Globe",
    "Sunhill Market",
    "Castle Aurelia Gate",
    "Bramblewood Crossing",
    "Sunken Watchtower",
    "Heartland Timber Pier",
    "Suncrest Coral Cove",
    "Oasis of Babana",
    "Barnaby's Steam Depot",
    "Maple's Cider Bakery",
    "Old Stone Windmill",
    "Elder Wren's Study",
    "Tessa's Tea House",
    "Corin's Archive Hall",
    "Whiskerburgh Guildhall",
    "Babana Caravanserai",
    "Mara's Bedroom",
    "Alderbrook Grand Terminal",
    "Memorial Hill Graveyard",
    "Silverfall Deepwood",
    "Briarmire Swamp",
    "Morwen's Bog Cottage"
};

const char * const HEARTH_REGION_NAMES[REGION_COUNT] = {
    "Emerald Heartland",
    "Sands of Babana",
    "Suncrest Paradise",
    "Frostmere North",
    "Canopy Wilds",
    "Cinderpeak Caldera",
    "Aetheris Citadel"
};

const char * const HEARTH_TOD_NAMES[4] = {
    "Morning",
    "Afternoon",
    "Dusk",
    "Moonlit Night"
};

const HearthFishInfo HEARTH_FISH_TABLE[HEARTH_FISH_SPECIES] = {
    { "Sun Carp",       18u, 22u, 0u, ZONE_HAMLET,       1u },
    { "Meadow Trout",   26u, 32u, 0u, ZONE_ALDERBROOK,   2u },
    { "Coral Snapper",  44u, 42u, 0u, ZONE_CORAL_COVE,   2u },
    { "Sewer Glow-Eel", 55u, 48u, 0u, ZONE_SEWERS,       3u },
    { "Golden Koi",     90u, 65u, 1u, 255u,              4u },
    { "Sunken Boot",     6u,  0u, 0u, 255u,              1u }
};

const HearthShopItem HEARTH_SHOP_ITEMS[HEARTH_SHOP_ITEM_COUNT] = {
    { "Sun Tonic",        "Heal +45 HP to party",      20u, 0u },
    { "Star Drop",        "Restore +15 MP to party",   28u, 1u },
    { "Familiar Treat",   "Full HP/MP + Serenade +14%",55u, 2u },
    { "River Lure",       "Wider reel bar + rare Koi", 60u, 3u },
    { "Glow Lure",        "Master lure for all piers", 120u,4u },
    { "Golden Babana",    "Sweet desert heal +70 HP",  32u, 5u },
    { "Cedar Wand",       "Rowan Wand: +4 ATK",        75u, 6u },
    { "Traveler's Cloak", "Rowan Cloak: +3 DEF +12HP", 85u, 7u },
    { "Sunstone Brooch",  "Rowan Charm: +6 MP +2 ATK", 95u, 8u }
};

/* Rowan's 3-Slot Equipment Catalog (Familiars remain equipment-free by design!) */
const HearthEquipInfo HEARTH_EQUIP_TABLE[HEARTH_EQUIP_COUNT] = {
    /* Slot 0: Wands (tiers 0..3) */
    { "Oak Twig Wand",    "Carved from Hollow Oak",     0u, 0u,  0,  0,  0,  0,   0u },
    { "Cedar Wand",       "Warm sun-cedar spell rod",   0u, 1u,  4,  0,  0,  2,  75u },
    { "Starwood Staff",   "Hums with twilight starfire",0u, 2u,  9,  1,  0,  5, 160u },
    { "Aether Scepter",   "Citadel magitek conduit",    0u, 3u, 15,  2,  0, 10, 280u },
    /* Slot 1: Cloaks (tiers 0..3) */
    { "Alderbrook Tunic", "Sturdy wool travel tunic",   1u, 0u,  0,  0,  0,  0,   0u },
    { "Traveler's Cloak", "Weathered forest ranger cape",1u,1u,  0,  3, 12,  0,  85u },
    { "Silverleaf Mantle","Woven with moonlight thread",1u, 2u,  1,  6, 24,  4, 175u },
    { "Sovereign Cape",   "Royal Aurelia gilded mantle",1u, 3u,  2, 10, 40,  8, 300u },
    /* Slot 2: Charms (tiers 0..3) */
    { "Grandma's Scarf",  "Keeps the mountain chill off",2u,0u,  0,  0,  0,  0,   0u },
    { "Sunstone Brooch",  "Warm amber gem of Sunhill",  2u, 1u,  2,  1,  4,  6,  95u },
    { "Moonlit Amulet",   "Calming charm of Whiskerbg", 2u, 2u,  2,  3, 10, 12, 185u },
    { "Hearthglass Crest","Resonates with twin worlds", 2u, 3u,  4,  4, 16, 18, 320u }
};

/* Rowan's Wizard's Companion Spellbook (Combat + Field / Story Spells) */
const HearthSpellInfo HEARTH_SPELL_TABLE[HEARTH_SPELL_COUNT] = {
    { "Ember Lance",     "Combat: Fiery Sun bolt",      6u, 0u, 1u },
    { "Mending Dew",     "Field/Battle: Party +45 HP",  7u, 1u, 1u },
    { "Take Heart",      "Story: Draw excess virtue",   0u, 1u, 0u },
    { "Give Heart",      "Story: Mend a broken heart",  0u, 1u, 0u },
    { "Gateway",         "Story: Open twin-world gate", 0u, 1u, 0u },
    { "Frostbolt",       "Combat: Piercing ice shard",  8u, 0u, 1u },
    { "Starflare",       "Combat: All-foe astral nova",12u, 0u, 1u },
    { "Waystone Recall", "Field: Warp to zone Waystone",8u, 1u, 0u }
};

/* Ni no Kuni PS3-Style Heart Locket: Max 1 piece of each of the 8 Virtues at a time! */
const HearthVirtueInfo HEARTH_VIRTUE_TABLE[HEARTH_VIRTUE_COUNT] = {
    { "Courage",     "Bravery to stand firm in shadow" },
    { "Kindness",    "Warmth shared freely with others" },
    { "Enthusiasm",  "Spark of joy for craft & journey" },
    { "Restraint",   "Calm patience before rash action" },
    { "Confidence",  "Steady belief in one's own stride" },
    { "Belief",      "Trust that tomorrow holds light" },
    { "Love",        "Enduring bond across two worlds" },
    { "Ambition",    "Drive to reach beyond the horizon" }
};

/* 16-Species Familiar Bestiary (Unlocks entry as you bond/capture each species!) */
const HearthBestiaryInfo HEARTH_BESTIARY_TABLE[HEARTH_BESTIARY_COUNT] = {
    { "Bramblekit",    "Heartland Glades",  "SUN",   SPR_FAMILIAR_BRAMBLE, 118, 22, 11 },
    { "Lumina",        "Hollow Sanctuary",  "STAR",  SPR_FAMILIAR_LUMINA,   92, 24,  9 },
    { "Emberfox",      "Alderbrook Woods",  "SUN",   SPR_EMBERFOX,         106, 25,  9 },
    { "Gloomcap",      "Windmill Meadow",   "STAR",  SPR_ENEMY_GLOOMCAP,    88, 15,  2 },
    { "Thornling",     "Bramblewood Edge",  "SUN",   SPR_ENEMY_THORNLING,   92, 16,  3 },
    { "Dusk Moth",     "Twilight Glades",   "STAR",  SPR_ENEMY_DUSK_MOTH,   82, 15,  2 },
    { "Gutter Rat",    "Sunken Sewers",     "SWORD", SPR_ENEMY_RAT,        100, 17,  3 },
    { "Mire Slime",    "Sewers & Swamp",    "STAR",  SPR_ENEMY_SLIME,       94, 16,  3 },
    { "Boar Halberd",  "Boarhold Citadel",  "SWORD", SPR_ENEMY_BOAR,       122, 19,  4 },
    { "Dune Scorpion", "Sands of Babana",   "SWORD", SPR_ENEMY_SCORPION,   108, 18,  4 },
    { "Coral Snapper", "Suncrest Paradise", "SUN",   SPR_ENEMY_CORAL_CRAB, 106, 17,  4 },
    { "Frost Yeti",    "Frostmere North",   "SUN",   SPR_ENEMY_FROST_YETI, 132, 20,  4 },
    { "Canopy Maw",    "Canopy Wilds",      "SUN",   SPR_ENEMY_JUNGLE_PLANT,118,19,  4 },
    { "Magma Golem",   "Cinderpeak Caldera","SUN",   SPR_ENEMY_MAGMA_GOLEM,144, 21,  5 },
    { "Aether Drone",  "Aetheris Citadel",  "STAR",  SPR_ENEMY_AETHER_DRONE,136,21,  5 },
    { "Tidal Serpent", "Evertale Oceans",   "STAR",  SPR_ENEMY_SEA_SERPENT,128, 19,  4 }
};

/* 6 Side Quests Journal Table (Mirrors HearthState.side_quests[0..5]) */
const HearthQuestInfo HEARTH_QUEST_TABLE[HEARTH_QUEST_COUNT] = {
    { "Station Brass Whistle", "Barnaby (Alderbrook)",  "Check the Brass Depot for Barnaby's whistle" },
    { "Millstone Flour",       "Maple (Alderbrook)",    "Bring fresh grain from Windmill Hamlet" },
    { "Sunhill Berry Tart",    "Tessa (Sunhill Market)","Deliver sweet berries to Tessa's Bakery" },
    { "Moon-Brie Delicacy",    "Guildmaster (Whiskerbg)","Aid the Mouse Guild for the Master Lure" },
    { "Golden Babana Crate",   "Zari (Babana Oasis)",   "Sample oasis Babanas in the desert dunes" },
    { "Briarmire Moon-Reeds",  "Morwen (Witch Cottage)","Gather 3 glowing reeds in Briarmire Swamp" }
};

/* 64-Step Signed Integer Sine Lookup Table (-127..+127) */
const int8_t HEARTH_SIN64[64] = {
       0,   12,   25,   37,   49,   60,   71,   81,
      90,   98,  106,  112,  117,  122,  125,  126,
     127,  126,  125,  122,  117,  112,  106,   98,
      90,   81,   71,   60,   49,   37,   25,   12,
       0,  -12,  -25,  -37,  -49,  -60,  -71,  -81,
     -90,  -98, -106, -112, -117, -122, -125, -126,
    -127, -126, -125, -122, -117, -112, -106,  -98,
     -90,  -81,  -71,  -60,  -49,  -37,  -25,  -12
};

/* Precomputed row offsets (y * 44) — eliminates ~2,000 software multiplies per zone load on 65816! */
static const uint16_t HEARTH_MAP_ROW_OFF[HEARTH_MAP_H] = {
       0u,   44u,   88u,  132u,  176u,  220u,  264u,
     308u,  352u,  396u,  440u,  484u,  528u,  572u,
     616u,  660u,  704u,  748u,  792u,  836u,  880u,
     924u,  968u, 1012u, 1056u, 1100u, 1144u, 1188u
};

/* Internal map helpers */
static void set_bg1(uint8_t *bg1, uint8_t *col, int x, int y, uint8_t t, uint8_t c) {
    uint16_t idx;
    if (x < 0 || y < 0 || x >= HEARTH_MAP_W || y >= HEARTH_MAP_H) return;
    idx = (uint16_t)(HEARTH_MAP_ROW_OFF[y] + (uint16_t)x);
    bg1[idx] = t;
    col[idx] = c;
}

static void set_bg2(uint8_t *bg2, int x, int y, uint8_t t) {
    if (x < 0 || y < 0 || x >= HEARTH_MAP_W || y >= HEARTH_MAP_H) return;
    bg2[HEARTH_MAP_ROW_OFF[y] + (uint16_t)x] = t;
}

static void fill_rect(uint8_t *bg1, uint8_t *col, int x0, int y0, int w, int h, uint8_t t, uint8_t c) {
    int y, x1, y1, sx, len;
    uint16_t off;
    if (w <= 0 || h <= 0) return;
    sx = (x0 < 0) ? 0 : x0;
    x1 = x0 + w;
    if (x1 > HEARTH_MAP_W) x1 = HEARTH_MAP_W;
    if (sx >= x1) return;
    len = x1 - sx;
    y = (y0 < 0) ? 0 : y0;
    y1 = y0 + h;
    if (y1 > HEARTH_MAP_H) y1 = HEARTH_MAP_H;
    for (; y < y1; y++) {
        off = (uint16_t)(HEARTH_MAP_ROW_OFF[y] + (uint16_t)sx);
        hearth_memset(bg1 + off, t, (uint16_t)len);
        hearth_memset(col + off, c, (uint16_t)len);
    }
}

static void place_tree(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int tx, int ty) {
    set_bg1(bg1, col, tx, ty, T_TREE_TRUNK, COL_SOLID);
    set_bg2(bg2, tx - 1, ty - 2, O_CANOPY_TL);
    set_bg2(bg2, tx,     ty - 2, O_OAK_TOP);
    set_bg2(bg2, tx + 1, ty - 2, O_CANOPY_TR);
    set_bg2(bg2, tx - 1, ty - 1, O_CANOPY_BL);
    set_bg2(bg2, tx,     ty - 1, O_OAK_CROWN);
    set_bg2(bg2, tx + 1, ty - 1, O_CANOPY_BR);
}

static void place_oak_sapling(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int tx, int ty) {
    set_bg1(bg1, col, tx, ty, T_TREE_TRUNK, COL_SOLID);
    set_bg2(bg2, tx, ty - 1, O_OAK_TOP);
}

static void place_oak_medium(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int tx, int ty) {
    set_bg1(bg1, col, tx, ty, T_TREE_TRUNK, COL_SOLID);
    set_bg2(bg2, tx,     ty - 2, O_OAK_TOP);
    set_bg2(bg2, tx - 1, ty - 1, O_CANOPY_BL);
    set_bg2(bg2, tx,     ty - 1, O_OAK_CROWN);
    set_bg2(bg2, tx + 1, ty - 1, O_CANOPY_BR);
}

static void place_oak_wide(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int tx, int ty) {
    /* Centered 2-tile-wide (32x16) ancient elder oak trunk directly beneath the 4-tile crown */
    set_bg1(bg1, col, tx,     ty, T_TREE_TRUNK, COL_SOLID);
    set_bg1(bg1, col, tx + 1, ty, T_TREE_TRUNK, COL_SOLID);
    set_bg2(bg2, tx - 1, ty - 2, O_CANOPY_TL);
    set_bg2(bg2, tx,     ty - 2, O_OAK_TOP);
    set_bg2(bg2, tx + 1, ty - 2, O_OAK_TOP);
    set_bg2(bg2, tx + 2, ty - 2, O_CANOPY_TR);
    set_bg2(bg2, tx - 1, ty - 1, O_CANOPY_BL);
    set_bg2(bg2, tx,     ty - 1, O_OAK_CROWN);
    set_bg2(bg2, tx + 1, ty - 1, O_OAK_CROWN);
    set_bg2(bg2, tx + 2, ty - 1, O_CANOPY_BR);
}

static void place_autumn_maple(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int tx, int ty) {
    int cx;
    set_bg1(bg1, col, tx, ty, T_MAPLE_TRUNK, COL_SOLID);
    set_bg2(bg2, tx,     ty - 2, O_MAPLE_TOP);
    set_bg2(bg2, tx - 1, ty - 1, O_MAPLE_TL);
    set_bg2(bg2, tx,     ty - 1, O_MAPLE_MID);
    set_bg2(bg2, tx + 1, ty - 1, O_MAPLE_TR);
    /* Full canopy collision prevents characters clipping into the middle of orange trees */
    if (tx >= 0 && tx < HEARTH_MAP_W && ty - 2 >= 0 && ty - 2 < HEARTH_MAP_H) {
        col[(ty - 2) * HEARTH_MAP_W + tx] = COL_SOLID;
    }
    if (ty - 1 >= 0 && ty - 1 < HEARTH_MAP_H) {
        for (cx = tx - 1; cx <= tx + 1; cx++) {
            if (cx >= 0 && cx < HEARTH_MAP_W) {
                col[(ty - 1) * HEARTH_MAP_W + cx] = COL_SOLID;
            }
        }
    }
}

static void place_alpine_pine(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int tx, int ty) {
    set_bg1(bg1, col, tx, ty, T_PINE_TRUNK, COL_SOLID);
    set_bg2(bg2, tx, ty - 1, O_PINE_TOP);
    /* Both tiles of evergreen pines are solid so characters never stand on top of branches */
    if (tx >= 0 && tx < HEARTH_MAP_W && ty - 1 >= 0 && ty - 1 < HEARTH_MAP_H) {
        col[(ty - 1) * HEARTH_MAP_W + tx] = COL_SOLID;
    }
}

static void place_cottage(uint8_t *bg1, uint8_t *bg2, uint8_t *col, int x0, int y0) {
    int x;
    fill_rect(bg1, col, x0, y0, 5, 1, T_ROOF_TOP, COL_SOLID);
    fill_rect(bg1, col, x0, y0 + 1, 5, 1, T_ROOF_BODY, COL_SOLID);
    set_bg1(bg1, col, x0,     y0 + 2, T_WALL_WOOD, COL_SOLID);
    set_bg1(bg1, col, x0 + 1, y0 + 2, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, x0 + 2, y0 + 2, T_WALL_DOOR, COL_SOLID);
    set_bg1(bg1, col, x0 + 3, y0 + 2, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, x0 + 4, y0 + 2, T_WALL_WOOD, COL_SOLID);
    for (x = x0; x < x0 + 5; x++) set_bg2(bg2, x, y0 + 1, O_ROOF_EAVE);
}

static void fill_perimeter(uint8_t *bg1, uint8_t *col, uint8_t border_tile) {
    int x, y;
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, 0, border_tile, COL_SOLID);
        set_bg1(bg1, col, x, 1, border_tile, COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, border_tile, COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, border_tile, COL_SOLID);
    }
    for (y = 0; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, border_tile, COL_SOLID);
        set_bg1(bg1, col, 1, y, border_tile, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, border_tile, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, border_tile, COL_SOLID);
    }
}

/* ============================================================================
 * ZONE 5: ROWAN'S CEDAR COTTAGE INTERIOR (Hearth, Rowan's Corner & Stairs Up)
 * ============================================================================ */
static void build_zone_rowan_home(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    /* Outer dark timber framing around snug centered interior */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_INTERIOR_WALL, COL_SOLID);

    /* Main Cottage Floor: Honey Cedar Planks (x=13..30, y=8..19) */
    fill_rect(bg1, col, 13, 8, 18, 12, T_WOOD_FLOOR, COL_WALKABLE);

    /* North Interior Wall with Windows & Crackling Stone Fireplace */
    set_bg1(bg1, col, 16, 7, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 23, 7, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 19, 7, T_FIREPLACE,   COL_SOLID);
    set_bg1(bg1, col, 20, 7, T_FIREPLACE,   COL_SOLID);

    /* Woven Burgundy & Gold Hearthside Rug */
    fill_rect(bg1, col, 18, 9, 4, 3, T_HEARTH_RUG, COL_WALKABLE);

    /* Open Left Sleeping Nook: Rowan's Patchwork Quilt Bed & Bedside Lantern */
    set_bg1(bg1, col, 14, 15, T_BED_QUILT,    COL_SOLID);
    set_bg1(bg1, col, 14, 16, T_BED_QUILT,    COL_SOLID);
    set_bg1(bg1, col, 14, 14, T_LANTERN_POST, COL_SOLID);

    /* Northeast Staircase Ascending to Grandma Mara's Upstairs Bedroom & Loft */
    set_bg1(bg1, col, 29, 8,  T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 29, 9,  T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 27, 8,  T_LANTERN_POST, COL_SOLID);

    /* Cozy Tea Table Corner & South Front Doorway Exit */
    set_bg1(bg1, col, 28, 17, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 29, 17, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 20, 20, T_WOOD_FLOOR,   COL_WALKABLE);
    set_bg1(bg1, col, 21, 20, T_WOOD_FLOOR,   COL_WALKABLE);
    set_bg1(bg1, col, 19, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 22, 19, T_LANTERN_POST, COL_SOLID);
}

/* ============================================================================
 * ZONE 24: GRANDMA MARA'S UPSTAIRS BEDROOM & KEEPSAKE ATTIC LOFT
 * ============================================================================ */
static void build_zone_rowan_upstairs(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_INTERIOR_WALL, COL_SOLID);

    /* Snug Sunlit Cedar Loft Floor (x=14..29, y=9..18) */
    fill_rect(bg1, col, 14, 9, 16, 10, T_WOOD_FLOOR, COL_WALKABLE);

    /* North Dormer Windows Overlooking Alderbrook Peaks */
    set_bg1(bg1, col, 17, 8, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 24, 8, T_WALL_WINDOW, COL_SOLID);

    /* Central Woven Burgundy & Gold Bedroom Rug */
    fill_rect(bg1, col, 19, 12, 5, 4, T_HEARTH_RUG, COL_WALKABLE);

    /* Grandma Mara's Quilt Bed & Lavender Window Planters (West Side) */
    set_bg1(bg1, col, 15, 11, T_BED_QUILT,    COL_SOLID);
    set_bg1(bg1, col, 15, 12, T_BED_QUILT,    COL_SOLID);
    set_bg1(bg1, col, 16, 10, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 15, 16, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 16, 16, T_FLOWER_BED,   COL_SOLID);

    /* Keepsake Nook: Grandma's Heirloom Cedar Chest (Northeast Side) */
    set_bg1(bg1, col, 26, 10, T_ATTIC_CHEST,  COL_SOLID);
    set_bg1(bg1, col, 25, 10, T_LANTERN_POST, COL_SOLID);

    /* Working Return Staircase Descending to Cottage Ground Floor (Southeast) */
    set_bg1(bg1, col, 28, 16, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 28, 17, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 27, 15, T_LANTERN_POST, COL_SOLID);
}

/* ============================================================================
 * ZONE 0: ALDERBROOK (Ground-Up Autumn Mountain Rail Town, Peaks & Brook)
 * ============================================================================ */
static void build_zone_alderbrook(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash, sy;
    uint16_t i;
    static const int8_t maples[][2] = {
        {4, 11}, {18, 11}, {34, 11}, {36, 18}, {38, 17},
        {5, 18}, {26, 18}, {37, 8}, {8, 24}, {10, 18}
    };
    static const int8_t pines[][2] = {
        {3, 7}, {3, 18}, {3, 23}, {20, 10}, {29, 10},
        {36, 7}, {39, 15}, {41, 16}, {10, 25}, {38, 25}, {40, 24}
    };
    static const int8_t boulders[][2] = {
        {7, 17}, {14, 17}, {20, 17}, {27, 17}, {33, 15},
        {5, 22}, {12, 22}, {25, 23}, {35, 20}, {38, 13}, {36, 10}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);

    /* Base Autumn Mountain Meadow */
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 31 + y * 57) & 15;
            if (hash == 13 && y > 8 && y < 24 && x > 3 && x < 40) {
                set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            } else {
                set_bg1(bg1, col, x, y, T_AUTUMN_GRASS, COL_WALKABLE);
            }
        }
    }

    /* Distant Alpine Mountain Horizon (Rows 0..2) & Granite Cliff Escarpment (Rows 3..4) */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 3, T_MTN_SKY, COL_SOLID);
    fill_rect(bg1, col, 0, 3, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 0, 4, HEARTH_MAP_W, 1, T_CLIFF_WALL,  COL_SOLID);

    /* Rocky West & East Mountain Flanks + Southern Pine Rim */
    for (y = 5; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL,  COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* Upper Mountain Rail Shelf: Iron Railway Tracks (y=5) & Station Platform (y=6..7) */
    fill_rect(bg1, col, 2, 5, 26, 1, T_RAIL_TRACK, COL_WALKABLE);
    fill_rect(bg1, col, 4, 6, 31, 2, T_ROCKY_PATH, COL_WALKABLE);
    /* Granite Retain Wall separating Rail Shelf from Pine Square, with 3 Stone Stairways */
    fill_rect(bg1, col, 2, 8, 33, 1, T_CLIFF_LEDGE, COL_SOLID);
    set_bg1(bg1, col, 14, 8, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 15, 8, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 25, 8, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 26, 8, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 30, 8, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 31, 8, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 32, 8, T_STONE_STAIRS, COL_WALKABLE);

    /* Alderbrook Station Master Booth (west end of platform) */
    place_cottage(bg1, bg2, col, 4, 6);
    set_bg1(bg1, col, 10, 7, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24, 7, T_LANTERN_POST, COL_SOLID);

    /* Alderbrook Grand Terminal Alpine Portico (east end of rail shelf, carved into mountain face!) */
    fill_rect(bg1, col, 28, 4, 7, 1, T_ROOF_TOP,  COL_SOLID);
    fill_rect(bg1, col, 28, 5, 7, 1, T_ROOF_BODY, COL_SOLID);
    for (x = 28; x <= 34; x++) set_bg2(bg2, x, 5, O_ROOF_EAVE);
    set_bg1(bg1, col, 28, 6, T_WALL_WOOD,     COL_SOLID);
    set_bg1(bg1, col, 29, 6, T_WALL_WINDOW,   COL_SOLID);
    set_bg1(bg1, col, 30, 6, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 31, 6, T_WALL_DOOR,     COL_SOLID);
    set_bg1(bg1, col, 32, 6, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 33, 6, T_WALL_WINDOW,   COL_SOLID);
    set_bg1(bg1, col, 34, 6, T_WALL_WOOD,     COL_SOLID);
    set_bg1(bg1, col, 29, 12, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 33, 12, T_LANTERN_POST, COL_SOLID);

    /* Central Pine Square & Rocky Mountain Lanes */
    fill_rect(bg1, col, 6, 9,  2, 5, T_ROCKY_PATH, COL_WALKABLE); /* Front walk to Barnaby's Depot */
    fill_rect(bg1, col, 0, 14, 8, 2, T_ROCKY_PATH, COL_WALKABLE); /* West Hillside Trail to Memorial Hill */
    set_bg1(bg1, col, 0, 16, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 1, 16, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 3, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 3, 16, T_LANTERN_POST, COL_SOLID);
    fill_rect(bg1, col, 7, 13, 28, 3, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 14, 9, 2, 5, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 25, 9, 2, 5, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 30, 9, 3, 4, T_ROCKY_PATH, COL_WALKABLE); /* Grand Terminal Avenue */
    fill_rect(bg1, col, 15, 16, 2, 9, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 29, 16, 2, 9, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 11, 24, 21, 2, T_ROCKY_PATH, COL_WALKABLE);

    /* Rowan & Grandma Mara's Cedar Cottage (x=9..13, y=10..12; door at 11,12) */
    place_cottage(bg1, bg2, col, 9, 10);
    set_bg1(bg1, col, 9,  13, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 13, 13, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 8,  13, T_LANTERN_POST, COL_SOLID);

    /* Maple's Mountain Bakery & General Store (x=22..26, y=10..12) */
    place_cottage(bg1, bg2, col, 22, 10);
    set_bg1(bg1, col, 21, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 27, 13, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 18, 14, T_SIGNPOST,     COL_SOLID);

    /* Winding Mountain Stream with Whitewater Rapids curving smoothly across the lower valley! */
    for (x = 2; x < HEARTH_MAP_W - 2; x++) {
        if (x < 12)      sy = 19;
        else if (x < 18) sy = 20;
        else if (x < 26) sy = 21;
        else if (x < 33) sy = 20;
        else             sy = 21;
        set_bg1(bg1, col, x, sy,     ((x & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, x, sy + 1, ((x & 1) != 0) ? T_RAPIDS : T_WATER, COL_WATER);
        /* 2-column smooth bend elbows so river banks curve without N/S seam discontinuities */
        if (x == 11) set_bg1(bg1, col, x, 21, T_WATER, COL_WATER);
        if (x == 12) set_bg1(bg1, col, x, 19, T_WATER, COL_WATER);
        if (x == 17) set_bg1(bg1, col, x, 22, T_WATER, COL_WATER);
        if (x == 18) set_bg1(bg1, col, x, 20, T_WATER, COL_WATER);
        if (x == 25) set_bg1(bg1, col, x, 20, T_WATER, COL_WATER);
        if (x == 26) set_bg1(bg1, col, x, 22, T_WATER, COL_WATER);
        if (x == 32) set_bg1(bg1, col, x, 22, T_WATER, COL_WATER);
        if (x == 33) set_bg1(bg1, col, x, 20, T_WATER, COL_WATER);
    }

    /* Two Sturdy N-S Timber Footbridges spanning the Winding Brook (walkable open approaches!) */
    for (x = 15; x <= 16; x++) {
        set_bg1(bg1, col, x, 20, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 21, T_BRIDGE, COL_WALKABLE);
    }
    for (x = 29; x <= 30; x++) {
        set_bg1(bg1, col, x, 20, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 21, T_BRIDGE, COL_WALKABLE);
    }

    /* Alderbrook Creek Fishing Platform (3x2 cedar deck over widened calm trout basin) */
    fill_rect(bg1, col, 20, 20, 5, 3, T_WATER, COL_WATER);
    fill_rect(bg1, col, 21, 18, 3, 1, T_AUTUMN_GRASS, COL_WALKABLE);
    fill_rect(bg1, col, 21, 19, 3, 2, T_DOCK_PIER, COL_WALKABLE);
    set_bg1(bg1, col, 20, 18, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24, 18, T_LANTERN_POST, COL_SOLID);

    /* Northeast Rocky Switchback Trail climbing toward Whispering Woods (East edge x=43, y=9..10) */
    fill_rect(bg1, col, 34, 13, 5, 2, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 37, 9,  7, 2, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 37, 11, 5, 3, T_ROCKY_PATH, COL_WALKABLE);
    set_bg1(bg1, col, 38, 11, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 39, 11, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 42, 11, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 43, 11, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 40, 8,  T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 40, 11, T_LANTERN_POST, COL_SOLID);

    /* Mossy Boulders, Crimson Autumn Maples & Dark Alpine Spruces */
    for (i = 0; i < sizeof(boulders) / sizeof(boulders[0]); i++) {
        set_bg1(bg1, col, boulders[i][0], boulders[i][1], T_BOULDER, COL_SOLID);
    }
    for (i = 0; i < sizeof(maples) / sizeof(maples[0]); i++) {
        place_autumn_maple(bg1, bg2, col, maples[i][0], maples[i][1]);
    }
    for (i = 0; i < sizeof(pines) / sizeof(pines[0]); i++) {
        place_alpine_pine(bg1, bg2, col, pines[i][0], pines[i][1]);
    }
}

/* ============================================================================
 * ZONE 6: WHISPERING WOODS (Rocky Autumn Forest, Rapids & 3 Lantern Shrines)
 * ============================================================================ */
static void build_zone_whispering_woods(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, rx, hash;
    uint16_t i;
    static const int8_t maples[][2] = {
        {6, 9}, {16, 8}, {28, 8}, {30, 13}, {8, 16},
        {9, 18}, {29, 21}, {39, 19}, {24, 23}, {5, 18}
    };
    static const int8_t pines[][2] = {
        {4, 7}, {11, 7}, {21, 7}, {31, 7}, {40, 8},
        {4, 14}, {17, 13}, {27, 12}, {39, 13}, {40, 23}, {10, 24}
    };
    static const int8_t boulders[][2] = {
        {8, 13}, {15, 16}, {20, 19}, {24, 12}, {28, 18},
        {32, 16}, {36, 12}, {34, 22}, {7, 19}, {13, 14}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 23 + y * 47) & 15;
            if (hash == 11 && y > 5 && y < 24 && x > 3 && x < 40) {
                set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            } else {
                set_bg1(bg1, col, x, y, T_AUTUMN_GRASS, COL_WALKABLE);
            }
        }
    }

    /* Northern Alpine Mountain Horizon & Granite Ridge */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 3, T_MTN_SKY,     COL_SOLID);
    fill_rect(bg1, col, 0, 3, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 0, 4, HEARTH_MAP_W, 1, T_CLIFF_WALL,  COL_SOLID);
    for (y = 5; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL,  COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* Foaming 3-Tile-Wide Mountain Rapids cascading smoothly from north ridge to south valley */
    for (y = 5; y < HEARTH_MAP_H - 2; y++) {
        rx = 23 - ((y - 5) >> 1);
        if (y == HEARTH_MAP_H - 3) rx = 14; /* Flush termination against southern cliff ledge */
        set_bg1(bg1, col, rx,     y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, rx + 1, y, ((y & 1) != 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, rx + 2, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
    }

    /* Winding Rocky Switchback Trail from SW Entry (x=0, y=20..22) -> Bridge -> 3 Shrines -> NE Pass (36..38,4) */
    fill_rect(bg1, col, 0,  20, 14, 3, T_ROCKY_PATH, COL_WALKABLE);
    set_bg1(bg1, col, 0, 23, T_CLIFF_LEDGE, COL_SOLID);
    set_bg1(bg1, col, 1, 23, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 11, 15,  4, 6, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 10, 10,  5, 6, T_ROCKY_PATH, COL_WALKABLE); /* Jasper's Camp Clearing */
    fill_rect(bg1, col, 15, 15, 19, 2, T_ROCKY_PATH, COL_WALKABLE); /* Rapids Log Bridge Crossing */
    fill_rect(bg1, col, 32,  9,  6, 8, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 36, 14,  8, 3, T_ROCKY_PATH, COL_WALKABLE); /* East Forest Fork to Silverfall Deepwood */
    set_bg1(bg1, col, 42, 17, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 43, 17, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 40, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 40, 17, T_LANTERN_POST, COL_SOLID);
    fill_rect(bg1, col, 36,  4,  3, 6, T_ROCKY_PATH, COL_WALKABLE); /* High Pass to Hollow Glade */
    set_bg1(bg1, col, 36, 4, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 37, 4, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 38, 4, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 36, 5, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 37, 5, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 38, 5, T_STONE_STAIRS, COL_WALKABLE);

    /* Rustic Timber Bridge over Forest Rapids (x=17..21, y=15..16) */
    for (x = 17; x <= 21; x++) {
        set_bg1(bg1, col, x, 14, T_BRIDGE_RAIL_N, COL_SOLID);
        set_bg1(bg1, col, x, 15, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 16, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 17, T_BRIDGE_RAIL_S, COL_SOLID);
    }

    /* 3 Stone Lantern Shrine Clearings along the Woods Trail (dark/unlit by default until Rowan lights them!) */
    fill_rect(bg1, col, 11, 16, 3, 3, T_SHRINE_FLOOR, COL_WALKABLE);
    set_bg1(bg1, col, 12, 17, T_LANTERN_UNLIT, COL_SOLID); /* Shrine 0 */

    fill_rect(bg1, col, 25, 14, 3, 3, T_SHRINE_FLOOR, COL_WALKABLE);
    set_bg1(bg1, col, 26, 15, T_LANTERN_UNLIT, COL_SOLID); /* Shrine 1 */

    fill_rect(bg1, col, 32,  8, 3, 3, T_SHRINE_FLOOR, COL_WALKABLE);
    set_bg1(bg1, col, 33,  9, T_LANTERN_UNLIT, COL_SOLID); /* Shrine 2 */

    /* Trail Signpost & Campfire Lantern */
    set_bg1(bg1, col, 7, 20, T_SIGNPOST, COL_SOLID);
    set_bg1(bg1, col, 11, 10, T_FIREPLACE, COL_SOLID);

    /* Mossy Boulders, Autumn Maples & Alpine Spruces */
    for (i = 0; i < sizeof(boulders) / sizeof(boulders[0]); i++) {
        set_bg1(bg1, col, boulders[i][0], boulders[i][1], T_BOULDER, COL_SOLID);
    }
    for (i = 0; i < sizeof(maples) / sizeof(maples[0]); i++) {
        place_autumn_maple(bg1, bg2, col, maples[i][0], maples[i][1]);
    }
    for (i = 0; i < sizeof(pines) / sizeof(pines[0]); i++) {
        place_alpine_pine(bg1, bg2, col, pines[i][0], pines[i][1]);
    }
}

/* ============================================================================
 * ZONE 7: HOLLOW GLADE (High-Ridge Sanctuary, Alpine Vista & Monumental Oak)
 * ============================================================================ */
static void build_zone_hollow_glade(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    /* Airy, natural multi-size woodland glade: wide elder oaks, broad oaks,
     * medium rounded oaks, young saplings, evergreens, shrubs & mossy stones. */
    static const int8_t wide_oaks[][2] = {
        {7, 10}, {7, 23}, {33, 10}, {31, 21}
    };
    static const int8_t broad_oaks[][2] = {
        {14, 10}, {28, 11}, {15, 22}, {26, 24}, {37, 15}
    };
    static const int8_t medium_oaks[][2] = {
        {5, 16}, {13, 16}, {11, 25}, {27, 17}, {36, 24}
    };
    static const int8_t sapling_oaks[][2] = {
        {11, 12}, {16, 12}, {17, 19}, {25, 10}, {30, 14}, {34, 18}
    };
    static const int8_t pines[][2] = {
        {5, 11}, {17, 9}, {38, 10}, {38, 20}
    };
    static const int8_t bushes[][2] = {
        {10, 11}, {15, 14}, {26, 14}, {33, 14}, {16, 24}, {29, 24}
    };
    static const int8_t boulders[][2] = {
        {7, 18}, {13, 18}, {18, 23}, {24, 21}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 17 + y * 37) & 15;
            if (hash == 9 && y > 8 && y < 24 && x > 6 && x < 37) {
                set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            } else {
                set_bg1(bg1, col, x, y, T_AUTUMN_GRASS, COL_WALKABLE);
            }
        }
    }

    /* Panoramic 5-Row Alpine Peak Skyline & Horseshoe Cliff Escarpment */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 5, T_MTN_SKY,     COL_SOLID);
    fill_rect(bg1, col, 0, 5, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 0, 6, HEARTH_MAP_W, 1, T_CLIFF_WALL,  COL_SOLID);
    for (y = 7; y < HEARTH_MAP_H; y++) {
        fill_rect(bg1, col, 0, y, 4, 1, T_CLIFF_WALL, COL_SOLID);
        fill_rect(bg1, col, HEARTH_MAP_W - 4, y, 4, 1, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL,  COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* South Entry Stairway from Whispering Woods (x=20..22, y=24..27) */
    fill_rect(bg1, col, 20, 18, 3, 10, T_ROCKY_PATH, COL_WALKABLE);
    set_bg1(bg1, col, 20, 24, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 21, 24, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 22, 24, T_STONE_STAIRS, COL_WALKABLE);

    /* Tranquil Highland Spring on the Western Ledge */
    fill_rect(bg1, col, 8, 14, 4, 4, T_WATER, COL_WATER);
    set_bg1(bg1, col, 9,  15, T_RAPIDS, COL_WATER);
    set_bg1(bg1, col, 10, 16, T_RAPIDS, COL_WATER);

    /* Natural Mossy Glade Clearing & The Monumental 7x5 Great Hollow Oak! */
    fill_rect(bg1, col, 19, 13, 5, 3, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 20, 12, 3, 7, T_ROCKY_PATH, COL_WALKABLE);
    /* Monumental 7x5 Great Hollow Oak Footprint (112x80px continuous tree art!) */
    fill_rect(bg1, col, 19, 7,  5, 1, T_HOLLOW_OAK, COL_SOLID); /* Upper Crown Dome */
    fill_rect(bg1, col, 18, 8,  7, 1, T_HOLLOW_OAK, COL_SOLID); /* Wide Lush Canopy */
    fill_rect(bg1, col, 18, 9,  7, 1, T_HOLLOW_OAK, COL_SOLID); /* Overhanging Boughs & Limbs */
    fill_rect(bg1, col, 19, 10, 5, 1, T_HOLLOW_OAK, COL_SOLID); /* Furrowed Trunk & Upper Arch */
    fill_rect(bg1, col, 18, 11, 7, 1, T_HOLLOW_OAK, COL_SOLID); /* Sprawling Roots & Glowing Portal */
    set_bg1(bg1, col, 17, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 25, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 19, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 23, 19, T_LANTERN_POST, COL_SOLID);

    for (i = 0; i < sizeof(boulders) / sizeof(boulders[0]); i++) {
        set_bg1(bg1, col, boulders[i][0], boulders[i][1], T_BOULDER, COL_SOLID);
    }
    for (i = 0; i < sizeof(bushes) / sizeof(bushes[0]); i++) {
        set_bg1(bg1, col, bushes[i][0], bushes[i][1], T_BUSH, COL_SOLID);
    }
    for (i = 0; i < sizeof(wide_oaks) / sizeof(wide_oaks[0]); i++) {
        place_oak_wide(bg1, bg2, col, wide_oaks[i][0], wide_oaks[i][1]);
    }
    for (i = 0; i < sizeof(broad_oaks) / sizeof(broad_oaks[0]); i++) {
        place_tree(bg1, bg2, col, broad_oaks[i][0], broad_oaks[i][1]);
    }
    for (i = 0; i < sizeof(medium_oaks) / sizeof(medium_oaks[0]); i++) {
        place_oak_medium(bg1, bg2, col, medium_oaks[i][0], medium_oaks[i][1]);
    }
    for (i = 0; i < sizeof(sapling_oaks) / sizeof(sapling_oaks[0]); i++) {
        place_oak_sapling(bg1, bg2, col, sapling_oaks[i][0], sapling_oaks[i][1]);
    }
    for (i = 0; i < sizeof(pines) / sizeof(pines[0]); i++) {
        place_alpine_pine(bg1, bg2, col, pines[i][0], pines[i][1]);
    }
}

/* ============================================================================
 * ZONE 1: WINDMILL HAMLET & WHISPERING MEADOW (Evertale Hub + Creek Pier)
 * ============================================================================ */
void hearth_build_sandbox_map(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash, curve, rx;
    uint16_t i;
    static const int8_t trees[][2] = {
        {3, 5}, {3, 10}, {3, 20}, {8, 24},
        {9, 5}, {22, 5}, {28, 4}, {34, 5},
        {39, 5}, {24, 18}, {35, 24}, {40, 23}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);

    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 37 + y * 73) & 15;
            if (hash == 0 || hash == 5) set_bg1(bg1, col, x, y, T_GRASS_ALT, COL_WALKABLE);
            else if (hash == 11 && x > 3 && x < HEARTH_MAP_W - 4 && y > 3 && y < HEARTH_MAP_H - 4)
                set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            else set_bg1(bg1, col, x, y, T_GRASS, COL_WALKABLE);
        }
    }

    fill_perimeter(bg1, col, T_BUSH);

    /* Winding Creek */
    for (y = 2; y < HEARTH_MAP_H - 2; y++) {
        curve = (y < 10) ? -1 : ((y > 20) ? 1 : 0);
        rx = 19 + curve;
        set_bg1(bg1, col, rx - 1, y, T_WATER, COL_WATER);
        set_bg1(bg1, col, rx,     y, T_WATER, COL_WATER);
        set_bg1(bg1, col, rx + 1, y, T_WATER, COL_WATER);
    }

    /* Windmill Hamlet Plaza, Roads & Clean West Road Exit to Evertale Globe */
    fill_rect(bg1, col, 6, 10, 10, 8, T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 7, 17, 5, 4, T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 0, 12, 7, 3, T_DIRT, COL_WALKABLE); /* West exit road to Evertale Globe */
    set_bg1(bg1, col, 2, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 2, 15, T_LANTERN_POST, COL_SOLID);
    fill_rect(bg1, col, 15, 12, 3, 3, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 21, 12, 14, 3, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 25, 8, 2, 5, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 13, 18, 3, 5, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 15, 21, 13, 2, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 27, 14, 2, 8, T_DIRT, COL_WALKABLE);

    /* Timber Bridge */
    for (x = 18; x <= 20; x++) {
        set_bg1(bg1, col, x, 11, T_BRIDGE_RAIL_N, COL_SOLID);
        set_bg1(bg1, col, x, 12, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 13, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 14, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 15, T_BRIDGE_RAIL_S, COL_SOLID);
    }

    /* Creekside Fishing Platform jutting east over a widened calm meadow pool */
    fill_rect(bg1, col, 21, 16, 1, 5, T_WATER, COL_WATER);
    fill_rect(bg1, col, 16, 17, 2, 2, T_DOCK_PIER, COL_WALKABLE);
    fill_rect(bg1, col, 18, 17, 2, 3, T_DOCK_PIER, COL_WALKABLE);
    set_bg1(bg1, col, 17, 16, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 17, 19, T_LANTERN_POST, COL_SOLID);

    /* Shallow Pebble Ford */
    for (x = 19; x <= 21; x++) {
        set_bg1(bg1, col, x, 21, T_FORD, COL_SHALLOW);
        set_bg1(bg1, col, x, 22, T_FORD, COL_SHALLOW);
    }

    /* Stone Windmill */
    fill_rect(bg1, col, 5, 4, 3, 2, T_WINDMILL_ROOF, COL_SOLID);
    fill_rect(bg1, col, 5, 6, 3, 3, T_WINDMILL_WALL, COL_SOLID);
    set_bg1(bg1, col, 6, 8, T_WINDMILL_DOOR, COL_SOLID);

    /* Cozy Timber Cottage */
    place_cottage(bg1, bg2, col, 11, 4);

    /* Flower beds, lamps, signpost & fences */
    set_bg1(bg1, col, 11, 7, T_FLOWER_BED, COL_SOLID);
    set_bg1(bg1, col, 15, 7, T_FLOWER_BED, COL_SOLID);
    set_bg1(bg1, col, 10, 9, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 16, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 16, 15, T_SIGNPOST, COL_SOLID);
    for (x = 3; x <= 6; x++) set_bg1(bg1, col, x, 22, T_FENCE, COL_SOLID);
    for (x = 11; x <= 13; x++) set_bg1(bg1, col, x, 23, T_FENCE, COL_SOLID);

    /* Tall Rustling Wildgrass */
    fill_rect(bg1, col, 23, 6, 4, 3, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 29, 5, 5, 4, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 23, 16, 4, 4, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 29, 17, 5, 5, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 35, 20, 4, 3, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 3, 15, 3, 3, T_TALL_GRASS, COL_TALL_GRASS);

    /* Ancient Stone Shrine */
    fill_rect(bg1, col, 35, 9, 6, 9, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 37, 12, 3, 3, T_SHRINE_RUNE, COL_WALKABLE);
    set_bg1(bg1, col, 35, 9, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 40, 9, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 35, 17, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 40, 17, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 35, 11, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 35, 15, T_SHRINE_PILLAR, COL_SOLID);
    set_bg2(bg2, 35, 12, O_SHRINE_ARCH);
    set_bg2(bg2, 35, 13, O_SHRINE_ARCH);
    set_bg2(bg2, 35, 14, O_SHRINE_ARCH);

    for (i = 0; i < sizeof(trees) / sizeof(trees[0]); i++) {
        place_tree(bg1, bg2, col, trees[i][0], trees[i][1]);
    }
}

/* ============================================================================
 * ZONE 2: WHISKERBURGH (Bright Anthropomorphic Mouse Market Town + Canal Pier)
 * ============================================================================ */
static void build_zone_whiskerburgh(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    static const int8_t trees[][2] = {
        {4, 5}, {4, 21}, {38, 6}, {39, 19}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 19 + y * 41) & 15;
            if (hash == 3) set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            else if (hash == 7) set_bg1(bg1, col, x, y, T_GRASS_ALT, COL_WALKABLE);
            else set_bg1(bg1, col, x, y, T_GRASS, COL_WALKABLE);
        }
    }
    fill_perimeter(bg1, col, T_BUSH);

    /* Grand Cobblestone Market Plaza & West Entry Road */
    fill_rect(bg1, col, 0, 12, 10, 3, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 8, 7, 28, 12, T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 20, 2, 4, 6, T_COBBLE, COL_WALKABLE); /* Road to Northern Sewer Grate */

    /* Northern Sewer Grate Entrance (21..22, 2..3) — stone steps anchored onto stone apron */
    fill_rect(bg1, col, 20, 2, 4, 2, T_SHRINE_FLOOR, COL_WALKABLE);
    set_bg1(bg1, col, 21, 2, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 22, 2, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 20, 2, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 23, 2, T_SHRINE_PILLAR, COL_SOLID);
    set_bg2(bg2, 21, 2, O_SHRINE_ARCH);
    set_bg2(bg2, 22, 2, O_SHRINE_ARCH);

    /* Mouse Market Buildings: Mayor Brie's Hall, Barnaby's Shop & Cheese Bakery */
    place_cottage(bg1, bg2, col, 10, 5);
    place_cottage(bg1, bg2, col, 27, 5);
    place_cottage(bg1, bg2, col, 33, 9);

    /* Market Lanterns, Flower Beds & Signpost */
    set_bg1(bg1, col, 9, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20, 9, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24, 9, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 31, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 16, 13, T_SIGNPOST, COL_SOLID);
    set_bg1(bg1, col, 10, 8, T_FLOWER_BED, COL_SOLID);
    set_bg1(bg1, col, 14, 8, T_FLOWER_BED, COL_SOLID);
    set_bg1(bg1, col, 27, 8, T_FLOWER_BED, COL_SOLID);
    set_bg1(bg1, col, 31, 8, T_FLOWER_BED, COL_SOLID);

    /* Southern Sparkling Market Canal & T-Shaped Cedar Fishing Platform (20, 21) */
    fill_rect(bg1, col, 6, 21, 32, 4, T_WATER, COL_WATER);
    fill_rect(bg1, col, 19, 19, 3, 2, T_DOCK_PIER, COL_WALKABLE);
    fill_rect(bg1, col, 18, 21, 5, 2, T_DOCK_PIER, COL_WALKABLE);
    set_bg1(bg1, col, 18, 20, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 22, 20, T_LANTERN_POST, COL_SOLID);

    for (i = 0; i < sizeof(trees) / sizeof(trees[0]); i++) {
        place_tree(bg1, bg2, col, trees[i][0], trees[i][1]);
    }
}

/* ============================================================================
 * ZONE 3: SUNKEN SEWERS (Dark Lantern-Lit Tunnels, Runoff Canals & King Muckmaw)
 * ============================================================================ */
static void build_zone_sewers(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y;

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    /* Fill solid damp stone walls first, then carve lantern-lit chambers */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_SHRINE_PILLAR, COL_SOLID);

    /* Main North-South Vault & East-West Conduits */
    fill_rect(bg1, col, 18, 2, 8, 24, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 6, 10, 32, 8, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 6, 18, 10, 8, T_SHRINE_FLOOR, COL_WALKABLE);  /* West Cistern Fishing Chamber */
    fill_rect(bg1, col, 30, 18, 9, 6, T_SHRINE_FLOOR, COL_WALKABLE);  /* East Chest Vault */
    fill_rect(bg1, col, 15, 3, 14, 6, T_SHRINE_FLOOR, COL_WALKABLE);  /* King Muckmaw Boss Hall */

    /* Glowing Runoff Canals + Stone Bridges */
    fill_rect(bg1, col, 7, 13, 30, 2, T_WATER, COL_WATER);
    fill_rect(bg1, col, 7, 21, 8, 4, T_WATER, COL_WATER); /* Cistern Fishing Pool */
    for (x = 20; x <= 23; x++) {
        set_bg1(bg1, col, x, 13, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 14, T_BRIDGE, COL_WALKABLE);
    }
    for (x = 10; x <= 12; x++) {
        set_bg1(bg1, col, x, 13, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 14, T_BRIDGE, COL_WALKABLE);
    }
    for (x = 32; x <= 34; x++) {
        set_bg1(bg1, col, x, 13, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 14, T_BRIDGE, COL_WALKABLE);
    }
    /* Cistern Cedar Fishing Platform (3x2 deck with water-edge pilings over glowing pool) */
    fill_rect(bg1, col, 9, 20, 3, 2, T_DOCK_PIER, COL_WALKABLE);

    /* Stone Stairways & Flickering Wall Sconces */
    set_bg1(bg1, col, 21, 25, T_STONE_STAIRS, COL_WALKABLE); /* South Exit -> Whiskerburgh */
    set_bg1(bg1, col, 22, 25, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 21, 2,  T_STONE_STAIRS, COL_WALKABLE); /* North Sluice -> Boarhold */
    set_bg1(bg1, col, 22, 2,  T_STONE_STAIRS, COL_WALKABLE);
    set_bg2(bg2, 21, 2, O_SHRINE_ARCH);
    set_bg2(bg2, 22, 2, O_SHRINE_ARCH);

    /* Lantern Sconces lining corridors for atmospheric light pools */
    set_bg1(bg1, col, 19, 23, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24, 23, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 19, 16, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24, 16, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 8,  19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 12, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 33, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 17, 6,  T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 26, 6,  T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20, 21, T_SIGNPOST, COL_SOLID);

    /* Decorative stone ribs overhead */
    for (y = 8; y <= 20; y += 6) {
        set_bg2(bg2, 20, y, O_SHRINE_ARCH);
        set_bg2(bg2, 23, y, O_SHRINE_ARCH);
    }
}

/* ============================================================================
 * ZONE 4: BOARHOLD CITADEL & TWILIGHT SHRINE (Pig Knights & Arc Boss Ironfang)
 * ============================================================================ */
static void build_zone_boarhold(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y;

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_DIRT, COL_WALKABLE);
    fill_perimeter(bg1, col, T_SHRINE_PILLAR);

    /* Sandstone Citadel Bailey & Forged Cobble Causeway */
    fill_rect(bg1, col, 5, 5, 22, 18, T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 20, 22, 4, 4, T_COBBLE, COL_WALKABLE); /* South Sluice Entry */
    set_bg1(bg1, col, 21, 25, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 22, 25, T_STONE_STAIRS, COL_WALKABLE);

    /* Pig Provision Hall & Armory Barracks */
    place_cottage(bg1, bg2, col, 7, 5);
    place_cottage(bg1, bg2, col, 16, 5);

    /* Brass Braziers & Royal Rampart Pillars */
    for (y = 9; y <= 21; y += 4) {
        set_bg1(bg1, col, 6, y, T_LANTERN_POST, COL_SOLID);
        set_bg1(bg1, col, 25, y, T_LANTERN_POST, COL_SOLID);
    }
    set_bg1(bg1, col, 14, 15, T_SIGNPOST, COL_SOLID);

    /* Iron Moat separating Outer Bailey from Lord Ironfang's Twilight Sanctum */
    for (y = 2; y < HEARTH_MAP_H - 2; y++) {
        set_bg1(bg1, col, 28, y, T_WATER, COL_WATER);
        set_bg1(bg1, col, 29, y, T_WATER, COL_WATER);
    }
    for (x = 28; x <= 29; x++) {
        set_bg1(bg1, col, x, 11, T_BRIDGE_RAIL_N, COL_SOLID);
        set_bg1(bg1, col, x, 12, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 13, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 14, T_BRIDGE, COL_WALKABLE);
        set_bg1(bg1, col, x, 15, T_BRIDGE_RAIL_S, COL_SOLID);
    }

    /* Eastern Twilight Shrine Sanctum (Lord Ironfang Boss Arena!) */
    fill_rect(bg1, col, 31, 6, 10, 15, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 35, 11, 4, 5, T_SHRINE_RUNE, COL_WALKABLE);
    set_bg1(bg1, col, 31, 6,  T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 40, 6,  T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 31, 20, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 40, 20, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 33, 9,  T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 33, 17, T_LANTERN_POST, COL_SOLID);
    set_bg2(bg2, 31, 12, O_SHRINE_ARCH);
    set_bg2(bg2, 31, 13, O_SHRINE_ARCH);
    set_bg2(bg2, 31, 14, O_SHRINE_ARCH);
}

/* ============================================================================
 * 512x384 FULL-TOROIDAL EVERTALE GLOBE (Zero-RAM Pure-ROM Streaming!)
 *
 * Backed by a 128x96 ROM macro-biome grid (each cell = 4x4 tiles, 12,384 bytes in ROM,
 * 0 bytes in RAM!). Every platform streams cells on demand via hearth_globe_cell().
 *
 * 7 Organic Continents across the Toroidal Globe (X mod 512, Y mod 384):
 *  0: Emerald Heartland (Center-West)  — 8 Landmarks (Hollow Oak .. Timber Pier) + River
 *  1: Sands of Babana   (South-East)   — Sweeping dunes, Caravan Road, Obelisk Ruins, Oasis
 *  2: Suncrest Paradise (South-West)   — Crescent Coral Lagoon, Lagoon Pier, Seaside Ruins
 *  3: Frostmere North   (Far North)    — Glacial fjords, Noel Village, Fjord Pier, Ice Shrine
 *  4: Canopy Wilds      (East)         — Amazon delta, Treetop Boardwalk, Stepped Temple
 *  5: Cinderpeak Caldera(North-West)   — Supervolcano crater, Obsidian Lava Bridge, Gatehouse
 *  6: Aetheris Citadel  (North-East)   — Star-harbor fortress, Grand Magitek Causeways, Spire
 * ============================================================================ */
static const char GLOBE_MACRO_ROWS[HEARTH_ATLAS_H][HEARTH_ATLAS_W + 1] = {
/* 00 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 01 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 02 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 03 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 04 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~IIIIIIIIIIIIIIIIIIIIIIIIIIII~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 05 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~IIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 06 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~IIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 07 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~IIIIIIIIIIIIIIIIIIIIIiiiiiiiiiiiiiiiiiiiIIIIIIIIIIIIIIIIIIIIIIII~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 08 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~IIIIIIIIIIIIIIIIIIIIIIIIiiiiiiiiiiiiiiiiiiiIIIIIIIIIIIIIIIIIIIIIIIIII~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 09 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~iiiIIIIIIIIIIIIIIiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiIIIIIIIIIIIIIIIiiiii~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 10 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~~~~",
/* 11 */ "~~~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~~~",
/* 12 */ "~~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~~",
/* 13 */ "~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~",
/* 14 */ "~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiiiii~~~~~iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii~~~~~iiiiiiiiiiiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~",
/* 15 */ "~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiiiii~~~~~iiiiiiiiiiiiii~~~~~iiiiiiiiiiiii~~~~~~~~iiiiiiiiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~~",
/* 16 */ "~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiiiiiiii~~~~~~~~iiiiiiiiii~~~~~~~~~~~~iiiiiiiii~~~~~~~~~~~~iiiiiiiiiiii~~~~~~~~~~~~~~~~~~~~~~~~",
/* 17 */ "~~~~~~~~~~~~~~~~~~~~~~~iiiiiiiiiiiiii~~~~~~~~~~~~iiiiiii~~~~~~~~~~~~~~~~~~iiiiii~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 18 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~iiiiiii~~~~~~~~~~~~~~~~iii~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 19 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 20 */ "~~~~~~~vvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 21 */ "~~~~~~vvvvvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~TTTTTT~~~~~~~",
/* 22 */ "~~~~~vvvvvvvvvvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~TTTTTTT~~~~~~~~~~TTttttttTT~~~~~",
/* 23 */ "~~~~~vvvvvvvvVVVVvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~TTtttttttTt~~~~~~~TttttttttttT~~~~",
/* 24 */ "~~~~~vvvvvVVVVVVVVVvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~TtttttttttttttttttttttttttttttT~~~~",
/* 25 */ "~~~~~vvvvVVvvvvvvvvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~tttttttttttttttttttttttttttttttT~~~~",
/* 26 */ "~~~~~vvvVVvvvvvvvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ttttttttttttttttttttttttttttttT~~~~~",
/* 27 */ "~~~~~~VVVvvvvvvvvvvvvv~~~~~~~~~~~~~~~~~~~~~~~~~~~~~mmmmmmmmm~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~tttttttttttttttttttttttttttttttT~~~~~",
/* 28 */ "~~~~~~VVvvvvvvvvvvvvv~~~~~~~~~~~~~~~~~~~~~~~mmmmmmmmmmmmmmmmmmm~~~~~~~~~~~~~~~~~~~~~~~~~~~~tttttttttTtttttttttttttTttttttT~~~~~~",
/* 29 */ "~~~~~~VVvvvvllvvvvvvv~~~~~~~~~~~~~~~~~~~~~mmmmmmmmmmmmmmmmmmmmmmmm~~~~~~~~~~~~~~~~~~~~~~~~~tttttttttttttttttttttttttttttT~~~~~~~",
/* 30 */ "~~~~~VVVvvvllllvvvvvvv~~~~~~~~~~~~~~~~~~mmmmmmmmmmmmmmmmmmmmmmmmmmmm~~~~~~~~~~~~~~~~~~~~~~~~ttttttttttttttttttttttttttttT~~~~~~~",
/* 31 */ "~~~~~VVVvvvllllvvvvvvv~~~~~~~~~~~~~~~~~~mmmmmmmgggggggggggmmmmmmmmmg~~~~~~~~~~~~~~~~~~~~~~~~~~tttttttttttttttttttttttttttT~~~~~~",
/* 32 */ "~~~~~VVVvvvllllvvvvvvvvv~~~~~~~~~~~~~~~~bgggggggggggggggggggggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~ttttttttttttttttttttttttttT~~~~~~",
/* 33 */ "~~~~~VVVvvvllllvvvvvvvvvvv~~~~~~~~~~~~~~~bggggggggggggggggggggggggggb~bbbbbbb~~~~~~~~~~~~~~~~~~~tttttttttttttttttttttttttt~~~~~~",
/* 34 */ "~~~~~VVVvvvvllvvvvvvvvvvvvv~~~~~~~~~~~~~~bgggggghhhhhhhhhhgggggggggggbgggggggbb~~~~~~~~~~~~~~~~~tttttttttttttttttttttttttt~~~~~~",
/* 35 */ "~~~~~vvvvvvvllvvvvVVVvvvvvvv~~~~~~~~~~~~~bgggghhhhhhhhhhhhhhgggggggggggggggggggbb~~~~~~~~~~~~~~~~ttt~~~tttttttttttTtttttttt~~~~~",
/* 36 */ "~~~~vvvvvvvvllvvvvVVVvvvvvvvv~~~~~~~~~~~~bgggghhhhhhhhhhhhhhgggggggghhhhhggggggggb~~~~~~~~~~~~~~~~~~~~~~~ttttttttttttttttttt~~~~",
/* 37 */ "~~~~vvvvvvvvllvvvvVVVvvvvvvvv~~~~~~~~~~~~bgggghhhhhhhhhhhhhhgggggghhhhhhhhhgggggggb~~~~~~~~~~~~~~~~~~~~~~~tttttttttttttttttt~~~~",
/* 38 */ "~~~~vvvvvvvvllvvvvvvvvvvvvvvv~~~~~~~~~~~~bgffffhhhhhhhhhhhhgggggghhhhhhhhhhhgggggggb~~~~~~~~~~~~~~~~~~~~~~tttttttttttttttttt~~~~",
/* 39 */ "~~~~vvvvvvvvvvvvvvvvvvvvvvvvv~~~~~~~~~~~bgfffffffghhhhhhggggggggghhhhhhhhhhhgggggggb~~~~~~~~~~~~~~~~~~~~~~ttttttttttttttttt~~~~~",
/* 40 */ "~~~~vvvvvvvvvvvvvvvvvvvvvvvv~~~~~~~~bbbbggfffffffggggggggggggggggghhhhhhhhhggggggggb~~~~~~~~~~~~~~~~~~~~~~ttttttttttttttttt~~~~~",
/* 41 */ "~~~~~vvvvvvvvvv~vvvvvvvvvvv~~~~~~~bbgggggggfffffggggggggggggggggggghhhhhhhgggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~tttttttt~~~~~~~",
/* 42 */ "~~~~~~vvvvvvvv~~~vvvvvvvvv~~~~~~bbggggggggggggggggggggggggggggggggggghhhgggggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 43 */ "~~~~~~~vvvvvv~~~~~~vvvv~~~~~~~~bggggggggggggggggggggggggggggggggggggggfffgggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 44 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggggggggggggggggggggggggggggggggggggfffffgggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 45 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggggggggggggggggggggggggggggggggggggfffffggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 46 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bggggggggggggggggggggggggggggggggggggggggfffffggggbb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 47 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggggfffgggggggggggggggggggffffgggggggfffffgbbb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 48 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggfffffffggggggggggggggggffffffgggfffffffgb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~jjjjj~~~~~~~~~~~~~~~",
/* 49 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggfffffffggggggggggggggggffffffgggggfffggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjj~~~~~~~~~~~~",
/* 50 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggfffffffggggggggggggggggffffffggggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjj~~~~~~~~~~",
/* 51 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggfffffffgggggggggggggggggffffgggggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjj~~~~~~~~~",
/* 52 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bggggggggfffggggggggggggggggggggggggggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjj~~~~~~~~",
/* 53 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggggfggggggggggggggggggggggggggggggggggb~~~~~~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjj~~~~~~~",
/* 54 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bgggggggggggggggggggggggggggggggggggggggggggb~~~~~~~~~~~~~~~~~~~~~~~JJJJjjjjjjjjjjjjjjjjjj~~~~~~~",
/* 55 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbgggggggggggggggggggggggggbbbbgggggggggggggbb~~~~~~~~~~~~~~~~~~~~JJJJJJjjjjjjjjjjjjjjjjj~~~~~~~",
/* 56 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbgggggggggggbbbbbbbbbbbb~~~~bgggggggggggggb~~~~~~~~~~~~~~jjjjjjJJJJJJJjjjjjjjjjjjjjjjj~~~~~~~",
/* 57 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbgggggggbb~~~sssssssss~~~~~bbgggggggggbb~~~~~~~~~~~~~jjjjjjjjjJJJJJjjjjjjjJJJJJjjjjj~~~~~~~",
/* 58 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbbbbbb~sssssssssssssssss~~~bbbbbbbbb~~~~~~~~~~~~~~jjjjjjjjjjjJJJjjjjjjjjJJJJJjjjj~~~~~~~~",
/* 59 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~sssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjJJJJJJJjjj~~~~~~~~",
/* 60 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~sssssssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjJJJJJjjjjj~~~~~~~",
/* 61 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~sssssssssssssssssssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjJJJJJjjjjj~~~~~~~",
/* 62 */ "~~~~~~~~~~~~~~~~~~~~~~~~~ssssssssssssssssssssssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjjjjjj~~~~~~~~~~~~",
/* 63 */ "~~~~~~~~~~~~~~~~~~~~~~~~~sssssssssssssssssssssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjjjj~~~~~~~~~~~~~",
/* 64 */ "~~~~~~~~~~~~~~~~~~~~~~~~~ssssssssssssssss~sssssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjjjj~~~~~~~~~~~~~",
/* 65 */ "~~~~~~~~~~~~~~~~~~~~~~~ssssssssssssssppppppppssssssssssssssssssssss~~~~~~~~~~~~~~~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjjj~~~~~~~~~~~~~",
/* 66 */ "~~~~~~~~~~~~~~~~~~~~~~srrrrrrrrrrrsspppppppppppssssssssssssssssssss~~~~~~~~~bbbbbb~~~~~~~~~jjjjjjjjjjjjjjjjjjjjjjjj~~~~~~~~~~~~~",
/* 67 */ "~~~~~~~~~~~~~~ppppppppp~rrrrrrrrrrppppppppppppppsssssssssssssssssss~bb~~~bbbddddddbbb~~~~~~~~~jjjjjjjjjjjjjjjjJJJjj~~~~~~~~~~~~~",
/* 68 */ "~~~~~~~~~~~~ppppppppppprrrrrrrrrrrppppppppppppppsssssssssssssbbbbbbbddbbbddddddddddddb~~~~~~~~~jjjjjjjjjjjjjjJJJJJjj~~~~~~~~~~~~",
/* 69 */ "~~~~~~~~~~~pppppppppppprrrrrrrrrrrpppppppppppppprsssssssssssbddddddddddddddddddddddddb~~~~~~~~~jjjJJJjjjjjjjjJJJJJjjjj~~~~~~~~~~",
/* 70 */ "~~~~~~~~~~pppppppppppppprrrrrrrrrppppppppppppppprssssssssss~dddddddddddddddddddddddddb~~~~~~~~~~jJJJJJjjjjjjjJJJJJjjjj~~~~~~~~~~",
/* 71 */ "~~~~~~~~~~ppppppppppppppprrrrrrrpppppppppppppppprsssssssssssbddddddddddddddddddddddddb~~~~~~~~~jJJJJJJJjjjjjjjJJJjjjj~~~~~~~~~~~",
/* 72 */ "~~~~~~~~~pppppppppppppppppppppppppppppppppppppprrssssssssss~~bdddddddddddddddddddddddb~~~~~~~~jjjJJJJJjjjjjjjjjj~~~~~~~~~~~~~~~~",
/* 73 */ "~~~~~~~~~pppppppppppppppppppppppppppppppppppppprrssssssss~~~~bddddddddddddddddddddddb~~~~~~~~~jjjjJJJjjjjjjjjj~~~~~~~~~~~~~~~~~~",
/* 74 */ "~~~~~~~~~pppppppppppppppppppppppppppppppppppppprrssssssss~~~~bdddddddddddddddddddddb~~~~~~~~~jjjjjjjjjjjjjjjjj~~~~~~~~~~~~~~~~~~",
/* 75 */ "~~~~~~~~~ppppppppppppppppppppppppppppppppppppprrrssssssss~~~~bdddddddddddddddddddbbb~~~~~~~~~jjjjjjjjjjjjjjjjj~~~~~~~~~~~~~~~~~~",
/* 76 */ "~~~~~~~~~ppppppppppppppppppppppppppppppppppppprrrssssssss~~~bdddddooooodddddddddb~~~~~~~~~~~~~jjjjjjjjjjjjjjjj~~~~~~~~~~~~~~~~~~",
/* 77 */ "~~~~~~~~~ppppppppppppppppppppppppppppppppppppsrrrsssssss~~~bdddddooooooodddddddb~~~~~~~~~~~~~~jjjjjjjjjjjjjj~~~~~~~~~~~~~~~~~~~~",
/* 78 */ "~~~~~~~~~~pppppppppppppppppppppppppppppppppp~srrrssssssbbbbddddddooooooodddddddb~~~~~~~~~~~~~~~~jjjjjjjjjj~~~~~~~~~~~~~~~~~~~~~~",
/* 79 */ "~~~~~~~~~~ppppppppppppppppppppppppppppppppp~~~srrssssbbddddddddddooooooodddddddb~~~~~~~~~~~~~~~~~~~jjj~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 80 */ "~~~~~~~~~pppppppppppppppppppppppppp~~~pppp~~~~~ssssssbddddddddddddoooooddddddddb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 81 */ "~~~~~~~~ppppppppppppppppppppppppp~~~~~~~~~~~~~~~~~~~~bdddddddddddddddddddddddddb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 82 */ "~~~~~~~ppppppppppppppppppppppppp~~~~~~~~~~~~~~~~~~~~~bddddddddddddddddddddddddddb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 83 */ "~~~~~~~ppppppppppppppppppppppppp~~~~~~~~~~~~~~~~~~~~~bdddddddddddddddddddddddddddbbb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 84 */ "~~~~~~~~ppppppppppppppppppppppp~~~~~~~~~~~~~~~~~~~~~~~bddddddddddddddddddddddddddddd~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 85 */ "~~~~~~~~ppppppppppppp~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bdddddddddddddddddddddddddddb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 86 */ "~~~~~~~~~~ppppppppp~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbdddddddddddddddddddddddddb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 87 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbbbbbbbbbbbbdddddddddddb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 88 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bddddddddbb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 89 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~bbbbbbbb~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 90 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 91 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 92 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 93 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 94 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
/* 95 */ "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~"
};

/* 14 Major Globe Landmarks Across All 7 Continents */
const HearthGlobeLandmark HEARTH_GLOBE_LANDMARKS[HEARTH_GLOBE_LANDMARK_COUNT] = {
    /* Emerald Heartland (0..7) */
    { 146u, 216u, REGION_HEARTLAND, ZONE_HOLLOW_GLADE,   22u, 14u,  0u, 1u, "Hollow Oak Gate" },
    { 156u, 176u, REGION_HEARTLAND, ZONE_HAMLET,          3u, 13u,  1u, 1u, "Windmill Hamlet" },
    { 208u, 168u, REGION_HEARTLAND, ZONE_SUNHILL_MARKET, 22u, 24u,  1u, 1u, "Sunhill Market" },
    { 208u, 134u, REGION_HEARTLAND, ZONE_CASTLE_GATE,    22u, 24u,  2u, 1u, "Castle Aurelia" },
    { 268u, 180u, REGION_HEARTLAND, ZONE_BRAMBLE_EDGE,    5u, 14u,  3u, 1u, "Bramblewood Crossing" },
    { 264u, 212u, REGION_HEARTLAND, ZONE_SUNKEN_RUINS,    6u, 13u,  4u, 1u, "Sunken Watchtower" },
    { 284u, 152u, REGION_HEARTLAND, ZONE_WHISKERBURGH,    4u, 14u,  1u, 1u, "Whiskerburgh" },
    { 218u, 228u, REGION_HEARTLAND, ZONE_TIMBER_PIER,    22u,  6u,  5u, 1u, "Heartland Timber Pier" },
    /* Suncrest Paradise (8) */
    { 104u, 296u, REGION_PARADISE,  ZONE_CORAL_COVE,     22u,  8u,  6u, 1u, "Suncrest Coral Cove" },
    /* Sands of Babana (9) */
    { 272u, 312u, REGION_DESERT,    ZONE_BABANA_OASIS,   22u, 24u,  7u, 1u, "Oasis of Babana" },
    /* Outer 4 Continents — Preview Landmarks (10..13) */
    { 256u,  48u, REGION_FROSTMERE, 255u,                 0u,  0u,  8u, 0u, "Frostmere Noel Village" },
    { 424u, 256u, REGION_CANOPY,    255u,                 0u,  0u,  9u, 0u, "Canopy Treetop Village" },
    {  68u, 128u, REGION_VOLCANO,   255u,                 0u,  0u, 10u, 0u, "Cinderpeak Caldera Gate" },
    { 432u, 128u, REGION_AETHERIS,  255u,                 0u,  0u, 11u, 0u, "Aetheris Citadel Spire" }
};

/* 24 Ambient Biome Fauna Sprites Streamed by Proximity on the Toroidal Globe */
const HearthGlobeFauna HEARTH_GLOBE_FAUNA[HEARTH_GLOBE_FAUNA_COUNT] = {
    /* Sands of Babana — Camels */
    { 252u, 294u, SPR_FAUNA_CAMEL,   REGION_DESERT,    0u },
    { 288u, 302u, SPR_FAUNA_CAMEL,   REGION_DESERT,   12u },
    { 248u, 326u, SPR_FAUNA_CAMEL,   REGION_DESERT,   24u },
    { 302u, 292u, SPR_FAUNA_CAMEL,   REGION_DESERT,   36u },
    /* Suncrest Paradise — Glowing Coral Reef Wisps (unique to Paradise!) */
    {  76u, 296u, SPR_FAMILIAR_LUMINA, REGION_PARADISE,  4u },
    { 128u, 314u, SPR_FAMILIAR_LUMINA, REGION_PARADISE, 18u },
    {  92u, 316u, SPR_FAMILIAR_LUMINA, REGION_PARADISE, 30u },
    { 144u, 296u, SPR_FAMILIAR_LUMINA, REGION_PARADISE, 42u },
    /* Frostmere North — Penguins */
    { 200u,  46u, SPR_FAUNA_PENGUIN, REGION_FROSTMERE, 2u },
    { 232u,  52u, SPR_FAUNA_PENGUIN, REGION_FROSTMERE,14u },
    { 278u,  46u, SPR_FAUNA_PENGUIN, REGION_FROSTMERE,26u },
    { 312u,  50u, SPR_FAUNA_PENGUIN, REGION_FROSTMERE,38u },
    { 156u,  52u, SPR_FAUNA_PENGUIN, REGION_FROSTMERE,50u },
    { 356u,  46u, SPR_FAUNA_PENGUIN, REGION_FROSTMERE, 8u },
    /* Canopy Wilds — Jungle Monkeys */
    { 398u, 246u, SPR_FAUNA_MONKEY,  REGION_CANOPY,    6u },
    { 446u, 250u, SPR_FAUNA_MONKEY,  REGION_CANOPY,   20u },
    { 408u, 272u, SPR_FAUNA_MONKEY,  REGION_CANOPY,   34u },
    { 434u, 278u, SPR_FAUNA_MONKEY,  REGION_CANOPY,   48u },
    /* Aetheris Citadel — Hovering Magitek Robots */
    { 408u, 114u, SPR_FAUNA_ROBOT,   REGION_AETHERIS,  0u },
    { 456u, 118u, SPR_FAUNA_ROBOT,   REGION_AETHERIS, 16u },
    { 418u, 140u, SPR_FAUNA_ROBOT,   REGION_AETHERIS, 32u },
    { 454u, 140u, SPR_FAUNA_ROBOT,   REGION_AETHERIS, 44u },
    /* Cinderpeak Caldera — Ancient Obsidian Sentinels (Death Mountain guardians, zero robots!) */
    {  44u, 114u, SPR_NPC_SENTINEL,  REGION_VOLCANO,  10u },
    {  86u, 152u, SPR_NPC_SENTINEL,  REGION_VOLCANO,  28u }
};

static uint8_t macro_char_to_region(char c, uint8_t mx, uint8_t my) {
    if (c == 'i' || c == 'I') return REGION_FROSTMERE;
    if (c == 'v' || c == 'V' || c == 'l') return REGION_VOLCANO;
    if (c == 't' || c == 'T') return REGION_AETHERIS;
    if (c == 'j' || c == 'J') return REGION_CANOPY;
    if (c == 'd' || c == 'o') return REGION_DESERT;
    if (c == 'p' || c == 'r') return REGION_PARADISE;
    if (c == 'g' || c == 'h' || c == 'f' || c == 'm') return REGION_HEARTLAND;
    if (c == 'b') {
        if (my >= 62u) return (mx < 48u) ? REGION_PARADISE : REGION_DESERT;
        return REGION_HEARTLAND;
    }
    /* Ocean / Shallows infer nearest continent band cleanly for seamless audio/palette transitions */
    if (my <= 19u) return REGION_FROSTMERE;
    if (my <= 44u) {
        if (mx < 30u) return REGION_VOLCANO;
        if (mx >= 88u) return REGION_AETHERIS;
        return REGION_HEARTLAND;
    }
    if (my <= 60u) {
        if (mx >= 86u) return REGION_CANOPY;
        return REGION_HEARTLAND;
    }
    if (mx >= 86u && my <= 82u) return REGION_CANOPY;
    if (mx < 48u) return REGION_PARADISE;
    if (mx < 86u) return REGION_DESERT;
    return REGION_HEARTLAND;
}

/* Multiply-free 129-byte-stride lookup: my * 129 + mx == (my << 7) + my + mx (zero __mulhi3 on SNES 65816!) */
#define GLOBE_MACRO_CHAR(mx, my) \
    ((&GLOBE_MACRO_ROWS[0][0])[((uint16_t)(my) << 7) + (uint16_t)(my) + (uint16_t)(mx)])

uint8_t hearth_globe_atlas_cell(uint8_t mx, uint8_t my) {
    char c;
    mx = (uint8_t)(mx & 127u);
    while (my >= (uint8_t)HEARTH_ATLAS_H) my = (uint8_t)(my - (uint8_t)HEARTH_ATLAS_H);
    c = GLOBE_MACRO_CHAR(mx, my);
    switch (c) {
        case '~': return 0u; /* Deep Cobalt Ocean */
        case 's': return 1u; /* Turquoise Shallows (Raftable) */
        case 'r': return 2u; /* Coral Reef Shoals (Raftable) */
        case 'g': case 'h': case 'f': case 'm': return 3u; /* Emerald Heartland */
        case 'b': return (my >= 62u) ? ((mx < 48u) ? 5u : 4u) : 3u;
        case 'd': case 'o': return 4u; /* Sands of Babana */
        case 'p': return 5u; /* Suncrest Paradise */
        case 'i': case 'I': return 6u; /* Frostmere North */
        case 'j': case 'J': return 7u; /* Canopy Wilds */
        case 'v': case 'V': case 'l': return 8u; /* Cinderpeak Caldera */
        case 't': case 'T': return 9u; /* Aetheris Citadel */
        default:  return 0u;
    }
}

#if !defined(HEARTH_TARGET_SNES)
/* Zoomed-out 128x96 Regional Map of Alderbrook Valley (Real World Chapter 1)
 * Clean organic silhouettes matching the Evertale World Atlas style & 0..9 palette:
 *   0=Alpine Ridge/Valley Backdrop, 1=River/Waterfalls/Marsh Pools, 3=Valley Meadow,
 *   4=Valley Road/Autumn Gold/Hollow Oak, 6=Snow Peaks, 7=Deep Pine Forest,
 *   8=Terracotta Roofs (Town/Terminal/Witch Hut), 9=Mountain Railway */
uint8_t hearth_alderbrook_atlas_cell(uint8_t mx, uint8_t my) {
    int16_t dx, dy, dist2, ridge_y, snow_y, south_y, river_y, road_y, rail_y;

    /* Smooth organic northern alpine peaks (3 sweeping snow-capped summits) */
    {
        int16_t p1 = (int16_t)mx - 22;
        int16_t p2 = (int16_t)mx - 54;
        int16_t p3 = (int16_t)mx - 102;
        int16_t a1 = (p1 < 0) ? (int16_t)(-p1) : p1;
        int16_t a2 = (p2 < 0) ? (int16_t)(-p2) : p2;
        int16_t a3 = (p3 < 0) ? (int16_t)(-p3) : p3;
        int16_t peak = 0;
        if (a1 < 22 && (22 - a1) > peak) peak = (int16_t)(22 - a1);
        if (a2 < 16 && (16 - a2) > peak) peak = (int16_t)(16 - a2);
        if (a3 < 24 && (24 - a3) > peak) peak = (int16_t)(24 - a3);
        ridge_y = (int16_t)(15 + (peak >> 1));
        snow_y  = (int16_t)(ridge_y - 6);
        if (mx < 10u) ridge_y = (int16_t)(ridge_y + (int16_t)(10u - mx) * 2);
        if (mx > 118u) ridge_y = (int16_t)(ridge_y + (int16_t)(mx - 118u) * 2);
    }

    /* Hollow Glade circular sunlit alcove carved into northern pines at (73, 25) */
    dx = (int16_t)mx - 73;
    dy = (int16_t)my - 25;
    dist2 = (int16_t)(dx * dx + dy * dy);
    if (dist2 <= 125) {
        if (dist2 <= 12) return 4u; /* Ancient Hollow Oak golden canopy */
        if (dist2 <= 62) return 3u; /* Sunlit emerald clearing */
        if (my >= 31u && mx >= 72u && mx <= 74u) return 4u; /* Trail opening into glade */
        return 7u;                  /* Encircling pine alcove */
    }

    /* Smooth valley outer basin (deep alpine slate framing like Evertale's ocean border) */
    south_y = 82;
    if (mx < 14u) south_y = (int16_t)(south_y - (int16_t)(14u - mx));
    if (mx > 114u) south_y = (int16_t)(south_y - (int16_t)(mx - 114u));
    if ((int16_t)my < snow_y && mx >= 10u && mx <= 118u) return 6u; /* Snow-capped alpine peaks */
    if ((int16_t)my < ridge_y || (int16_t)my > south_y) return 0u;  /* Deep alpine slate framing */
    if (mx < 5u || mx > 122u) return 0u;

    /* Silverfall Waterfalls cascading cleanly from northern peaks down to plunge pool (92, 54) */
    if (mx >= 90u && mx <= 93u && my >= 16u && my <= 54u) return 1u;
    dx = (int16_t)mx - 92;
    dy = (int16_t)my - 54;
    if (dx * dx + dy * dy <= 20) return 1u;

    /* Clean Mountain Railway curving from western alpine pass into Alderbrook Grand Terminal */
    rail_y = (int16_t)(43 + ((mx > 30u) ? 3 : ((int16_t)mx - 30) / 8));
    if (mx >= 7u && mx <= 50u && (int16_t)my >= rail_y && (int16_t)my <= rail_y + 1) {
        return 9u;
    }

    /* Winding Alderbrook River flowing from Silverfall Pool west past Town & east to Briarmire */
    if (mx < 56u) {
        river_y = (int16_t)(67 + (((int16_t)mx - 36) * ((int16_t)mx - 36)) / 240);
    } else if (mx < 92u) {
        river_y = (int16_t)(67 - ((int16_t)(mx - 56u) * 13) / 36);
    } else {
        river_y = (int16_t)(54 + ((int16_t)(mx - 92u) * 10) / 24);
    }
    if (mx >= 12u && mx <= 116u && (int16_t)my >= river_y - 2 && (int16_t)my <= river_y + 2) {
        if ((mx >= 31u && mx <= 33u) || (mx >= 45u && mx <= 47u)) return 4u; /* Town bridges */
        return 1u;
    }

    /* Valley Road: Memorial Hill -> Alderbrook -> Whispering Woods -> Silverfall -> Briarmire */
    road_y = (int16_t)(57 + ((mx >= 30u && mx <= 52u) ? 1 : 0));
    if (mx >= 14u && mx <= 114u && (int16_t)my >= road_y - 1 && (int16_t)my <= road_y + 1) {
        return 4u;
    }
    /* North trail from Whispering Woods up to Hollow Glade */
    if (my >= 33u && my <= 57u) {
        int16_t tx = (int16_t)(72 + ((my < 45u) ? 1 : 0));
        if ((int16_t)mx >= tx - 1 && (int16_t)mx <= tx + 1) return 4u;
    }
    /* Station spur road in Alderbrook */
    if (mx >= 46u && mx <= 49u && my >= 47u && my <= 58u) return 4u;

    /* Terracotta Roofs: Grand Terminal, Steam Depot, Rowan's Cottage, Bakery, Morwen's Hut */
    if (mx >= 44u && mx <= 52u && my >= 44u && my <= 48u) return 8u; /* Grand Terminal */
    if (mx >= 29u && mx <= 33u && my >= 50u && my <= 53u) return 8u; /* Steam Depot */
    if (mx >= 34u && mx <= 38u && my >= 53u && my <= 56u) return 8u; /* Rowan's Cottage */
    if (mx >= 41u && mx <= 45u && my >= 53u && my <= 56u) return 8u; /* Maple's Bakery */
    if (mx >= 112u && mx <= 117u && my >= 54u && my <= 57u) return 8u; /* Morwen's Hut */

    /* Memorial Hill (clean golden autumn hill on the west) */
    dx = (int16_t)mx - 17;
    dy = (int16_t)my - 57;
    if (dx * dx + dy * dy * 2 <= 140) return 4u;
    if (dx * dx + dy * dy * 2 <= 210) return 3u;

    /* Alderbrook Town sunlit emerald valley meadow */
    dx = (int16_t)mx - 41;
    dy = (int16_t)my - 58;
    if (dx * dx + dy * dy * 2 <= 430) return 3u;

    /* Briarmire Swamp (clean organic turquoise/slate bog lagoons on the east) */
    dx = (int16_t)mx - 107;
    dy = (int16_t)my - 65;
    if (dx * dx + dy * dy * 2 <= 135) return 1u;
    dx = (int16_t)mx - 114;
    dy = (int16_t)my - 69;
    if (dx * dx + dy * dy * 2 <= 90) return 1u;
    dx = (int16_t)mx - 102;
    dy = (int16_t)my - 54;
    if (dx * dx + dy * dy * 2 <= 55) return 1u;

    /* Whispering Woods & Silverfall Deepwood rich pine forest */
    return 7u;
}
#endif

uint8_t hearth_globe_region_at(uint16_t tx, uint16_t ty) {
    uint8_t mx = (uint8_t)((tx & 511u) >> 2);
    uint16_t y = ty;
    uint8_t my;
    while (y >= HEARTH_GLOBE_H) y = (uint16_t)(y - HEARTH_GLOBE_H);
    my = (uint8_t)(y >> 2);
    return macro_char_to_region(GLOBE_MACRO_CHAR(mx, my), mx, my);
}

/* Fast ASCII -> base collision LUT for macro globe tiles (0xFF = hash-dependent: 'o','p','v') */
static const uint8_t GLOBE_CHAR_BASE_COL[128] = {
    4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4, /* 0..15 */
    4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4, /* 16..31 */
    4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4, /* 32..47 */
    4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4, /* 48..63 */
    4,4,4,4,4,4,4,4,4,               /* 64..72: @..H */
    1,                               /* 73: 'I' -> COL_SOLID */
    1,                               /* 74: 'J' -> COL_SOLID */
    4,4,4,4,4,4,4,4,4,               /* 75..83: K..S */
    1,                               /* 84: 'T' -> COL_SOLID */
    4,                               /* 85: 'U' */
    1,                               /* 86: 'V' -> COL_SOLID */
    4,4,4,4,4,4,4,4,4,4,             /* 87..96: W..` */
    4,                               /* 97: 'a' */
    0,                               /* 98: 'b' -> COL_WALKABLE */
    4,                               /* 99: 'c' */
    0,                               /* 100: 'd' -> COL_WALKABLE */
    4,                               /* 101: 'e' */
    1,                               /* 102: 'f' -> COL_SOLID */
    0,                               /* 103: 'g' -> COL_WALKABLE */
    0,                               /* 104: 'h' -> COL_WALKABLE */
    0,                               /* 105: 'i' -> COL_WALKABLE */
    0,                               /* 106: 'j' -> COL_WALKABLE */
    4,                               /* 107: 'k' */
    5,                               /* 108: 'l' -> COL_LAVA */
    1,                               /* 109: 'm' -> COL_SOLID */
    4,                               /* 110: 'n' */
    255,                             /* 111: 'o' -> hash-dependent */
    255,                             /* 112: 'p' -> hash-dependent */
    4,                               /* 113: 'q' */
    3,                               /* 114: 'r' -> COL_SHALLOW */
    3,                               /* 115: 's' -> COL_SHALLOW */
    0,                               /* 116: 't' -> COL_WALKABLE */
    4,                               /* 117: 'u' */
    255,                             /* 118: 'v' -> hash-dependent */
    4,4,4,4,4,4,                     /* 119..124: w..| */
    4,                               /* 125: '}' */
    4,                               /* 126: '~' -> COL_WATER */
    4                                /* 127 */
};

/* Pruned Emerald Heartland (x=140..290, y=128..231) landmark, road & river overlay.
 * Splits by tight Y-bands so 90%+ of Heartland tiles take only 2-5 comparisons! */
static void globe_apply_heartland(uint16_t x, uint16_t y, uint8_t *p_bg1, uint8_t *p_bg2, uint8_t *p_col) {
    if (y <= 155u) {
        /* Northern Heartland: Castle Aurelia (208,134), King's Highway, Whiskerburgh (284,152) */
        if (x >= 205u && x <= 211u) {
            if (y >= 134u && x >= 207u && x <= 209u) { *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE; }
            if (y == 134u && (x == 206u || x == 210u)) {
                *p_bg1 = T_LANTERN_POST; *p_col = COL_SOLID;
            } else if ((y == 134u && (x == 205u || x == 211u)) || (y == 135u && (x == 206u || x == 210u))) {
                *p_bg1 = T_GRASS; *p_col = COL_WALKABLE;
            } else if (y == 133u) {
                /* Grand White-Marble Castle Aurelia Base & Arched Portcullis Gatehouse */
                if (x == 208u) *p_bg1 = T_WINDMILL_DOOR;
                else if (x == 205u || x == 207u || x == 209u || x == 211u) *p_bg1 = T_SHRINE_PILLAR;
                else *p_bg1 = T_WORLD_TOWN;
                *p_col = COL_SOLID;
            } else if (y == 132u) {
                *p_bg1 = (x == 208u) ? T_SHRINE_PILLAR : T_WORLD_TOWN;
                *p_col = COL_SOLID;
            } else if (y == 131u) {
                if (x == 205u || x == 211u) {
                    *p_bg1 = T_WORLD_CASTLE; *p_col = COL_SOLID;
                } else if (x >= 207u && x <= 209u) {
                    *p_bg1 = T_WORLD_TOWN; *p_col = COL_SOLID;
                }
            } else if (y == 130u && x == 208u) {
                *p_bg1 = T_WORLD_CASTLE; *p_col = COL_SOLID;
            }
        } else if (x >= 267u && x <= 286u) {
            if (y >= 152u && y <= 153u) { *p_bg1 = T_DIRT; *p_col = COL_WALKABLE; }
            if (y >= 153u && x <= 269u) { *p_bg1 = T_DIRT; *p_col = COL_WALKABLE; }
            if (x >= 282u) {
                if (y == 149u && x >= 283u && x <= 285u) {
                    *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID;
                } else if (y == 150u) {
                    *p_bg1 = (x >= 283u && x <= 285u) ? T_ROOF_BODY : T_ROOF_TOP;
                    *p_col = COL_SOLID;
                } else if (y == 151u) {
                    if (x == 284u) *p_bg1 = T_WALL_DOOR;
                    else if (x == 283u || x == 285u) *p_bg1 = T_WALL_WOOD;
                    else *p_bg1 = T_WALL_WINDOW;
                    *p_col = COL_SOLID;
                }
            }
        }
        return;
    }
    if (y <= 182u) {
        /* Central Heartland: Windmill Hamlet (156,176), Sunhill Market (208,168), River + Bridge, Bramblewood (268,180) */
        if (x >= 155u && x <= 157u) {
            if (y >= 176u) { *p_bg1 = T_DIRT; *p_col = COL_WALKABLE; }
            else if (y == 175u) {
                *p_bg1 = (x == 156u) ? T_WINDMILL_DOOR : T_WALL_WINDOW;
                *p_col = COL_SOLID;
            } else if (y == 174u) {
                *p_bg1 = (x == 156u) ? T_WINDMILL_WALL : T_ROOF_TOP;
                *p_col = COL_SOLID;
            } else if (y == 173u && x == 156u) {
                *p_bg1 = T_WINDMILL_ROOF;
                *p_col = COL_SOLID;
            }
            return;
        }
        /* Grand East-West Royal Road (y=176..178) */
        if (y >= 176u && y <= 178u && x >= 155u && x <= 269u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        }
        /* Scenic Heartland River (x=235..237) crossed by Grand Royal Bridge at y=176..178 */
        if (x >= 235u && x <= 237u && y >= 158u) {
            if (y >= 176u && y <= 178u) {
                *p_bg1 = T_BRIDGE; *p_col = COL_WALKABLE;
            } else {
                *p_bg1 = T_WORLD_SHALLOW; *p_col = COL_SHALLOW;
            }
            return;
        }
        if (x >= 206u && x <= 210u) {
            if (x >= 207u && x <= 209u) { *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE; }
            if (y == 165u && x >= 207u && x <= 209u) {
                *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID;
            } else if (y == 166u) {
                *p_bg1 = (x >= 207u && x <= 209u) ? T_ROOF_BODY : T_ROOF_TOP;
                *p_col = COL_SOLID;
            } else if (y == 167u) {
                if (x == 208u) *p_bg1 = T_WALL_DOOR;
                else if (x == 207u || x == 209u) *p_bg1 = T_WALL_WOOD;
                else *p_bg1 = T_WALL_WINDOW;
                *p_col = COL_SOLID;
            } else if (y == 168u && (x == 206u || x == 210u)) {
                *p_bg1 = T_FLOWER_BED; *p_col = COL_SOLID;
            }
        } else if (x >= 267u && x <= 269u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
            if (y == 179u && x == 268u) { *p_bg1 = T_SHRINE_PILLAR; *p_col = COL_SOLID; }
            else if (y == 180u) { *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE; }
        }
        return;
    }
    if (y <= 205u) {
        /* Wide Central-South Meadow: 3 north-south roads + meandering Heartland River */
        if (x >= 155u && x <= 157u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        } else if (x >= 207u && x <= 209u) {
            *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE;
        } else if (x >= 267u && x <= 269u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        } else if (x >= 235u && x <= 237u) {
            *p_bg1 = T_WORLD_SHALLOW; *p_col = COL_SHALLOW;
        }
        return;
    }
    /* Southern Heartland (y = 206..231): Hollow Oak (146,216), Sunken Watchtower (264,212), Timber Pier (218,228) */
    if (y <= 225u) {
        /* King's Highway bend east onto Timber Pier Harbor Road (y=206..208) */
        if (y <= 208u && x >= 207u && x <= 219u) {
            *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE;
        }
        if (x >= 217u && x <= 219u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        }
        /* Southern Woodland Road (y=216..218) linking Hollow Oak -> Timber Pier -> River Bridge -> Watchtower */
        if (y >= 216u && y <= 218u && x >= 146u && x <= 269u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        }
        if (x >= 155u && x <= 157u && y <= 218u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        }
        if (x >= 267u && x <= 269u && y <= 218u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        }
        /* Heartland River entering southern bay + Southern Bridge (y=216..218) */
        if (y <= 223u && x >= 235u && x <= 237u) {
            if (y >= 216u && y <= 218u) {
                *p_bg1 = T_BRIDGE; *p_col = COL_WALKABLE;
            } else {
                *p_bg1 = T_WORLD_SHALLOW; *p_col = COL_SHALLOW;
            }
        }
        /* Hollow Oak Sacred Glade (x=143..154, y=213..220) */
        if (x >= 143u && x <= 154u && y >= 213u && y <= 220u) {
            if (y < 216u || y > 218u || x < 146u) {
                *p_bg1 = T_GRASS; *p_col = COL_WALKABLE;
            }
            if (x >= 145u && x <= 147u) {
                if (x == 146u && y == 216u) { *p_bg1 = T_HOLLOW_OAK; *p_col = COL_SOLID; }
                if (y == 215u) {
                    if (p_bg2 != NULL) { *p_bg2 = O_OAK_CROWN; }
                }
                if (x == 146u && y == 217u) { *p_bg1 = T_DIRT; *p_col = COL_WALKABLE; }
            }
        }
        /* Sunken Watchtower (x=263..265, y=209..211) */
        if (x >= 263u && x <= 265u && y >= 209u && y <= 215u) {
            if (y == 209u && x == 264u) {
                *p_bg1 = T_WORLD_RUINS; *p_col = COL_SOLID;
            } else if (y == 210u) {
                *p_bg1 = (x == 264u) ? T_WINDMILL_WALL : T_SHRINE_PILLAR;
                *p_col = COL_SOLID;
            } else if (y == 211u) {
                *p_bg1 = (x == 264u) ? T_WINDMILL_DOOR : T_WORLD_RUINS;
                *p_col = COL_SOLID;
            } else if (y >= 212u && x == 264u) {
                *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
            }
        }
        /* Shipwright Orin's Harbor Boathouse (x=214..216, y=224..225) & East Lantern (220,225) */
        if (y >= 224u && x >= 214u && x <= 220u) {
            if (y == 224u && x <= 216u) {
                *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID;
            } else if (y == 225u && x <= 216u) {
                *p_bg1 = (x == 215u) ? T_WALL_DOOR : T_WALL_WINDOW;
                *p_col = COL_SOLID;
            } else if (y == 225u && x == 220u) {
                *p_bg1 = T_LANTERN_POST; *p_col = COL_SOLID;
            }
        }
    } else if (y <= 230u && x >= 217u && x <= 219u) {
        *p_bg1 = T_DOCK_PIER; *p_col = COL_WALKABLE;
    }
}

/* Scenic Regional Overlays across the 6 Outer Continents (Roads, Bridges, Piers, Shrines, Ruins) */
static void globe_apply_outer_landmarks(uint16_t x, uint16_t y, uint8_t *p_bg1, uint8_t *p_col) {
    if (y >= 270u && y <= 320u) {
        /* Suncrest Paradise (x=94..138, y=284..304): Coral Cove Inn, Lagoon Pier & Seaside Ruins */
        if (x >= 94u && x <= 138u && y >= 284u && y <= 304u) {
            if (x >= 108u && x <= 110u && y <= 295u) {
                *p_bg1 = T_DOCK_PIER; *p_col = COL_WALKABLE;
                return;
            }
            if (x >= 101u && x <= 107u && y >= 293u && y <= 299u) {
                if (y >= 296u) { *p_bg1 = T_WORLD_BEACH; *p_col = COL_WALKABLE; }
                if (x >= 103u && x <= 105u) {
                    if (y == 294u) { *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID; }
                    else if (y == 295u) { *p_bg1 = (x == 104u) ? T_WALL_DOOR : T_WALL_WINDOW; *p_col = COL_SOLID; }
                }
            } else if (x >= 133u && x <= 136u && y >= 294u && y <= 295u) {
                *p_bg1 = (x == 134u || x == 135u) ? T_WORLD_RUINS : T_SHRINE_PILLAR;
                *p_col = COL_SOLID;
            }
            if (y >= 296u && y <= 297u && x >= 104u && x <= 134u) {
                *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
            }
            if (x == 104u && y == 297u) { *p_bg1 = T_DOCK_PIER; *p_col = COL_WALKABLE; }
            return;
        }
        /* Sands of Babana (x=264..302, y=270..320): Oasis Pavilion, Spring Pool, Caravan Road & Obelisks */
        if (x >= 264u && x <= 302u) {
            if (x >= 271u && x <= 273u && y <= 309u) {
                if (y <= 273u) { *p_bg1 = T_DOCK_PIER; *p_col = COL_WALKABLE; }
                else { *p_bg1 = T_DIRT; *p_col = COL_WALKABLE; }
                return;
            }
            if (y >= 312u && y <= 313u && x >= 274u && x <= 296u) {
                *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
            }
            if (x >= 265u && x <= 277u && y >= 309u && y <= 315u) {
                *p_bg1 = T_GRASS; *p_col = COL_WALKABLE;
                if (x >= 266u && x <= 268u && y >= 312u && y <= 314u) {
                    *p_bg1 = T_WORLD_SHALLOW; *p_col = COL_SHALLOW;
                } else if (x >= 271u && x <= 273u) {
                    if (y == 310u) { *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID; }
                    else if (y == 311u) { *p_bg1 = (x == 272u) ? T_WALL_DOOR : T_WALL_WINDOW; *p_col = COL_SOLID; }
                } else if ((x == 269u || x == 275u) && y == 311u) {
                    *p_bg1 = T_PALM_TREE; *p_col = COL_SOLID;
                }
            } else if (x >= 297u && x <= 300u && y >= 309u && y <= 311u) {
                if (y == 309u && (x == 298u || x == 299u)) { *p_bg1 = T_SHRINE_PILLAR; *p_col = COL_SOLID; }
                else if (y >= 310u) { *p_bg1 = (x == 297u || x == 300u) ? T_SHRINE_PILLAR : T_WORLD_RUINS; *p_col = COL_SOLID; }
            }
            return;
        }
    }
    if (y >= 38u && y <= 63u) {
        /* Frostmere North (x=246..288): Noel Village, Fjord Pier & Ancient Ice Shrine */
        if (x >= 246u && x <= 288u) {
            if (x >= 255u && x <= 257u && y >= 48u) {
                if (y >= 60u) { *p_bg1 = T_DOCK_PIER; *p_col = COL_WALKABLE; }
                else { *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE; }
                return;
            }
            if (y >= 49u && y <= 50u && x >= 250u && x <= 284u) {
                *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE;
            }
            if (x >= 254u && x <= 258u && y >= 45u && y <= 49u) {
                if (y <= 47u && x >= 255u && x <= 257u) {
                    if (y == 46u) { *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID; }
                    else if (y == 47u) { *p_bg1 = (x == 256u) ? T_WALL_DOOR : T_WALL_WINDOW; *p_col = COL_SOLID; }
                }
            } else if ((x >= 249u && x <= 250u) || (x >= 262u && x <= 263u)) {
                if (y == 47u) { *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID; }
                else if (y == 48u) {
                    *p_bg1 = (x == 250u || x == 262u) ? T_WALL_DOOR : T_WALL_WINDOW;
                    *p_col = COL_SOLID;
                }
            } else if (x >= 282u && x <= 286u && y >= 46u && y <= 47u) {
                *p_bg1 = (x == 282u || x == 286u) ? T_SHRINE_PILLAR : T_WORLD_RUINS;
                *p_col = COL_SOLID;
            }
        }
        return;
    }
    if (y >= 112u && y <= 146u) {
        /* Cinderpeak Caldera (x=48..84, y=120..146): Gatehouse, Ash Road & Obsidian Lava Bridge */
        if (x >= 48u && x <= 84u && y >= 120u) {
            if (y >= 132u && y <= 133u && x <= 68u) {
                if (x <= 59u) { *p_bg1 = T_BRIDGE; *p_col = COL_WALKABLE; }
                else { *p_bg1 = T_ROCKY_PATH; *p_col = COL_WALKABLE; }
                return;
            }
            if (x >= 67u && x <= 69u && y >= 128u && y <= 143u) {
                *p_bg1 = T_ROCKY_PATH; *p_col = COL_WALKABLE;
                return;
            }
            if (x >= 66u && x <= 70u && y >= 125u && y <= 129u) {
                *p_bg1 = T_ROCKY_PATH; *p_col = COL_WALKABLE;
                if (y == 126u && x == 68u) { *p_bg1 = T_SHRINE_PILLAR; *p_col = COL_SOLID; }
                else if (y == 127u && x >= 67u && x <= 69u) { *p_bg1 = T_WORLD_RUINS; *p_col = COL_SOLID; }
            }
            return;
        }
        /* Aetheris Citadel (x=410..454, y=112..144): Grand Cross-Causeways & Spire Complex */
        if (x >= 410u && x <= 454u && y <= 144u) {
            if (x >= 431u && x <= 433u && y >= 114u && y <= 142u) {
                *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE;
            } else if (y >= 128u && y <= 130u && x >= 414u && x <= 450u) {
                *p_bg1 = T_COBBLE; *p_col = COL_WALKABLE;
            }
            if (x >= 430u && x <= 434u && y >= 125u && y <= 127u) {
                if (y == 125u && x == 432u) { *p_bg1 = T_WORLD_CASTLE; *p_col = COL_SOLID; }
                else if (y == 126u && x >= 431u && x <= 433u) {
                    *p_bg1 = (x == 432u) ? T_WORLD_CASTLE : T_WORLD_TOWN;
                    *p_col = COL_SOLID;
                } else if (y == 127u) {
                    if (x == 432u) *p_bg1 = T_WINDMILL_DOOR;
                    else if (x == 430u || x == 434u) *p_bg1 = T_SHRINE_PILLAR;
                    else *p_bg1 = T_WORLD_TOWN;
                    *p_col = COL_SOLID;
                }
            } else if ((y == 127u && (x == 418u || x == 446u)) ||
                       ((y == 118u || y == 138u) && (x == 430u || x == 434u))) {
                *p_bg1 = T_SHRINE_PILLAR; *p_col = COL_SOLID;
            }
        }
        return;
    }
    if (y >= 248u && y <= 276u && x >= 416u && x <= 436u) {
        /* Canopy Wilds: Treetop Boardwalk Village, Jungle Trail & Stepped Temple Ruins */
        if (y >= 272u && y <= 274u && x >= 421u && x <= 427u) {
            if (y == 272u && (x == 423u || x == 425u)) { *p_bg1 = T_SHRINE_PILLAR; *p_col = COL_SOLID; }
            else if (y == 273u && x >= 422u && x <= 426u) { *p_bg1 = T_WORLD_RUINS; *p_col = COL_SOLID; }
            else if (y == 274u) {
                *p_bg1 = (x == 421u || x == 427u) ? T_SHRINE_PILLAR : T_WORLD_RUINS;
                *p_col = COL_SOLID;
            }
            return;
        }
        if (x >= 422u && x <= 426u && y >= 254u && y <= 257u) {
            *p_bg1 = T_DOCK_PIER; *p_col = COL_WALKABLE;
        } else if (x >= 423u && x <= 425u && y >= 258u && y <= 271u) {
            *p_bg1 = T_DIRT; *p_col = COL_WALKABLE;
        } else if ((x >= 420u && x <= 421u) || (x >= 427u && x <= 428u)) {
            if (y == 252u) { *p_bg1 = T_ROOF_TOP; *p_col = COL_SOLID; }
            else if (y == 253u) {
                *p_bg1 = (x == 421u || x == 427u) ? T_WALL_DOOR : T_WALL_WINDOW;
                *p_col = COL_SOLID;
            }
        }
    }
}

/* Multiply-free inline macro for water macro characters (avoids 3 JSL calls per cell on 65816!) */
#define GLOBE_IS_WATER_CHAR(ch_) ((ch_) == '~' || (ch_) == 's' || (ch_) == 'r')

/* Fast ASCII -> fixed BG1 tile LUT for non-hash-dependent globe macro chars (255 = hash-dependent) */
static const uint8_t GLOBE_CHAR_FIXED_BG1[128] = {
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN, /* 64..72: @..H */
    T_WORLD_PEAK,  /* 73: 'I' */
    T_WORLD_FOREST,/* 74: 'J' */
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN, /* 75..83: K..S */
    T_SHRINE_PILLAR,/* 84: 'T' */
    T_WORLD_OCEAN, /* 85: 'U' */
    T_WORLD_PEAK,  /* 86: 'V' */
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,
    T_WORLD_OCEAN,T_WORLD_OCEAN, /* 87..96: W..` */
    T_WORLD_OCEAN, /* 97: 'a' */
    T_WORLD_BEACH, /* 98: 'b' */
    T_WORLD_OCEAN, /* 99: 'c' */
    255u,          /* 100: 'd' -> hash-dependent */
    T_WORLD_OCEAN, /* 101: 'e' */
    T_WORLD_FOREST,/* 102: 'f' */
    255u,          /* 103: 'g' -> hash-dependent */
    255u,          /* 104: 'h' -> hash-dependent */
    T_WORLD_SNOW,  /* 105: 'i' */
    T_WORLD_JUNGLE,/* 106: 'j' */
    T_WORLD_OCEAN, /* 107: 'k' */
    T_WORLD_LAVA,  /* 108: 'l' */
    T_WORLD_PEAK,  /* 109: 'm' */
    T_WORLD_OCEAN, /* 110: 'n' */
    255u,          /* 111: 'o' -> hash-dependent */
    255u,          /* 112: 'p' -> hash-dependent */
    T_WORLD_OCEAN, /* 113: 'q' */
    255u,          /* 114: 'r' -> hash-dependent */
    T_WORLD_SHALLOW,/* 115: 's' */
    255u,          /* 116: 't' -> hash-dependent */
    T_WORLD_OCEAN, /* 117: 'u' */
    255u,          /* 118: 'v' -> hash-dependent */
    T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN,T_WORLD_OCEAN, /* 119..124 */
    T_WORLD_OCEAN, /* 125 */
    T_WORLD_OCEAN, /* 126: '~' */
    T_WORLD_OCEAN  /* 127 */
};

/* Shared corner/bevel resolver once ch != c && cv != c are known */
static char globe_round_corner(char c, char ch, char cv, uint8_t sx, uint8_t sy, uint8_t mx, uint8_t my) {
    uint8_t w_c = GLOBE_IS_WATER_CHAR(c) ? 1u : 0u;
    uint8_t w_h = GLOBE_IS_WATER_CHAR(ch) ? 1u : 0u;
    uint8_t w_v = GLOBE_IS_WATER_CHAR(cv) ? 1u : 0u;
    uint8_t bias;

    /* True corner sub-tiles (0,0), (3,0), (0,3), (3,3): always round 90-degree staircase corners */
    if ((sx == 0u || sx == 3u) && (sy == 0u || sy == 3u)) {
        if (ch == cv) return ch;
        if (w_h && w_v && !w_c) return (ch == 's' || ch == 'r') ? ch : cv;
        if (!w_h && !w_v && w_c) return (ch == 'b' || cv == 'b') ? 'b' : ch;
        return c;
    }

    /* Adjacent edge bevel sub-tiles (1,0), (2,0), (0,1), (3,1), etc.: multiply-free bias */
    bias = (uint8_t)(((((uint16_t)mx << 3) - (uint16_t)mx) +
                      (((uint16_t)my << 3) + ((uint16_t)my << 2) + (uint16_t)my)) & 3u);
    if (ch == cv || (w_h && w_v && !w_c) || (!w_h && !w_v && w_c)) {
        char fill = (ch == cv) ? ch
                  : (w_h && w_v) ? ((ch == 's' || ch == 'r') ? ch : cv)
                  : ((ch == 'b' || cv == 'b') ? 'b' : ch);
        if ((sy == 0u || sy == 3u) && (bias == 0u || bias == 1u)) {
            return fill;
        }
        if ((sx == 0u || sx == 3u) && (bias == 2u)) {
            return fill;
        }
    }
    return c;
}

/* Organic sub-tile rounding for 4x4 world macro blocks:
 * Eliminates giant 64px staircases along coastlines & biome borders while preserving
 * 100% deterministic collision/visual parity and near-zero CPU overhead on 65816/68000! */
static char globe_smooth_macro_char(uint16_t x, uint16_t y) {
    uint8_t sx = (uint8_t)(x & 3u);
    uint8_t sy = (uint8_t)(y & 3u);
    uint8_t mx = (uint8_t)(x >> 2);
    uint8_t my = (uint8_t)(y >> 2);
    uint16_t row_off = (uint16_t)(((uint16_t)my << 7) + (uint16_t)my);
    const char *row_cur = &GLOBE_MACRO_ROWS[0][0] + row_off;
    char c = row_cur[mx];
    uint8_t mx_h, my_v;
    char ch, cv;

    /* Fast path: center 2x2 sub-tiles of each 4x4 block never need corner rounding */
    if ((sx == 1u || sx == 2u) && (sy == 1u || sy == 2u)) {
        return c;
    }

    /* Check horizontal neighbor FIRST — ~75% of border cells return immediately without touching my_v! */
    mx_h = (sx <= 1u) ? (uint8_t)((mx - 1u) & 127u) : (uint8_t)((mx + 1u) & 127u);
    ch = row_cur[mx_h];
    if (ch == c) {
        return c;
    }

    my_v = (sy <= 1u)
         ? ((my == 0u) ? (uint8_t)(HEARTH_ATLAS_H - 1u) : (uint8_t)(my - 1u))
         : ((my + 1u >= (uint8_t)HEARTH_ATLAS_H) ? 0u : (uint8_t)(my + 1u));
    cv = GLOBE_MACRO_CHAR(mx, my_v);
    if (cv == c) {
        return c;
    }

    return globe_round_corner(c, ch, cv, sx, sy, mx, my);
}

static uint8_t globe_base_bg1(char c, uint16_t x, uint16_t y, uint8_t hash) {
    switch (c) {
        case '~': return T_WORLD_OCEAN;
        case 's': return T_WORLD_SHALLOW;
        case 'r': return ((hash & 3u) == 0u) ? T_WORLD_CORAL : T_WORLD_SHALLOW;
        case 'b': return T_WORLD_BEACH;
        case 'g':
            if (hash == 2u || hash == 10u) return T_GRASS_ALT;
            if (hash == 7u)                return T_FLOWERS;
            return T_GRASS;
        case 'h': return ((hash & 3u) == 0u) ? T_GRASS : T_WORLD_HILL;
        case 'f': return T_WORLD_FOREST;
        case 'm':
        case 'I':
        case 'V': return T_WORLD_PEAK;
        case 'd': return (hash == 5u) ? T_WORLD_BEACH : T_WORLD_SAND;
        case 'o':
            if (hash == 1u && ((x & 3u) == 0u || (x & 3u) == 3u)) return T_PALM_TREE;
            return (hash == 4u) ? T_FLOWERS : T_GRASS;
        case 'p':
            if (hash == 3u && (y & 3u) == 0u && (x & 3u) == 2u) return T_PALM_TREE;
            return T_WORLD_BEACH;
        case 'i': return T_WORLD_SNOW;
        case 'j': return T_WORLD_JUNGLE;
        case 'J': return T_WORLD_FOREST;
        case 'v': return (hash == 2u) ? T_BOULDER : T_ROCKY_PATH;
        case 'l': return T_WORLD_LAVA;
        case 't': return (hash == 5u) ? T_COBBLE : T_WORLD_TECH;
        case 'T': return T_SHRINE_PILLAR;
        default:  return T_WORLD_OCEAN;
    }
}

void hearth_globe_cell(uint16_t tx, uint16_t ty, uint8_t *out_bg1, uint8_t *out_bg2, uint8_t *out_col, uint8_t *out_region) {
    uint16_t x = (uint16_t)(tx & 511u);
    uint16_t y = ty;
    uint8_t  mx, my, hash, col, bg1, bg2 = O_NONE;
    char     c;

    while (y >= HEARTH_GLOBE_H) y = (uint16_t)(y - HEARTH_GLOBE_H);
    mx = (uint8_t)(x >> 2);
    my = (uint8_t)(y >> 2);
    c  = globe_smooth_macro_char(x, y);

    /* Multiply-free 4-bit deterministic hash */
    hash = (uint8_t)(((x + (x << 2)) ^ (y + (y << 2) + (y << 1)) ^ ((x >> 2) + (y >> 3))) & 15u);
    bg1  = globe_base_bg1(c, x, y, hash);
    col  = GLOBE_CHAR_BASE_COL[(uint8_t)c & 127u];
    if (col == 255u) {
        if (c == 'o')      col = (bg1 == T_PALM_TREE) ? COL_SOLID : COL_WALKABLE;
        else if (c == 'p') col = (bg1 == T_PALM_TREE) ? COL_SOLID : COL_WALKABLE;
        else               col = (bg1 == T_BOULDER)   ? COL_SOLID : COL_WALKABLE;
    }

    if (y >= 128u && y <= 231u && x >= 140u && x <= 290u) {
        globe_apply_heartland(x, y, &bg1, &bg2, &col);
    } else if ((y >= 38u && y <= 63u) || (y >= 112u && y <= 146u) ||
               (y >= 248u && y <= 320u)) {
        globe_apply_outer_landmarks(x, y, &bg1, &col);
    }

    if (out_bg1)    *out_bg1 = bg1;
    if (out_bg2)    *out_bg2 = bg2;
    if (out_col)    *out_col = col;
    if (out_region) *out_region = macro_char_to_region(c, mx, my);
}

/* Ultra-fast 2-argument collision query with 16-bit 2x2 direct-mapped cache (zero 32-bit math!) */
uint8_t hearth_globe_col(uint16_t tx, uint16_t ty) {
    static uint16_t col_x[4]   = { 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu };
    static uint16_t col_y[4]   = { 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu };
    static uint8_t  col_val[4] = { 0u, 0u, 0u, 0u };
    uint16_t x = (uint16_t)(tx & 511u);
    uint16_t y = ty;
    uint8_t  idx, col, dummy_bg1 = 0u;
    char     c;

    if (y >= HEARTH_GLOBE_H) {
        while (y >= HEARTH_GLOBE_H) y = (uint16_t)(y - HEARTH_GLOBE_H);
    }
    idx = (uint8_t)(((y & 1u) << 1) | (x & 1u));
    if (col_x[idx] == x && col_y[idx] == y) return col_val[idx];

    c = globe_smooth_macro_char(x, y);
    col = GLOBE_CHAR_BASE_COL[(uint8_t)c & 127u];
    if (col == 255u) {
        uint8_t hash = (uint8_t)(((x + (x << 2)) ^ (y + (y << 2) + (y << 1)) ^ ((x >> 2) + (y >> 3))) & 15u);
        if (c == 'o')      col = (hash == 1u && ((x & 3u) == 0u || (x & 3u) == 3u)) ? COL_SOLID : COL_WALKABLE;
        else if (c == 'p') col = (hash == 3u && (y & 3u) == 0u && (x & 3u) == 2u)   ? COL_SOLID : COL_WALKABLE;
        else               col = (hash == 2u) ? COL_SOLID : COL_WALKABLE;
    }

    if (y >= 128u && y <= 231u && x >= 143u && x <= 286u) {
        if ((y >= 176u && y <= 178u) || (y >= 206u && y <= 208u) || (y >= 216u && y <= 218u) ||
            x <= 157u || (x >= 205u && x <= 220u) || (x >= 235u && x <= 237u) || x >= 263u) {
            globe_apply_heartland(x, y, &dummy_bg1, NULL, &col);
        }
    } else if ((y >= 38u && y <= 63u) || (y >= 112u && y <= 146u) ||
               (y >= 248u && y <= 320u)) {
        globe_apply_outer_landmarks(x, y, &dummy_bg1, &col);
    }
    col_x[idx]   = x;
    col_y[idx]   = y;
    col_val[idx] = col;
    return col;
}

/* Batch horizontal globe metatile streamer (hoists constant Y, slides 3-cell macro window, 16-bit math) */
void hearth_globe_stream_row(uint16_t wx0, uint16_t wy, uint8_t count, uint8_t *dst_meta) {
    uint16_t y = wy;
    uint16_t x = (uint16_t)(wx0 & 511u);
    uint16_t y_h, y_s, x_h, off_cur, off_v;
    uint8_t k, y_band, hl_row_all, bg1, bg2, col, hash, sy, my, my_v, sy_mid;
    uint8_t sx, mx, cv_loaded, fast_ocean_ok;
    char c_prev, c_cur, c_next, cv_val;
    const char *row_cur;
    const char *row_v;

    if (count == 0u) return;
    while (y >= HEARTH_GLOBE_H) y = (uint16_t)(y - HEARTH_GLOBE_H);
    y_h = (uint16_t)(y + (y << 2) + (y << 1));
    y_s = (uint16_t)(y >> 3);
    x_h = (uint16_t)(x + (x << 2));
    sy  = (uint8_t)(y & 3u);
    my  = (uint8_t)(y >> 2);
    sy_mid = (sy == 1u || sy == 2u) ? 1u : 0u;
    my_v = (sy <= 1u)
         ? ((my == 0u) ? (uint8_t)(HEARTH_ATLAS_H - 1u) : (uint8_t)(my - 1u))
         : ((my + 1u >= (uint8_t)HEARTH_ATLAS_H) ? 0u : (uint8_t)(my + 1u));
    off_cur = (uint16_t)(((uint16_t)my << 7) + (uint16_t)my);
    off_v   = (uint16_t)(((uint16_t)my_v << 7) + (uint16_t)my_v);
    row_cur = &GLOBE_MACRO_ROWS[0][0] + off_cur;
    row_v   = &GLOBE_MACRO_ROWS[0][0] + off_v;

    sx = (uint8_t)(x & 3u);
    mx = (uint8_t)(x >> 2);
    c_prev = row_cur[(mx - 1u) & 127u];
    c_cur  = row_cur[mx];
    c_next = row_cur[(mx + 1u) & 127u];
    cv_loaded = 0u;
    cv_val = c_cur;

    /* Classify Y-band ONCE for the entire row! (0 = zero landmarks in this row!) */
    fast_ocean_ok = (y < 60u || y > 63u) ? 1u : 0u; /* Frostmere Fjord Pier (255..257, 60..63) extends onto '~' */
    hl_row_all = ((y >= 176u && y <= 178u) || (y >= 206u && y <= 208u) || (y >= 216u && y <= 218u)) ? 1u : 0u;
    if (y >= 128u && y <= 231u) {
        y_band = (y <= 146u) ? 3u : 1u;
    } else if ((y >= 38u && y <= 63u) || (y >= 112u && y <= 127u) || (y >= 248u && y <= 320u)) {
        y_band = 2u;
    } else {
        y_band = 0u;
    }

    for (k = 0u; k < count; k++) {
        if (fast_ocean_ok && c_cur == '~' && c_prev == '~' && c_next == '~') {
            *dst_meta++ = (uint8_t)T_WORLD_OCEAN;
        } else {
            char c = c_cur;
            if (!(sy_mid && (sx == 1u || sx == 2u))) {
                char ch = (sx <= 1u) ? c_prev : c_next;
                if (ch != c) {
                    if (!cv_loaded) {
                        cv_val = row_v[mx];
                        cv_loaded = 1u;
                    }
                    if (cv_val != c) {
                        c = globe_round_corner(c, ch, cv_val, sx, sy, mx, my);
                    }
                }
            }
            bg1 = GLOBE_CHAR_FIXED_BG1[(uint8_t)c & 127u];
            if (bg1 == 255u) {
                hash = (uint8_t)((x_h ^ y_h ^ ((uint16_t)mx + y_s)) & 15u);
                if (c == 'g') {
                    bg1 = (hash == 2u || hash == 10u) ? (uint8_t)T_GRASS_ALT
                        : ((hash == 7u) ? (uint8_t)T_FLOWERS : (uint8_t)T_GRASS);
                } else {
                    bg1 = globe_base_bg1(c, x, y, hash);
                }
            }
            bg2 = O_NONE;
            if (y_band == 1u) {
                if (x >= 143u && x <= 286u &&
                    (hl_row_all || x <= 157u || (x >= 205u && x <= 220u) || (x >= 235u && x <= 237u) || x >= 263u)) {
                    globe_apply_heartland(x, y, &bg1, &bg2, &col);
                }
            } else if (y_band == 3u) {
                if (x >= 143u && x <= 286u &&
                    (hl_row_all || x <= 157u || (x >= 205u && x <= 220u) || (x >= 235u && x <= 237u) || x >= 263u)) {
                    globe_apply_heartland(x, y, &bg1, &bg2, &col);
                } else if ((x >= 48u && x <= 84u) || (x >= 410u && x <= 454u)) {
                    globe_apply_outer_landmarks(x, y, &bg1, &col);
                }
            } else if (y_band == 2u) {
                if ((x >= 48u && x <= 138u) || (x >= 246u && x <= 302u) || (x >= 410u && x <= 454u)) {
                    globe_apply_outer_landmarks(x, y, &bg1, &col);
                }
            }
            *dst_meta++ = (bg2 != O_NONE) ? (uint8_t)255u : ((bg1 < 64u) ? bg1 : (uint8_t)T_WORLD_OCEAN);
        }
        x = (uint16_t)((x + 1u) & 511u);
        x_h = (x == 0u) ? 0u : (uint16_t)(x_h + 5u);
        sx++;
        if (sx >= 4u) {
            sx = 0u;
            mx = (uint8_t)((mx + 1u) & 127u);
            if ((uint8_t)(k + 1u) < count) {
                c_prev = c_cur;
                c_cur  = c_next;
                c_next = row_cur[(mx + 1u) & 127u];
                cv_loaded = 0u;
            }
        }
    }
}

/* Batch vertical globe metatile streamer (hoists constant X, caches macro pair every 4 rows) */
void hearth_globe_stream_col(uint16_t wx, uint16_t wy0, uint8_t count, uint8_t *dst_meta) {
    uint16_t x = (uint16_t)(wx & 511u);
    uint16_t y = wy0;
    uint16_t x_h, x_s, y_h, row_off;
    uint8_t  k, x_band, hl_col_band, bg1, bg2, col, hash, sx, mx, mx_h, sx_mid, my, sy, c_diff, fast_ocean_ok;
    char c_cur, c_h;
    const char *base_ptr = &GLOBE_MACRO_ROWS[0][0];

    if (count == 0u) return;
    while (y >= HEARTH_GLOBE_H) y = (uint16_t)(y - HEARTH_GLOBE_H);
    x_h = (uint16_t)(x + (x << 2));
    x_s = (uint16_t)(x >> 2);
    y_h = (uint16_t)(y + (y << 2) + (y << 1));
    sx  = (uint8_t)(x & 3u);
    mx  = (uint8_t)(x >> 2);
    sx_mid = (sx == 1u || sx == 2u) ? 1u : 0u;
    mx_h = (sx <= 1u) ? (uint8_t)((mx - 1u) & 127u) : (uint8_t)((mx + 1u) & 127u);
    my = (uint8_t)(y >> 2);
    sy = (uint8_t)(y & 3u);
    row_off = (uint16_t)(((uint16_t)my << 7) + (uint16_t)my);

    c_cur  = base_ptr[row_off + mx];
    c_h    = base_ptr[row_off + mx_h];
    c_diff = (c_h != c_cur) ? 1u : 0u;

    /* Classify X-band ONCE for the entire column! (0 = zero landmarks in this column!) */
    fast_ocean_ok = (x < 255u || x > 257u) ? 1u : 0u; /* Frostmere Fjord Pier (255..257, 60..63) extends onto '~' */
    hl_col_band = ((x >= 143u && x <= 157u) || (x >= 205u && x <= 220u) ||
                   (x >= 235u && x <= 237u) || (x >= 263u && x <= 286u)) ? 1u : 0u;
    if (x >= 140u && x <= 290u) {
        x_band = 1u; /* Heartland (+ possibly Frostmere 246..288 or Babana 264..290) */
    } else if ((x >= 48u && x <= 84u) || (x >= 94u && x <= 138u) ||
               (x >= 291u && x <= 302u) || (x >= 410u && x <= 454u)) {
        x_band = 2u; /* Outer continent landmark column */
    } else {
        x_band = 0u;
    }

    for (k = 0u; k < count; k++) {
        if (fast_ocean_ok && !c_diff && c_cur == '~') {
            *dst_meta++ = (uint8_t)T_WORLD_OCEAN;
        } else {
            char c = c_cur;
            if (c_diff && !(sx_mid && (sy == 1u || sy == 2u))) {
                uint16_t off_v;
                char cv;
                if (sy <= 1u) {
                    off_v = (my == 0u) ? (uint16_t)((HEARTH_ATLAS_H - 1u) * 129u) : (uint16_t)(row_off - 129u);
                } else {
                    off_v = (my + 1u >= (uint8_t)HEARTH_ATLAS_H) ? 0u : (uint16_t)(row_off + 129u);
                }
                cv = base_ptr[off_v + mx];
                if (cv != c) {
                    c = globe_round_corner(c, c_h, cv, sx, sy, mx, my);
                }
            }
            bg1 = GLOBE_CHAR_FIXED_BG1[(uint8_t)c & 127u];
            if (bg1 == 255u) {
                hash = (uint8_t)((x_h ^ y_h ^ (x_s + (uint16_t)(my >> 1))) & 15u);
                if (c == 'g') {
                    bg1 = (hash == 2u || hash == 10u) ? (uint8_t)T_GRASS_ALT
                        : ((hash == 7u) ? (uint8_t)T_FLOWERS : (uint8_t)T_GRASS);
                } else {
                    bg1 = globe_base_bg1(c, x, y, hash);
                }
            }
            bg2 = O_NONE;
            if (x_band == 1u) {
                if (y >= 128u && y <= 231u) {
                    if (hl_col_band || (y >= 176u && y <= 178u) || (y >= 206u && y <= 208u) || (y >= 216u && y <= 218u)) {
                        globe_apply_heartland(x, y, &bg1, &bg2, &col);
                    }
                } else if ((y >= 38u && y <= 63u) || (y >= 270u && y <= 320u)) {
                    globe_apply_outer_landmarks(x, y, &bg1, &col);
                }
            } else if (x_band == 2u) {
                if ((y >= 112u && y <= 146u) || (y >= 248u && y <= 320u)) {
                    globe_apply_outer_landmarks(x, y, &bg1, &col);
                }
            }
            *dst_meta++ = (bg2 != O_NONE) ? (uint8_t)255u : ((bg1 < 64u) ? bg1 : (uint8_t)T_WORLD_OCEAN);
        }
        y++;
        y_h = (uint16_t)(y_h + 7u);
        sy++;
        if (sy >= 4u) {
            sy = 0u;
            my++;
            row_off = (uint16_t)(row_off + 129u);
            if (y >= HEARTH_GLOBE_H) {
                y = 0u;
                y_h = 0u;
                my = 0u;
                row_off = 0u;
            }
            if ((uint8_t)(k + 1u) < count) {
                c_cur  = base_ptr[row_off + mx];
                c_h    = base_ptr[row_off + mx_h];
                c_diff = (c_h != c_cur) ? 1u : 0u;
            }
        }
    }
}

/* ============================================================================
 * ZONE 13: HEARTLAND TIMBER PIER (Shipwright Orin's Coastal Raft Yard)
 * ============================================================================ */
static void build_zone_timber_pier(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 29 + y * 43) & 15;
            if (y < 10) {
                set_bg1(bg1, col, x, y, (hash == 4) ? T_FLOWERS : T_GRASS, COL_WALKABLE);
            } else if (y < 17) {
                set_bg1(bg1, col, x, y, T_WORLD_BEACH, COL_WALKABLE);
            } else {
                set_bg1(bg1, col, x, y, T_WORLD_SHALLOW, COL_SHALLOW);
            }
        }
    }
    /* North & Side Timber Borders with North Highway Exit to Evertale Globe */
    for (x = 0; x < HEARTH_MAP_W; x++) {
        if (x < 19 || x > 24) {
            set_bg1(bg1, col, x, 0, T_WORLD_FOREST, COL_SOLID);
            set_bg1(bg1, col, x, 1, T_WORLD_FOREST, COL_SOLID);
        }
    }
    for (y = 0; y < 17; y++) {
        set_bg1(bg1, col, 0, y, T_BOULDER, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_BOULDER, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_BOULDER, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_BOULDER, COL_SOLID);
    }
    /* North Road -> Shipwright Orin's Cottage -> Sun-Cedar Timber Pier! */
    fill_rect(bg1, col, 20, 0, 4, 14, T_DIRT, COL_WALKABLE);
    place_cottage(bg1, bg2, col, 10, 4);
    fill_rect(bg1, col, 19, 14, 6, 10, T_DOCK_PIER, COL_WALKABLE);
    fill_rect(bg1, col, 16, 21, 12, 3, T_DOCK_PIER, COL_WALKABLE);
    set_bg1(bg1, col, 18, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 25, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 18, 8,  T_SIGNPOST,     COL_SOLID);
    /* Decorative Coastal Boulders & Palms */
    set_bg1(bg1, col, 6,  14, T_BOULDER,   COL_SOLID);
    set_bg1(bg1, col, 36, 14, T_BOULDER,   COL_SOLID);
    set_bg1(bg1, col, 33, 7,  T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 37, 8,  T_PALM_TREE, COL_SOLID);
}

/* ============================================================================
 * ZONE 14: SUNCREST CORAL COVE (Tropical Paradise Beach, Coral Reef & Pirate Pier)
 * ============================================================================ */
static void build_zone_coral_cove(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 19 + y * 53) & 15;
            if (y < 7) {
                set_bg1(bg1, col, x, y, (hash == 3) ? T_WORLD_CORAL : T_WORLD_SHALLOW, COL_SHALLOW);
            } else if (y < 19) {
                set_bg1(bg1, col, x, y, T_WORLD_BEACH, COL_WALKABLE);
            } else {
                set_bg1(bg1, col, x, y, (hash == 7) ? T_FLOWERS : T_GRASS, COL_WALKABLE);
            }
        }
    }
    /* North Entry Pier from Turquoise Lagoon */
    fill_rect(bg1, col, 20, 0, 4, 10, T_DOCK_PIER, COL_WALKABLE);
    /* Coral Lagoon Cove on East Side for Tropical Fishing! */
    fill_rect(bg1, col, 31, 10, 11, 8, T_WORLD_SHALLOW, COL_WATER);
    set_bg1(bg1, col, 34, 12, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 35, 12, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 37, 12, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 38, 13, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 35, 14, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 37, 14, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 34, 15, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 36, 15, T_WORLD_CORAL, COL_WATER);
    set_bg1(bg1, col, 38, 15, T_WORLD_CORAL, COL_WATER);
    /* Notch-Free Tropical Lagoon Fishing Platform (sand approach + 3x3 over-water deck) */
    fill_rect(bg1, col, 28, 13, 3,  2, T_DOCK_PIER,     COL_WALKABLE);
    fill_rect(bg1, col, 31, 13, 3,  3, T_DOCK_PIER,     COL_WALKABLE);
    set_bg1(bg1, col, 28, 12, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 28, 15, T_LANTERN_POST, COL_SOLID);
    /* Beachside Cabanas & Palm Grove */
    place_cottage(bg1, bg2, col, 7,  11);
    place_cottage(bg1, bg2, col, 16, 19);
    set_bg1(bg1, col, 5,  20, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 12, 22, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 29, 21, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 36, 22, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 19, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 15, 16, T_SIGNPOST,     COL_SOLID);
    /* Perimeter edges */
    for (y = 7; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_PALM_TREE, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_PALM_TREE, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_WORLD_FOREST, COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_WORLD_FOREST, COL_SOLID);
    }
}

/* ============================================================================
 * ZONE 15: OASIS OF BABANA (Sands of Babana Desert Outpost & Golden Babana Stall)
 * ============================================================================ */
static void build_zone_babana_oasis(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 31 + y * 47) & 15;
            set_bg1(bg1, col, x, y, (hash == 6) ? T_WORLD_BEACH : T_WORLD_SAND, COL_WALKABLE);
        }
    }
    /* Sandstone Canyon Rim */
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, 0, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, x, 1, T_CLIFF_LEDGE, COL_SOLID);
        if (x < 19 || x > 24) {
            set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL, COL_SOLID);
            set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
        }
    }
    for (y = 0; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    /* Lush Emerald Oasis Ring & Shimmering Spring */
    fill_rect(bg1, col, 11, 6,  22, 13, T_GRASS, COL_WALKABLE);
    fill_rect(bg1, col, 17, 9,  10, 5,  T_WATER, COL_WATER);
    fill_rect(bg1, col, 20, 18, 4,  10, T_COBBLE, COL_WALKABLE);
    /* Desert Pavilion & Babana Market */
    place_cottage(bg1, bg2, col, 7,  6);
    place_cottage(bg1, bg2, col, 30, 6);
    set_bg1(bg1, col, 13, 8,  T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 29, 14, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 12, 16, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 34, 20, T_PALM_TREE, COL_SOLID);
    set_bg1(bg1, col, 18, 17, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 25, 17, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 18, 22, T_SIGNPOST,     COL_SOLID);
}

/* ============================================================================
 * ZONE 9: SUNHILL MARKET (Welcoming Hilltop Market Town beneath Castle Aurelia!)
 * ============================================================================ */
static void build_zone_sunhill_market(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    static const int8_t trees[][2] = {
        {4, 10}, {4, 15}, {4, 21}, {39, 10}, {39, 15}, {39, 21}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 23 + y * 47) & 15;
            if (hash == 3)      set_bg1(bg1, col, x, y, T_FLOWERS,   COL_WALKABLE);
            else if (hash == 9) set_bg1(bg1, col, x, y, T_GRASS_ALT, COL_WALKABLE);
            else                set_bg1(bg1, col, x, y, T_GRASS,     COL_WALKABLE);
        }
    }

    /* Northern Panoramic Skyline looking up toward Castle Aurelia's Spires (drawn via BG2 parallax vista!) */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 4, T_MTN_SKY,    COL_SOLID);
    fill_rect(bg1, col, 0, 4, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);

    /* Perimeter stone parapet walls */
    for (y = 5; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* Upper Fountain Terrace (y=6..12) + Carved Stone Stairs + Lower Market Plaza (y=14..23) */
    fill_rect(bg1, col, 8,  6,  28, 7,  T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 6,  14, 32, 10, T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 6,  13, 32, 1,  T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 19, 12, 6,  3,  T_STONE_STAIRS, COL_WALKABLE);

    /* Central Sunlit Garden Pond & Fountain on Upper Terrace (manicured lawn surround!) */
    fill_rect(bg1, col, 19, 7, 6, 4, T_GRASS, COL_WALKABLE);
    set_bg1(bg1, col, 19, 7,  T_FLOWERS, COL_WALKABLE);
    set_bg1(bg1, col, 24, 7,  T_FLOWERS, COL_WALKABLE);
    set_bg1(bg1, col, 19, 10, T_FLOWERS, COL_WALKABLE);
    set_bg1(bg1, col, 24, 10, T_FLOWERS, COL_WALKABLE);
    fill_rect(bg1, col, 20, 8, 4, 2, T_WATER, COL_WATER);
    set_bg1(bg1, col, 19, 8, T_FLOWER_BED, COL_SOLID);
    set_bg1(bg1, col, 24, 8, T_FLOWER_BED, COL_SOLID);

    /* Market Cottages & Stalls: Tessa's Bakery (West), Corin's Archive (North-East), Market Hall (East) */
    place_cottage(bg1, bg2, col, 9,  15);
    place_cottage(bg1, bg2, col, 29,  6);
    place_cottage(bg1, bg2, col, 30, 15);
    place_cottage(bg1, bg2, col, 9,   6);

    /* Market Lanterns, Flower Beds & Signpost */
    set_bg1(bg1, col, 17, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 26, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 15, 20, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 28, 20, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 18, 21, T_SIGNPOST,     COL_SOLID);
    set_bg1(bg1, col, 14, 18, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 29, 18, T_FLOWER_BED,   COL_SOLID);

    /* Southern Hilltop Gate Road back to Evertale Continent World Map */
    fill_rect(bg1, col, 19, 23, 6, 5, T_COBBLE, COL_WALKABLE);
    set_bg1(bg1, col, 18, 25, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 25, 25, T_LANTERN_POST, COL_SOLID);

    for (i = 0; i < sizeof(trees) / sizeof(trees[0]); i++) {
        place_tree(bg1, bg2, col, trees[i][0], trees[i][1]);
    }
}

/* ============================================================================
 * ZONE 10: CASTLE AURELIA GATEHOUSE (Enterable Grand Drawbridge & Courtyard)
 * ============================================================================ */
static void build_zone_castle_gate(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y;
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_GRASS, COL_WALKABLE);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 4, T_MTN_SKY, COL_SOLID);

    /* Grand White-Stone Castle Curtain Wall, Twin Flanking Towers & Royal Gatehouse */
    fill_rect(bg1, col, 4, 4, 36, 1, T_ROOF_TOP,      COL_SOLID);
    fill_rect(bg1, col, 4, 5, 36, 5, T_WINDMILL_WALL, COL_SOLID);
    /* Twin Gatehouse Towers & Curtain Buttresses */
    for (y = 4; y <= 9; y++) {
        set_bg1(bg1, col, 6,  y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 14, y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 29, y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 37, y, T_SHRINE_PILLAR, COL_SOLID);
    }
    for (x = 9; x <= 34; x += 5) {
        if (x < 18 || x > 25) {
            set_bg1(bg1, col, x, 7, T_WALL_WINDOW, COL_SOLID);
        }
    }
    fill_rect(bg1, col, 18, 4, 8, 1, T_ROOF_TOP,      COL_SOLID);
    fill_rect(bg1, col, 18, 5, 8, 3, T_WINDMILL_WALL, COL_SOLID);
    fill_rect(bg1, col, 18, 8, 8, 2, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 20, 6, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 23, 6, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 21, 9, T_WALL_DOOR, COL_SOLID);
    set_bg1(bg1, col, 22, 9, T_WALL_DOOR, COL_SOLID);
    set_bg2(bg2, 21, 9, O_SHRINE_ARCH);
    set_bg2(bg2, 22, 9, O_SHRINE_ARCH);

    /* Sparkling Royal Moat, Manicured Lawn Banks & Wide N-S Limestone Drawbridge */
    fill_rect(bg1, col, 19, 10, 6, 18, T_COBBLE, COL_WALKABLE);
    fill_rect(bg1, col, 11, 10, 22, 5, T_COBBLE, COL_WALKABLE); /* Courtyard Terrace (1-tile grass verge along moat!) */
    fill_rect(bg1, col, 2, 16, 40, 4, T_WATER, COL_WATER);
    for (y = 16; y <= 19; y++) {
        for (x = 19; x <= 24; x++) {
            set_bg1(bg1, col, x, y, T_BRIDGE, COL_WALKABLE);
        }
    }

    /* Royal Lanterns & Flower Beds */
    set_bg1(bg1, col, 16, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 27, 11, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 18, 22, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 25, 22, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 14, 13, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 29, 13, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 17, 23, T_SIGNPOST,     COL_SOLID);

    /* Side border hedges */
    for (y = 4; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_BUSH, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_BUSH, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_BUSH, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_BUSH, COL_SOLID);
    }
    for (x = 0; x < 18; x++) set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_BUSH, COL_SOLID);
    for (x = 26; x < HEARTH_MAP_W; x++) set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_BUSH, COL_SOLID);
}

/* ============================================================================
 * ZONE 11: BRAMBLEWOOD CROSSING (Enterable Deep Forest Edge & Familiar Shrine)
 * ============================================================================ */
static void build_zone_bramble_edge(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    static const int8_t trees[][2] = {
        {6, 7}, {10, 6}, {16, 6}, {28, 6}, {34, 7}, {38, 9},
        {8, 19}, {14, 22}, {30, 21}, {36, 18}, {22, 7}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 31 + y * 59) & 15;
            if (hash == 2)      set_bg1(bg1, col, x, y, T_FLOWERS,   COL_WALKABLE);
            else if (hash == 7) set_bg1(bg1, col, x, y, T_GRASS_ALT, COL_WALKABLE);
            else                set_bg1(bg1, col, x, y, T_GRASS,     COL_WALKABLE);
        }
    }
    fill_perimeter(bg1, col, T_WORLD_FOREST);

    /* West Entry Trail -> Mossy Campfire Clearing -> Ancient Boundary Stone Circle */
    fill_rect(bg1, col, 0,  12, 16, 4, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 14, 10, 14, 9, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 28, 11, 8,  7, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 30, 13, 3,  3, T_SHRINE_RUNE,  COL_WALKABLE);
    set_bg1(bg1, col, 28, 11, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 35, 11, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 28, 17, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 35, 17, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 18, 11, T_LANTERN_POST,  COL_SOLID);
    set_bg1(bg1, col, 12, 16, T_SIGNPOST,      COL_SOLID);

    /* Wildgrass patches */
    fill_rect(bg1, col, 16, 19, 8, 3, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 24, 7,  6, 3, T_TALL_GRASS, COL_TALL_GRASS);

    for (i = 0; i < sizeof(trees) / sizeof(trees[0]); i++) {
        place_tree(bg1, bg2, col, trees[i][0], trees[i][1]);
    }
}

/* ============================================================================
 * ZONE 12: SUNKEN WATCHTOWER (Enterable Coastal Cliffside Ruins)
 * ============================================================================ */
static void build_zone_sunken_ruins(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y;
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_GRASS, COL_WALKABLE);

    /* Sparkling Southern & Eastern Ocean Cliffs */
    fill_rect(bg1, col, 0, 21, HEARTH_MAP_W, 7, T_WORLD_OCEAN, COL_WATER);
    fill_rect(bg1, col, 35, 0, 9, HEARTH_MAP_H, T_WORLD_OCEAN, COL_WATER);
    fill_rect(bg1, col, 0, 20, 35, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 34, 0, 1, 21, T_CLIFF_WALL,  COL_SOLID);

    /* North & West Borders with West Path Entry */
    for (x = 0; x < 35; x++) {
        set_bg1(bg1, col, x, 0, T_BOULDER, COL_SOLID);
        set_bg1(bg1, col, x, 1, T_BOULDER, COL_SOLID);
    }
    for (y = 0; y < 20; y++) {
        set_bg1(bg1, col, 0, y, T_BOULDER, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_BOULDER, COL_SOLID);
    }
    fill_rect(bg1, col, 0, 11, 12, 4, T_ROCKY_PATH, COL_WALKABLE);

    /* Weathered Stone Watchtower Keep & Ancient Courtyard Pillars */
    fill_rect(bg1, col, 12, 6, 18, 12, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 19, 9, 4,  4,  T_SHRINE_RUNE,  COL_WALKABLE);
    fill_rect(bg1, col, 18, 4, 6,  1,  T_CLIFF_LEDGE,  COL_SOLID);
    fill_rect(bg1, col, 18, 5, 6,  2,  T_CLIFF_WALL,   COL_SOLID);
    set_bg1(bg1, col, 18, 6, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 23, 6, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 20, 5, T_WALL_WINDOW,   COL_SOLID);
    set_bg1(bg1, col, 21, 5, T_WALL_WINDOW,   COL_SOLID);
    set_bg1(bg1, col, 12, 6,  T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 29, 6,  T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 12, 17, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 29, 17, T_SHRINE_PILLAR, COL_SOLID);
    set_bg1(bg1, col, 15, 14, T_LANTERN_POST,  COL_SOLID);
    set_bg1(bg1, col, 26, 14, T_LANTERN_POST,  COL_SOLID);
    set_bg1(bg1, col, 11, 15, T_SIGNPOST,      COL_SOLID);
    set_bg2(bg2, 12, 11, O_SHRINE_ARCH);
    set_bg2(bg2, 12, 12, O_SHRINE_ARCH);
}

/* ============================================================================
 * MILESTONE 5: 8 HAND-CRAFTED ENTERABLE BUILDING INTERIORS (ZONES 16..23)
 * Each room fits snugly centered on the 44x28 canvas (x=12..31, y=7..20) with
 * warm cedar/stone walls, bespoke furniture, lit windows, and doorway (20..21,20).
 * ============================================================================ */
static void build_zone_town_interior(uint8_t zone_id, uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_INTERIOR_WALL, COL_SOLID);

    /* Main Room Floor (x=13..30, y=8..19) */
    if (zone_id == ZONE_HAMLET_MILL) {
        fill_rect(bg1, col, 13, 8, 18, 12, T_SHRINE_FLOOR, COL_WALKABLE);
    } else if (zone_id == ZONE_BABANA_TENT) {
        fill_rect(bg1, col, 13, 8, 18, 12, T_WORLD_SAND, COL_WALKABLE);
        fill_rect(bg1, col, 15, 9, 14, 9, T_HEARTH_RUG, COL_WALKABLE);
    } else {
        fill_rect(bg1, col, 13, 8, 18, 12, T_WOOD_FLOOR, COL_WALKABLE);
    }

    /* North Wall Lit Windows & Warm Hearth/Stove */
    set_bg1(bg1, col, 15, 7, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 28, 7, T_WALL_WINDOW, COL_SOLID);

    if (zone_id == ZONE_ALDER_DEPOT) {
        /* Barnaby's Steam & Brass Depot: ticket counter, boiler stove, rail blueprints */
        set_bg1(bg1, col, 20, 7, T_FIREPLACE, COL_SOLID);
        set_bg1(bg1, col, 21, 7, T_FIREPLACE, COL_SOLID);
        fill_rect(bg1, col, 14, 11, 5, 1, T_FENCE, COL_SOLID);
        set_bg1(bg1, col, 14, 9, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 29, 9, T_ATTIC_CHEST, COL_SOLID);
        fill_rect(bg1, col, 20, 11, 4, 3, T_HEARTH_RUG, COL_WALKABLE);
        set_bg1(bg1, col, 24, 10, T_SIGNPOST, COL_SOLID);
        set_bg1(bg1, col, 14, 17, T_RAIL_TRACK, COL_WALKABLE);
        set_bg1(bg1, col, 15, 17, T_RAIL_TRACK, COL_WALKABLE);
    } else if (zone_id == ZONE_ALDER_BAKERY || zone_id == ZONE_SUNHILL_BAKERY) {
        /* Cinnamon & Cider Bakery / Tessa's Golden Crust Tea House */
        set_bg1(bg1, col, 18, 7, T_FIREPLACE, COL_SOLID);
        set_bg1(bg1, col, 19, 7, T_FIREPLACE, COL_SOLID);
        set_bg1(bg1, col, 24, 7, T_FIREPLACE, COL_SOLID);
        fill_rect(bg1, col, 14, 12, 8, 1, T_FENCE, COL_SOLID); /* Pastry display counter */
        fill_rect(bg1, col, 24, 13, 5, 4, T_HEARTH_RUG, COL_WALKABLE);
        set_bg1(bg1, col, 26, 14, T_FLOWER_BED, COL_SOLID);    /* Centerpiece tea table */
        set_bg1(bg1, col, 14, 17, T_FLOWER_BED, COL_SOLID);
        set_bg1(bg1, col, 29, 9,  T_ATTIC_CHEST, COL_SOLID);
    } else if (zone_id == ZONE_HAMLET_MILL) {
        /* Old Stone Windmill: central rotating millstone dais, grain sacks & stone pillars */
        fill_rect(bg1, col, 19, 10, 6, 5, T_COBBLE, COL_WALKABLE);
        set_bg1(bg1, col, 21, 12, T_SHRINE_RUNE, COL_WALKABLE);
        set_bg1(bg1, col, 15, 9,  T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 28, 9,  T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 14, 15, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 15, 16, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 28, 15, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 21, 7,  T_WALL_WINDOW, COL_SOLID);
    } else if (zone_id == ZONE_ELDER_STUDY || zone_id == ZONE_SUNHILL_ARCHIVE) {
        /* Elder Wren's Library / Corin's Cartography & Globe Hall */
        set_bg1(bg1, col, 21, 7, T_FIREPLACE, COL_SOLID);
        set_bg1(bg1, col, 22, 7, T_FIREPLACE, COL_SOLID);
        fill_rect(bg1, col, 17, 10, 10, 5, T_HEARTH_RUG, COL_WALKABLE);
        set_bg1(bg1, col, 14, 9,  T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 14, 11, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 29, 9,  T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 29, 11, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 22, 12, T_SIGNPOST, COL_SOLID); /* Globe stand / study lectern */
        set_bg1(bg1, col, 15, 17, T_FLOWER_BED, COL_SOLID);
        set_bg1(bg1, col, 28, 17, T_FLOWER_BED, COL_SOLID);
    } else if (zone_id == ZONE_WHISKER_GUILD) {
        /* Cheddar & Whiskers Mouse Guildhall: cheese-aging racks, velvet banquet rug & hearth */
        set_bg1(bg1, col, 20, 7, T_FIREPLACE, COL_SOLID);
        set_bg1(bg1, col, 21, 7, T_FIREPLACE, COL_SOLID);
        fill_rect(bg1, col, 16, 10, 12, 6, T_HEARTH_RUG, COL_WALKABLE);
        set_bg1(bg1, col, 14, 9,  T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 14, 14, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 29, 9,  T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 29, 14, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 18, 10, T_FLOWER_BED, COL_SOLID);
        set_bg1(bg1, col, 25, 10, T_FLOWER_BED, COL_SOLID);
    } else {
        /* Golden Babana Caravanserai: desert silk carpets, brass lanterns, palm pots & spice chests */
        set_bg1(bg1, col, 14, 9,  T_PALM_TREE, COL_SOLID);
        set_bg1(bg1, col, 29, 9,  T_PALM_TREE, COL_SOLID);
        set_bg1(bg1, col, 21, 7,  T_FIREPLACE, COL_SOLID);
        set_bg1(bg1, col, 15, 16, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 28, 16, T_ATTIC_CHEST, COL_SOLID);
        set_bg1(bg1, col, 21, 13, T_HEARTH_RUG, COL_WALKABLE);
    }

    /* Warm Entry Lanterns & South Doorway Exit (20..21, 20) */
    set_bg1(bg1, col, 19, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 22, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20, 20, T_WOOD_FLOOR, COL_WALKABLE);
    set_bg1(bg1, col, 21, 20, T_WOOD_FLOOR, COL_WALKABLE);
}

/* ============================================================================
 * ZONE 25: ALDERBROOK GRAND TERMINAL (Vaulted Alpine Grand Central Station!)
 * ============================================================================ */
static void build_zone_alder_station(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y;

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_INTERIOR_WALL, COL_SOLID);

    /* Vaulted Alpine Stone Back Wall with Tall Arched Windows */
    fill_rect(bg1, col, 4, 3, 36, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 4, 4, 36, 1, T_CLIFF_WALL,  COL_SOLID);
    for (x = 8; x <= 36; x += 4) {
        set_bg1(bg1, col, x, 4, T_WALL_WINDOW, COL_SOLID);
    }

    /* Indoor Recessed Mountain Rail Bay (y=5..6) & Granite Departure Platform (y=7..8) */
    fill_rect(bg1, col, 4, 5, 36, 2, T_RAIL_TRACK, COL_SOLID);
    fill_rect(bg1, col, 4, 7, 36, 2, T_COBBLE,     COL_WALKABLE);
    set_bg1(bg1, col, 6,  7, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 21, 7, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 37, 7, T_LANTERN_POST, COL_SOLID);

    /* Granite Platform Balustrade with 3 Wide Grand Stairways down to Main Concourse */
    fill_rect(bg1, col, 4, 9, 36, 1, T_CLIFF_LEDGE, COL_SOLID);
    set_bg1(bg1, col, 11, 9, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 12, 9, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 21, 9, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 22, 9, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 31, 9, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 32, 9, T_STONE_STAIRS, COL_WALKABLE);

    /* Main Vaulted Marble Concourse (x=4..39, y=10..23) */
    fill_rect(bg1, col, 4, 10, 36, 14, T_SHRINE_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 4, 10, 36,  2, T_COBBLE,       COL_WALKABLE);
    fill_rect(bg1, col, 4, 21, 36,  3, T_COBBLE,       COL_WALKABLE);
    fill_rect(bg1, col, 19, 10, 5, 14, T_COBBLE,       COL_WALKABLE);

    /* Colonnade Marble Pillars & Hanging Brass Lamps */
    for (y = 12; y <= 19; y += 7) {
        set_bg1(bg1, col, 9,  y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 15, y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 28, y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 34, y, T_SHRINE_PILLAR, COL_SOLID);
        set_bg1(bg1, col, 12, y, T_LANTERN_POST,  COL_SOLID);
        set_bg1(bg1, col, 31, y, T_LANTERN_POST,  COL_SOLID);
    }

    /* Central Grand Brass Four-Faced Clock & Departure Kiosk */
    fill_rect(bg1, col, 19, 14, 5, 4, T_HEARTH_RUG, COL_WALKABLE);
    set_bg1(bg1, col, 21, 15, T_SIGNPOST,     COL_SOLID);
    set_bg1(bg1, col, 21, 16, T_LANTERN_POST, COL_SOLID);

    /* West Ticket Office Counter & Luggage Vault */
    fill_rect(bg1, col, 4, 12, 5, 8, T_WOOD_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 9, 13, 1, 6, T_WOOD_FLOOR, COL_WALKABLE);
    for (y = 13; y <= 18; y++) {
        set_bg1(bg1, col, 8, y, T_FENCE, COL_SOLID);
    }
    set_bg1(bg1, col, 5, 14, T_ATTIC_CHEST, COL_SOLID);
    set_bg1(bg1, col, 5, 18, T_ATTIC_CHEST, COL_SOLID);

    /* East Alpine Waiting Lounge with Fireplace & Planters */
    fill_rect(bg1, col, 35, 13, 5, 7, T_WOOD_FLOOR, COL_WALKABLE);
    fill_rect(bg1, col, 36, 15, 3, 3, T_HEARTH_RUG, COL_WALKABLE);
    set_bg1(bg1, col, 39, 16, T_FIREPLACE,   COL_SOLID);
    set_bg1(bg1, col, 35, 13, T_FLOWER_BED,  COL_SOLID);
    set_bg1(bg1, col, 35, 19, T_FLOWER_BED,  COL_SOLID);
    set_bg1(bg1, col, 38, 19, T_ATTIC_CHEST, COL_SOLID);

    /* South Grand Archway Exit (x=20..22, y=24) -> Alderbrook Rail Platform */
    set_bg1(bg1, col, 19, 23, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 23, 23, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20, 24, T_COBBLE,       COL_WALKABLE);
    set_bg1(bg1, col, 21, 24, T_COBBLE,       COL_WALKABLE);
    set_bg1(bg1, col, 22, 24, T_COBBLE,       COL_WALKABLE);
}

/* ============================================================================
 * ZONE 26: ALDERBROOK MEMORIAL HILL (Spooky Cliffside Gothic Graveyard & Crypt)
 * ============================================================================ */
static void build_zone_alder_graveyard(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    /* Two somber dried-crimson maples framing the upper Cenotaph terrace */
    static const int8_t maples[][2] = {
        {15, 8}, {27, 8}
    };
    /* Tall dark graveyard cypress / alpine pines along outer ridge and misty edges */
    static const int8_t pines[][2] = {
        {3, 7}, {11, 7}, {31, 7}, {40, 7},
        {3, 15}, {40, 19}, {40, 24}, {9, 24}
    };
    /* Gnarled leafless dead trees (T_TREE_TRUNK with O_NONE -> CM_DEAD_TREE) */
    static const int8_t dead_trees[][2] = {
        {3, 10}, {10, 9}, {39, 9}, {3, 18}, {8, 17}, {3, 23}, {8, 23}, {39, 22}
    };
    /* Tightly clustered cemetery rows: {x, y, kind} (kind 0 = Arch/Cross/Tilt, 1 = Paired stones) */
    static const int8_t graves[][3] = {
        /* Upper Northeast Founders' Burial Grove */
        {32, 7, 0}, {33, 7, 1}, {35, 7, 0}, {36, 7, 0}, {37, 7, 1},
        {32, 9, 1}, {34, 9, 0}, {35, 9, 0}, {37, 9, 0},
        /* Forgotten Lakeside Graves (Southwest Tarn) */
        {4, 17, 0}, {5, 17, 1}, {7, 17, 0},
        /* Lower West Burial Quadrant (4 tight rows, 1-tile walkable aisles at y=18,20,22,24) */
        {11, 17, 0}, {12, 17, 1}, {13, 17, 0}, {16, 17, 0}, {17, 17, 1}, {18, 17, 0}, {19, 17, 0},
        {10, 19, 1}, {11, 19, 0}, {13, 19, 0}, {14, 19, 1}, {16, 19, 0}, {18, 19, 0}, {19, 19, 1},
        {11, 21, 0}, {12, 21, 0}, {14, 21, 1}, {15, 21, 0}, {17, 21, 0}, {18, 21, 1}, {19, 21, 0},
        {11, 23, 1}, {12, 23, 0}, {14, 23, 0}, {16, 23, 1}, {17, 23, 0}, {19, 23, 0},
        /* Lower Center Burial Quadrant */
        {23, 17, 0}, {24, 17, 1}, {26, 17, 0}, {27, 17, 0},
        {23, 19, 1}, {25, 19, 0}, {26, 19, 0}, {27, 19, 1},
        {23, 21, 0}, {24, 21, 0}, {26, 21, 1}, {27, 21, 0},
        {23, 23, 0}, {25, 23, 1}, {26, 23, 0}, {27, 23, 0},
        /* Lower East Burial Quadrant */
        {31, 17, 0}, {32, 17, 1}, {34, 17, 0}, {35, 17, 0}, {37, 17, 1},
        {31, 19, 1}, {32, 19, 0}, {34, 19, 0}, {36, 19, 1}, {37, 19, 0},
        {31, 21, 0}, {33, 21, 1}, {34, 21, 0}, {36, 21, 0}, {37, 21, 1},
        {31, 23, 1}, {32, 23, 0}, {34, 23, 0}, {35, 23, 1}, {37, 23, 0}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 29 + y * 43) & 15;
            if ((hash == 4 || hash == 11) && y >= 16 && y <= 24 && x >= 3 && x <= 39) {
                set_bg1(bg1, col, x, y, T_TALL_GRASS, COL_TALL_GRASS);
            } else if (hash == 14 && y >= 6 && y <= 24 && x >= 4 && x <= 38) {
                set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            } else {
                set_bg1(bg1, col, x, y, T_AUTUMN_GRASS, COL_WALKABLE);
            }
        }
    }

    /* Distant Misty Alpine Horizon & Perimeter Granite Cliffs */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 3, T_MTN_SKY,     COL_SOLID);
    fill_rect(bg1, col, 0, 3, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 0, 4, HEARTH_MAP_W, 1, T_CLIFF_WALL,  COL_SOLID);
    for (y = 5; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL,  COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* Walkways: East Entry from Alderbrook -> Main Avenue -> Upper Ridge & Mausoleum */
    fill_rect(bg1, col, 10, 14, 34, 2, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 12, 10,  2, 5, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 29, 10,  2, 5, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col,  6, 10, 26, 2, T_ROCKY_PATH, COL_WALKABLE);
    /* Two Main North-South Cemetery Aisles */
    fill_rect(bg1, col, 21, 16,  2, 9, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 28, 16,  2, 9, T_ROCKY_PATH, COL_WALKABLE);
    /* Worn Earthen Walk-Aisles between Tight Headstone Rows (y=18, 20, 22, 24) */
    fill_rect(bg1, col, 10, 18, 29, 1, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 10, 20, 29, 1, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 10, 22, 29, 1, T_DIRT, COL_WALKABLE);
    fill_rect(bg1, col, 10, 24, 29, 1, T_DIRT, COL_WALKABLE);
    /* Re-stamp N-S stone aisles over horizontal dirt walkways for crisp crossroads */
    fill_rect(bg1, col, 21, 16,  2, 9, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 28, 16,  2, 9, T_ROCKY_PATH, COL_WALKABLE);

    /* Terraced Retaining Wall Separating Upper Ridge (y=5..11) from Lower Yard + Real Stone Stairs */
    fill_rect(bg1, col, 2, 12, 40, 1, T_CLIFF_LEDGE, COL_SOLID);
    set_bg1(bg1, col, 12, 12, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 13, 12, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 29, 12, T_STONE_STAIRS, COL_WALKABLE);
    set_bg1(bg1, col, 30, 12, T_STONE_STAIRS, COL_WALKABLE);

    /* East Wrought-Iron Gate, Vigil Lanterns & Southern Cliff Ledge Cap */
    set_bg1(bg1, col, 42, 16, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 43, 16, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 39, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 39, 16, T_LANTERN_POST, COL_SOLID);
    for (x = 35; x <= 38; x++) {
        set_bg1(bg1, col, x, 13, T_FENCE, COL_SOLID);
    }

    /* Northwest Weathered Stone Mausoleum / Old Family Crypt (x=4..9, y=5..8) */
    fill_rect(bg1, col, 4, 5, 6, 2, T_WINDMILL_ROOF, COL_SOLID);
    fill_rect(bg1, col, 4, 7, 6, 2, T_WINDMILL_WALL, COL_SOLID);
    for (x = 4; x <= 9; x++) {
        set_bg2(bg2, x, 7, O_ROOF_EAVE);
    }
    set_bg1(bg1, col, 6, 8, T_WINDMILL_DOOR, COL_SOLID);
    set_bg1(bg1, col, 7, 8, T_WINDMILL_DOOR, COL_SOLID);
    fill_rect(bg1, col, 5, 9, 4, 1, T_COBBLE, COL_WALKABLE);
    set_bg1(bg1, col, 4, 9, T_LANTERN_UNLIT, COL_SOLID);
    set_bg1(bg1, col, 9, 9, T_LANTERN_UNLIT, COL_SOLID);

    /* Rowan's Parents' Solemn Cenotaph Terrace on Upper Ridge (x=17..25, y=6..9) */
    fill_rect(bg1, col, 17, 6, 9, 4, T_COBBLE,       COL_WALKABLE);
    set_bg1(bg1, col, 17, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 18, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 19, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 20, 6, T_FLOWER_BED,    COL_SOLID);
    set_bg1(bg1, col, 21, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 22, 6, T_FLOWER_BED,    COL_SOLID);
    set_bg1(bg1, col, 23, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 24, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 25, 6, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 17, 7, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 17, 8, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 25, 7, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 25, 8, T_FENCE,         COL_SOLID);
    set_bg1(bg1, col, 19, 7, T_SHRINE_PILLAR, COL_SOLID); /* CM_GRAVE_OBELISK */
    set_bg1(bg1, col, 21, 7, T_SIGNPOST,      COL_SOLID); /* Cenotaph Stone */
    set_bg1(bg1, col, 23, 7, T_SHRINE_PILLAR, COL_SOLID); /* CM_GRAVE_OBELISK */
    set_bg1(bg1, col, 21, 8, T_SHRINE_RUNE,   COL_WALKABLE);
    set_bg1(bg1, col, 18, 8, T_LANTERN_POST,  COL_SOLID);
    set_bg1(bg1, col, 24, 8, T_LANTERN_POST,  COL_SOLID);

    /* Dark Misty Reflecting Tarn (Southwest — organic shoreline) */
    fill_rect(bg1, col, 5, 19, 3, 2, T_WATER, COL_WATER);
    fill_rect(bg1, col, 4, 21, 4, 2, T_WATER, COL_WATER);
    set_bg1(bg1, col, 9, 19, T_LANTERN_POST,  COL_SOLID);

    /* Wrought-Iron Cemetery Dividing Fence (y=16) with Open Iron Gateways */
    for (x = 10; x <= 38; x++) {
        if (x != 14 && x != 15 && x != 21 && x != 22 && x != 28 && x != 29 && x != 33) {
            set_bg1(bg1, col, x, 16, T_FENCE, COL_SOLID);
        }
    }

    /* Dense, Tightly Clustered Headstones, Gothic Crosses, Leaning Stones & Family Plots */
    for (i = 0; i < sizeof(graves) / sizeof(graves[0]); i++) {
        set_bg1(bg1, col, graves[i][0], graves[i][1],
                (graves[i][2] == 0) ? T_SHRINE_PILLAR : T_BOULDER, COL_SOLID);
    }

    /* Mix of Lit Vigil Lamps & Cold Unlit Iron Lamps along the Stone Crossroads */
    set_bg1(bg1, col, 20, 13, T_LANTERN_POST,  COL_SOLID);
    set_bg1(bg1, col, 11, 13, T_LANTERN_UNLIT, COL_SOLID);
    set_bg1(bg1, col, 31, 13, T_LANTERN_UNLIT, COL_SOLID);
    set_bg1(bg1, col, 20, 24, T_LANTERN_UNLIT, COL_SOLID);
    set_bg1(bg1, col, 28, 24, T_LANTERN_POST,  COL_SOLID);

    /* Gnarled Leafless Dead Trees, Dark Cypress Pines & Two Somber Ridge Maples */
    for (i = 0; i < sizeof(dead_trees) / sizeof(dead_trees[0]); i++) {
        set_bg1(bg1, col, dead_trees[i][0], dead_trees[i][1], T_TREE_TRUNK, COL_SOLID);
    }
    for (i = 0; i < sizeof(maples) / sizeof(maples[0]); i++) {
        place_autumn_maple(bg1, bg2, col, maples[i][0], maples[i][1]);
    }
    for (i = 0; i < sizeof(pines) / sizeof(pines[0]); i++) {
        place_alpine_pine(bg1, bg2, col, pines[i][0], pines[i][1]);
    }
}

/* ============================================================================
 * ZONE 27: SILVERFALL DEEPWOOD (Multi-Trail Alpine Forest, Twin Waterfalls & Wildlife)
 * ============================================================================ */
static void build_zone_deep_woods(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    static const int8_t maples[][2] = {
        {5, 8}, {5, 19}, {29, 24}, {38, 8},
        {6, 22}, {11, 23}, {30, 18}, {37, 16}, {35, 24}
    };
    static const int8_t pines[][2] = {
        {3, 7}, {3, 12}, {3, 24}, {13, 13}, {31, 13},
        {40, 7}, {40, 14}, {40, 24}, {17, 24}, {26, 24}
    };
    static const int8_t boulders[][2] = {
        {8, 13}, {12, 18}, {15, 22}, {27, 22}, {32, 16}, {36, 13}, {23, 8}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 19 + y * 53) & 15;
            if (hash == 10 && y > 5 && y < 25 && x > 3 && x < 40) {
                set_bg1(bg1, col, x, y, T_FLOWERS, COL_WALKABLE);
            } else if ((hash == 3 || hash == 7) && y > 16 && y < 24 && x > 28 && x < 39) {
                set_bg1(bg1, col, x, y, T_TALL_GRASS, COL_TALL_GRASS);
            } else {
                set_bg1(bg1, col, x, y, T_AUTUMN_GRASS, COL_WALKABLE);
            }
        }
    }

    /* Alpine Peaks Horizon & Outer Mountain Rim */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 3, T_MTN_SKY,     COL_SOLID);
    fill_rect(bg1, col, 0, 3, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 0, 4, HEARTH_MAP_W, 1, T_CLIFF_WALL,  COL_SOLID);
    for (y = 5; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL,  COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* Mid-Forest Granite Cliff Terrace Separating High Ridge Overlook from Cascade Valley */
    fill_rect(bg1, col, 2, 10, 40, 1, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 2, 11, 40, 1, T_CLIFF_WALL,  COL_SOLID);
    /* Two Stone Stairways connecting Upper & Lower Trails */
    fill_rect(bg1, col, 9,  10, 2, 2, T_STONE_STAIRS, COL_WALKABLE);
    fill_rect(bg1, col, 33, 10, 2, 2, T_STONE_STAIRS, COL_WALKABLE);

    /* Twin Cascading Silverfall Waterfalls (West x=16..18, East x=26..28) & Plunge Basin! */
    for (y = 4; y <= 12; y++) {
        set_bg1(bg1, col, 16, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 17, y, ((y & 1) != 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 18, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 26, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 27, y, ((y & 1) != 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 28, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
    }
    /* Crystal Plunge Pool Basin (x=15..29, y=13..15 + cliff base x=19..25, y=12) */
    fill_rect(bg1, col, 19, 12,  7, 1, T_WATER, COL_WATER);
    fill_rect(bg1, col, 15, 13, 15, 3, T_WATER, COL_WATER);
    fill_rect(bg1, col, 16, 13,  3, 1, T_RAPIDS, COL_WATER);
    fill_rect(bg1, col, 26, 13,  3, 1, T_RAPIDS, COL_WATER);
    for (y = 16; y < HEARTH_MAP_H - 2; y++) {
        set_bg1(bg1, col, 21, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 22, y, ((y & 1) != 0) ? T_RAPIDS : T_WATER, COL_WATER);
        set_bg1(bg1, col, 23, y, ((y & 1) == 0) ? T_RAPIDS : T_WATER, COL_WATER);
    }

    /* TRAIL 1: High Ridge Overlook (y=6..8, crosses both waterfall crests via timber bridges!) */
    fill_rect(bg1, col, 7, 7, 29, 2, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 9, 8,  2, 2, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 33, 8, 2, 2, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 20, 5, 5, 4, T_SHRINE_FLOOR, COL_WALKABLE); /* Overlook Sanctuary Niche */
    for (x = 15; x <= 19; x++) {
        set_bg1(bg1, col, x, 6, T_BRIDGE_RAIL_N, COL_SOLID);
        set_bg1(bg1, col, x, 7, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 8, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 9, T_BRIDGE_RAIL_S, COL_SOLID);
    }
    for (x = 25; x <= 29; x++) {
        set_bg1(bg1, col, x, 6, T_BRIDGE_RAIL_N, COL_SOLID);
        set_bg1(bg1, col, x, 7, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 8, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 9, T_BRIDGE_RAIL_S, COL_SOLID);
    }

    /* TRAIL 2: Cascade Riverbend (West Entry x=0..12, y=14..16 -> South Bend -> Main Bridge) */
    fill_rect(bg1, col, 0,  14, 12, 3, T_ROCKY_PATH, COL_WALKABLE);
    set_bg1(bg1, col, 0, 17, T_CLIFF_LEDGE, COL_SOLID);
    set_bg1(bg1, col, 1, 17, T_CLIFF_LEDGE, COL_SOLID);
    fill_rect(bg1, col, 9,  12,  3, 8, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 9,  19, 26, 2, T_ROCKY_PATH, COL_WALKABLE);
    for (x = 20; x <= 24; x++) {
        set_bg1(bg1, col, x, 18, T_BRIDGE_RAIL_N, COL_SOLID);
        set_bg1(bg1, col, x, 19, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 20, T_BRIDGE,        COL_WALKABLE);
        set_bg1(bg1, col, x, 21, T_BRIDGE_RAIL_S, COL_SOLID);
    }
    /* Dedicated Waterfall Plunge Pool Fishing Platform (3x2 cedar deck facing north waterfalls) */
    fill_rect(bg1, col, 16, 15, 3, 2, T_DOCK_PIER,  COL_WALKABLE);
    fill_rect(bg1, col, 16, 17, 3, 2, T_ROCKY_PATH, COL_WALKABLE);
    set_bg1(bg1, col, 15, 16, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 19, 16, T_LANTERN_POST, COL_SOLID);

    /* TRAIL 3: Sunken Hollow East Path leading into Briarmire Swamp (x=33..43, y=19..21) */
    fill_rect(bg1, col, 33, 12,  3, 9, T_ROCKY_PATH, COL_WALKABLE);
    fill_rect(bg1, col, 34, 19, 10, 3, T_ROCKY_PATH, COL_WALKABLE);
    set_bg1(bg1, col, 42, 22, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 43, 22, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 39, 18, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 39, 22, T_LANTERN_POST, COL_SOLID);

    /* Trailhead Signpost & Mossy Lanterns */
    set_bg1(bg1, col, 6,  14, T_SIGNPOST,     COL_SOLID);
    set_bg1(bg1, col, 11, 16, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20,  5, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 24,  5, T_LANTERN_POST, COL_SOLID);

    for (i = 0; i < sizeof(boulders) / sizeof(boulders[0]); i++) {
        set_bg1(bg1, col, boulders[i][0], boulders[i][1], T_BOULDER, COL_SOLID);
    }
    for (i = 0; i < sizeof(maples) / sizeof(maples[0]); i++) {
        place_autumn_maple(bg1, bg2, col, maples[i][0], maples[i][1]);
    }
    for (i = 0; i < sizeof(pines) / sizeof(pines[0]); i++) {
        place_alpine_pine(bg1, bg2, col, pines[i][0], pines[i][1]);
    }
}

/* ============================================================================
 * ZONE 28: BRIARMIRE SWAMP (Cattails, Tall Grass, Bubbling Mud, Frogs & Witch House)
 * ============================================================================ */
static void build_zone_misty_swamp(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x, y, hash;
    uint16_t i;
    static const int8_t trees[][2] = {
        {4, 7}, {4, 11}, {10, 6}, {39, 7}, {39, 13},
        {4, 25}, {8, 25}, {17, 25}, {39, 25}
    };
    static const int8_t cattails[][2] = {
        {6, 9}, {7, 11}, {12, 6}, {14, 9}, {14, 11},
        {14, 20}, {14, 24}, {23, 20}, {23, 24},
        {32, 19}, {32, 23}, {39, 19}, {36, 24},
        {28, 6}, {36, 7}, {37, 11}, {6, 18}, {10, 24}
    };

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);

    /* Base Murky Emerald-Teal Swamp Bog Lagoon */
    for (y = 0; y < HEARTH_MAP_H; y++) {
        for (x = 0; x < HEARTH_MAP_W; x++) {
            hash = (x * 17 + y * 37) & 15;
            /* Bubbling bog pockets scattered through deep mire */
            set_bg1(bg1, col, x, y, (hash == 5 || hash == 12) ? T_RAPIDS : T_WATER, COL_WATER);
        }
    }

    /* Perimeter Peat Embankments */
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, 3, T_CLIFF_WALL,  COL_SOLID);
    fill_rect(bg1, col, 0, 3, HEARTH_MAP_W, 1, T_CLIFF_LEDGE, COL_SOLID);
    for (y = 4; y < HEARTH_MAP_H; y++) {
        set_bg1(bg1, col, 0, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 1, y, T_CLIFF_WALL, COL_SOLID);
        set_bg1(bg1, col, HEARTH_MAP_W - 2, y, T_CLIFF_WALL, COL_SOLID);
    }
    for (x = 0; x < HEARTH_MAP_W; x++) {
        set_bg1(bg1, col, x, HEARTH_MAP_H - 1, T_CLIFF_WALL,  COL_SOLID);
        set_bg1(bg1, col, x, HEARTH_MAP_H - 2, T_CLIFF_LEDGE, COL_SOLID);
    }

    /* 1. West Entry Mud Bank from Silverfall Deepwood (flush with west & south peat cliffs) */
    fill_rect(bg1, col, 2, 17, 9, 9, T_GRASS_ALT, COL_WALKABLE);
    fill_rect(bg1, col, 0, 19, 9, 3, T_DIRT,      COL_WALKABLE);
    set_bg1(bg1, col, 0, 22, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 1, 22, T_CLIFF_LEDGE,  COL_SOLID);
    set_bg1(bg1, col, 4, 18, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 4, 22, T_LANTERN_POST, COL_SOLID);

    /* 2. Northwest Cattail Reed Shoal (flush with north & west cliffs) — Moon-Reed #0 */
    fill_rect(bg1, col, 2, 4, 14, 9, T_GRASS_ALT, COL_WALKABLE);
    fill_rect(bg1, col, 7, 7,  5, 4, T_DIRT,      COL_WALKABLE);
    fill_rect(bg1, col, 6, 6,  3, 2, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 11, 8, 3, 3, T_TALL_GRASS, COL_TALL_GRASS);
    set_bg1(bg1, col, 9, 8, T_SHRINE_RUNE, COL_WALKABLE); /* Glowing Moon-Reed #0 */

    /* 3. South Mud-Bubble Clearing (flush with south cliff) — Moon-Reed #1 + Bog Fishing Pier */
    fill_rect(bg1, col, 13, 19, 12, 7, T_GRASS_ALT, COL_WALKABLE);
    fill_rect(bg1, col, 15, 20,  8, 3, T_DIRT,      COL_WALKABLE);
    fill_rect(bg1, col, 14, 21,  2, 3, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 21, 21,  3, 3, T_TALL_GRASS, COL_TALL_GRASS);
    set_bg1(bg1, col, 19, 22, T_SHRINE_RUNE, COL_WALKABLE); /* Glowing Moon-Reed #1 */
    /* Bog Fishing Platform (3x3 sturdy timber deck anchored into bank & jutting north over lagoon) */
    fill_rect(bg1, col, 17, 17, 3, 3, T_DOCK_PIER, COL_WALKABLE);
    set_bg1(bg1, col, 16, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20, 19, T_LANTERN_POST, COL_SOLID);

    /* 4. Southeast Mossy Fen Bank (flush with south & east cliffs) — Moon-Reed #2 */
    fill_rect(bg1, col, 31, 18, 11, 8, T_GRASS_ALT, COL_WALKABLE);
    fill_rect(bg1, col, 33, 19,  6, 4, T_DIRT,      COL_WALKABLE);
    fill_rect(bg1, col, 32, 20,  2, 3, T_TALL_GRASS, COL_TALL_GRASS);
    fill_rect(bg1, col, 37, 20,  2, 3, T_TALL_GRASS, COL_TALL_GRASS);
    set_bg1(bg1, col, 36, 21, T_SHRINE_RUNE, COL_WALKABLE); /* Glowing Moon-Reed #2 */

    /* 5. Northeast Stilt-House Island — Witch Morwen's Creaky Bog Cottage! (flush with N & E cliffs) */
    fill_rect(bg1, col, 27, 4, 15, 11, T_GRASS_ALT, COL_WALKABLE);
    fill_rect(bg1, col, 29, 9,  8,  5, T_DIRT,      COL_WALKABLE);
    place_cottage(bg1, bg2, col, 30, 7); /* Roof y=7..8, walls y=9, door (32,9), portal (32,10) */
    set_bg1(bg1, col, 29, 10, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 35, 10, T_FLOWER_BED,   COL_SOLID);
    set_bg1(bg1, col, 28, 11, T_SIGNPOST,     COL_SOLID);
    set_bg1(bg1, col, 28, 13, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 36, 13, T_LANTERN_POST, COL_SOLID);

    /* Creaky Mossy Timber Boardwalks Bridging All 5 Swamp Banks! */
    /* West Bank -> Northwest Reed Shoal (x=8..9, y=12..17) */
    fill_rect(bg1, col, 8, 12, 2, 6, T_BRIDGE, COL_WALKABLE);
    /* West Bank -> South Mud Clearing (x=9..13, y=20..21) */
    fill_rect(bg1, col, 9, 20, 5, 2, T_BRIDGE, COL_WALKABLE);
    /* Northwest Shoal -> Witch's Island (x=15..27, y=10..11) */
    fill_rect(bg1, col, 15, 10, 13, 2, T_BRIDGE, COL_WALKABLE);
    /* South Mud Clearing -> Southeast Mossy Fen (x=24..31, y=20..21) */
    fill_rect(bg1, col, 24, 20, 8, 2, T_BRIDGE, COL_WALKABLE);
    /* Southeast Fen -> Witch's Island (x=33..34, y=14..18) */
    fill_rect(bg1, col, 33, 14, 2, 5, T_BRIDGE, COL_WALKABLE);

    /* Tall Cattail Reeds, Bog Bushes & Gnarled Swamp Trees */
    for (i = 0; i < sizeof(cattails) / sizeof(cattails[0]); i++) {
        set_bg1(bg1, col, cattails[i][0], cattails[i][1], T_BUSH, COL_SOLID);
    }
    for (i = 0; i < sizeof(trees) / sizeof(trees[0]); i++) {
        place_tree(bg1, bg2, col, trees[i][0], trees[i][1]);
    }
}

/* ============================================================================
 * ZONE 29: MORWEN'S BOG COTTAGE (Creaky Candlelit Swamp Witch Interior)
 * ============================================================================ */
static void build_zone_witch_house(uint8_t *bg1, uint8_t *bg2, uint8_t *col) {
    int x;

    hearth_memset(bg2, O_NONE, (uint16_t)HEARTH_MAP_CELLS);
    fill_rect(bg1, col, 0, 0, HEARTH_MAP_W, HEARTH_MAP_H, T_INTERIOR_WALL, COL_SOLID);
    fill_rect(bg1, col, 13, 8, 17, 12, T_WOOD_FLOOR, COL_WALKABLE);

    /* Back Wall with Foggy Swamp Windows & Central Cauldron Hearth */
    for (x = 13; x <= 29; x++) {
        set_bg1(bg1, col, x, 7, T_INTERIOR_WALL, COL_SOLID);
    }
    set_bg1(bg1, col, 16, 7, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 26, 7, T_WALL_WINDOW, COL_SOLID);
    set_bg1(bg1, col, 21, 7, T_FIREPLACE,   COL_SOLID);

    /* Central Bubbling Arcane Cauldron & Woven Rug Circle */
    fill_rect(bg1, col, 19, 10, 5, 4, T_HEARTH_RUG, COL_WALKABLE);
    set_bg1(bg1, col, 21, 11, T_FIREPLACE,   COL_SOLID);

    /* West Apothecary Bench, Potion Chests & Potted Marsh Herbs */
    set_bg1(bg1, col, 14, 9,  T_ATTIC_CHEST, COL_SOLID);
    set_bg1(bg1, col, 16, 9,  T_ATTIC_CHEST, COL_SOLID);
    set_bg1(bg1, col, 14, 12, T_FENCE,       COL_SOLID);
    set_bg1(bg1, col, 15, 12, T_FENCE,       COL_SOLID);
    set_bg1(bg1, col, 16, 12, T_FENCE,       COL_SOLID);
    set_bg1(bg1, col, 14, 15, T_FLOWER_BED,  COL_SOLID);
    set_bg1(bg1, col, 14, 17, T_FLOWER_BED,  COL_SOLID);

    /* East Grimoire Lectern, Herb Trunks & Patchwork Cot */
    set_bg1(bg1, col, 26, 9,  T_ATTIC_CHEST, COL_SOLID);
    set_bg1(bg1, col, 28, 9,  T_ATTIC_CHEST, COL_SOLID);
    set_bg1(bg1, col, 26, 12, T_SIGNPOST,    COL_SOLID);
    set_bg1(bg1, col, 28, 14, T_BED_QUILT,   COL_SOLID);
    set_bg1(bg1, col, 28, 16, T_FLOWER_BED,  COL_SOLID);

    /* Flickering Candle Lanterns & Creaky South Doorway Exit (20..21, 20) */
    set_bg1(bg1, col, 15, 18, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 27, 18, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 19, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 22, 19, T_LANTERN_POST, COL_SOLID);
    set_bg1(bg1, col, 20, 20, T_WOOD_FLOOR,   COL_WALKABLE);
    set_bg1(bg1, col, 21, 20, T_WOOD_FLOOR,   COL_WALKABLE);
}

void hearth_build_zone_map(uint8_t zone_id, uint8_t *bg1, uint8_t *bg2, uint8_t *col, uint8_t *out_w, uint8_t *out_h) {
    if (zone_id == ZONE_EVERTALE_WORLD) {
        /* 256x192 Globe streams directly from ROM via hearth_globe_cell() — zero RAM fill needed! */
        if (out_w) *out_w = (uint8_t)HEARTH_MAP_W;
        if (out_h) *out_h = (uint8_t)HEARTH_MAP_H;
        return;
    }
    if (out_w) *out_w = (uint8_t)HEARTH_MAP_W;
    if (out_h) *out_h = (uint8_t)HEARTH_MAP_H;
    if (zone_id == ZONE_ALDERBROOK) {
        build_zone_alderbrook(bg1, bg2, col);
    } else if (zone_id == ZONE_ROWAN_HOME) {
        build_zone_rowan_home(bg1, bg2, col);
    } else if (zone_id == ZONE_ROWAN_UPSTAIRS) {
        build_zone_rowan_upstairs(bg1, bg2, col);
    } else if (zone_id == ZONE_WHISPERING_WOODS) {
        build_zone_whispering_woods(bg1, bg2, col);
    } else if (zone_id == ZONE_HOLLOW_GLADE) {
        build_zone_hollow_glade(bg1, bg2, col);
    } else if (zone_id == ZONE_WHISKERBURGH) {
        build_zone_whiskerburgh(bg1, bg2, col);
    } else if (zone_id == ZONE_SEWERS) {
        build_zone_sewers(bg1, bg2, col);
    } else if (zone_id == ZONE_BOARHOLD) {
        build_zone_boarhold(bg1, bg2, col);
    } else if (zone_id == ZONE_SUNHILL_MARKET) {
        build_zone_sunhill_market(bg1, bg2, col);
    } else if (zone_id == ZONE_CASTLE_GATE) {
        build_zone_castle_gate(bg1, bg2, col);
    } else if (zone_id == ZONE_BRAMBLE_EDGE) {
        build_zone_bramble_edge(bg1, bg2, col);
    } else if (zone_id == ZONE_SUNKEN_RUINS) {
        build_zone_sunken_ruins(bg1, bg2, col);
    } else if (zone_id == ZONE_TIMBER_PIER) {
        build_zone_timber_pier(bg1, bg2, col);
    } else if (zone_id == ZONE_CORAL_COVE) {
        build_zone_coral_cove(bg1, bg2, col);
    } else if (zone_id == ZONE_BABANA_OASIS) {
        build_zone_babana_oasis(bg1, bg2, col);
    } else if (zone_id >= ZONE_ALDER_DEPOT && zone_id <= ZONE_BABANA_TENT) {
        build_zone_town_interior(zone_id, bg1, bg2, col);
    } else if (zone_id == ZONE_ALDER_STATION) {
        build_zone_alder_station(bg1, bg2, col);
    } else if (zone_id == ZONE_ALDER_GRAVEYARD) {
        build_zone_alder_graveyard(bg1, bg2, col);
    } else if (zone_id == ZONE_DEEP_WOODS) {
        build_zone_deep_woods(bg1, bg2, col);
    } else if (zone_id == ZONE_MISTY_SWAMP) {
        build_zone_misty_swamp(bg1, bg2, col);
    } else if (zone_id == ZONE_WITCH_HOUSE) {
        build_zone_witch_house(bg1, bg2, col);
    } else {
        hearth_build_sandbox_map(bg1, bg2, col);
    }
}

/* ============================================================================
 * ILLUSTRATED OPENING CINEMA SCRIPT (7 Scenes, 27 Beats — Quiet Town -> Wonder -> Eclipse)
 * ============================================================================ */
const HearthCinemaBeat HEARTH_CINEMA_SCRIPT[HEARTH_CINEMA_BEAT_COUNT] = {
    /* Scene 1: Peaceful Alderbrook Morning Montage (Slow, Gentle Melodic Prologue!) */
    { 1u, CG_PROLOGUE_TOWN, BGM_PROLOGUE, CIN_CAM_PAN_RIGHT, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Alderbrook", "",
      "High in the autumn pines sits Alderbrook -",
      "a quiet town where everyone knows your name." },
    { 1u, CG_PROLOGUE_BAKERY, BGM_PROLOGUE, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Alderbrook", "",
      "Mornings begin with woodsmoke and warm",
      "bread cooling on Maple's bakery sill." },
    { 1u, CG_PROLOGUE_STREAM, BGM_PROLOGUE, CIN_CAM_PAN_LEFT, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Alderbrook", "",
      "Down by the cold mountain stream, old Jasper",
      "spends the afternoon waiting on the trout." },
    { 1u, CG_PROLOGUE_STATION, BGM_PROLOGUE, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Alderbrook", "",
      "And every evening, Barnaby checks his watch -",
      "you can set a clock by the 6:15 down the pass." },

    /* Scene 2: The 6:15 Train & Mido's Dash (Peaceful Dusk -> Anthem Ignites!) */
    { 2u, CG_ALDERBROOK_DUSK, BGM_PROLOGUE, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "The 6:15 Train", "",
      "Since his parents never came back from the",
      "ridge, Rowan has lived with Grandma Mara." },
    { 2u, CG_ALDERBROOK_DUSK, BGM_PROLOGUE, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "The 6:15 Train", "Grandma Mara",
      "Rowan! There's the whistle.",
      "Come in before the fog settles." },
    { 2u, CG_ALDERBROOK_DUSK, BGM_CINEMA_WONDER, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_HERO,
      "The 6:15 Train", "Young Rowan",
      "Just a second, Grandma - Mido slipped",
      "under the fence! Wait, Mido!" },

    /* Scene 3: Into Whispering Woods */
    { 3u, CG_HOLLOW_OAK_CHASE, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Whispering Woods", "",
      "The kit didn't stop at the trestle.",
      "He bolted straight into the timber." },
    { 3u, CG_HOLLOW_OAK_CHASE, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_HERO,
      "Whispering Woods", "Young Rowan",
      "Mido, come back! You'll lose your scarf!",
      "...Wait. What is that in the oak?" },
    { 3u, CG_HOLLOW_OAK_CHASE, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Whispering Woods", "",
      "The hollow trunk wasn't dark at all.",
      "A warm summer breeze drifted out of it." },
    /* Auto-Paced Emerald Dragon-style Anime Visual Scene: Approach (1A->1B) -> Hand Touch (2A->2B) -> Mode 7 Vortex */
    { 3u, CG_PORTAL_REACH, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_PORTAL_TOUCH, SFX_TEXT_ELDER,
      "Whispering Woods", "",
      "Golden wind rushed from the hollow oak -",
      "and Mido leaped straight into the light!" },
    { 3u, CG_PORTAL_STEP, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_PORTAL_STEP, SFX_TEXT_ELDER,
      "Whispering Woods", "",
      "Rowan reached out - his fingers met warm",
      "light that burst across the clearing!" },
    { 4u, CG_PORTAL_VORTEX, BGM_VORTEX, CIN_CAM_ZOOM_IN, CIN_FX_PORTAL_VORTEX, SFX_TEXT_ELDER,
      "Between Worlds", "",
      "Golden wind rushed past as two worlds",
      "spun into one..." },

    /* Scene 4: A Glimpse of Evertale */
    { 4u, CG_EVERTALE_VISTA, BGM_CINEMA_WONDER, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "Evertale", "",
      "One step past the roots, and the mountain",
      "cold was gone." },
    { 4u, CG_EVERTALE_VISTA, BGM_CINEMA_WONDER, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "Evertale", "",
      "No rail line. No pine ridge.",
      "Just a valley that shouldn't exist." },
    { 4u, CG_EVERTALE_VISTA, BGM_CINEMA_WONDER, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_HERO,
      "Evertale", "Young Rowan",
      "Mido... is this one of Grandma's stories?",
      "Where did all the snow go?" },

    /* Scene 5: The Violet Eclipse & Shadow Grandma */
    { 5u, CG_SHADOW_GRANDMA, BGM_SHADOW, CIN_CAM_SHAKE_FLASH, CIN_FX_VIOLET_STORM, SFX_TEXT_ELDER,
      "The Eclipse", "",
      "Then the wind stopped.",
      "The light drained out of the valley." },
    { 5u, CG_SHADOW_GRANDMA, BGM_SHADOW, CIN_CAM_SHAKE_FLASH, CIN_FX_VIOLET_STORM, SFX_TEXT_ELDER,
      "The Eclipse", "",
      "Something stepped from the thorns wearing",
      "the one face Rowan trusted most." },
    { 5u, CG_SHADOW_GRANDMA_B, BGM_SHADOW, CIN_CAM_SHAKE_FLASH, CIN_FX_VIOLET_STORM, SFX_TEXT_ELDER,
      "The Eclipse", "Shadow Grandma",
      "Give me what you're holding, little one.",
      "Hearts only break when you leave them open." },
    { 5u, CG_SHADOW_GRANDMA_B, BGM_SHADOW, CIN_CAM_SHAKE_FLASH, CIN_FX_VIOLET_STORM, SFX_TEXT_HERO,
      "The Eclipse", "Young Rowan",
      "Grandma...? No, you're not her!",
      "Stay back!" },
    { 5u, CG_SHADOW_GRANDMA_B, BGM_SHADOW, CIN_CAM_SHAKE_FLASH, CIN_FX_VIOLET_STORM, SFX_TEXT_ELDER,
      "The Eclipse", "",
      "Rowan grabbed Mido and ran blind until",
      "the bark closed behind him." },

    /* Scene 6: Only a Bad Dream */
    { 6u, CG_BEDROOM_COMFORT, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Home Again", "",
      "He didn't stop running until the cottage",
      "door shut and the latch fell." },
    { 6u, CG_BEDROOM_COMFORT, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Home Again", "Grandma Mara",
      "Easy, Rowan. I'm right here.",
      "Mido's fine. You're safe." },
    { 6u, CG_BEDROOM_COMFORT, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Home Again", "Grandma Mara",
      "Nothing followed you out of those woods.",
      "Get some sleep. It was only a bad dream." },

    /* Scene 7: A Whisper at the Window */
    { 7u, CG_PIP_WINDOW, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_ELDER,
      "At the Window", "",
      "Hours later, when the house had gone still,",
      "something tapped softly on the glass." },
    { 7u, CG_PIP_WINDOW, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_PIP,
      "At the Window", "Pip",
      "Bad timing, kid. You met the shadow before",
      "you ever got to see what's worth saving." },
    { 7u, CG_PIP_WINDOW, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_PIP,
      "At the Window", "Pip",
      "Rest up. When you're ready to remember,",
      "come back to the oak. I'll be there." }
};

/* ============================================================================
 * CHAPTER 1 & 2 PAINTED CG SCRIPTS (Attic, Pip Dream, Hollow Oak, World Vista)
 * ============================================================================ */
const HearthCinemaBeat HEARTH_CG_ATTIC_SCRIPT[HEARTH_CG_ATTIC_COUNT] = {
    { 1u, CG_ATTIC_KEEPSAKE, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "The Attic Keepsake", "",
      "Under Grandma's shawl, Rowan's hand hit",
      "something cold and round." },
    { 1u, CG_ATTIC_KEEPSAKE, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "The Attic Keepsake", "",
      "Mido's old collar bell - and a pressed oak",
      "leaf tied to the ribbon, still oddly warm." },
    { 1u, CG_ATTIC_KEEPSAKE, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_HERO,
      "The Attic Keepsake", "Rowan",
      "I thought I lost this years ago...",
      "Why did Grandma hide it up here?" },
    { 1u, CG_ATTIC_KEEPSAKE, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "The Attic Keepsake", "",
      "Downstairs, the kettle began to whistle.",
      "Outside, evening was already coming on." }
};

const HearthCinemaBeat HEARTH_CG_DREAM_SCRIPT[HEARTH_CG_DREAM_COUNT] = {
    { 1u, CG_PIP_DREAM_RETURN, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_ELDER,
      "The Dream Returns", "",
      "With the bell beside his pillow, sleep came",
      "fast - and brought an old voice back with it." },
    { 1u, CG_PIP_DREAM_RETURN, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_PIP,
      "The Dream Returns", "Pip",
      "Took you long enough, Rowan. I wondered if",
      "you'd ever find that leaf I left in your coat." },
    { 1u, CG_PIP_DREAM_RETURN, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_PIP,
      "The Dream Returns", "Pip",
      "What chased you off wasn't your grandmother.",
      "It was a lie meant to keep you from the gate." },
    { 1u, CG_PIP_DREAM_RETURN, BGM_CINEMA_LULLABY, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_HERO,
      "The Dream Returns", "Rowan",
      "Pip... it wasn't a nightmare at all.",
      "The tree in Whispering Woods is still there." }
};

const HearthCinemaBeat HEARTH_CG_OAK_SCRIPT[HEARTH_CG_OAK_COUNT] = {
    { 1u, CG_HOLLOW_OAK_AWAKENS, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "The Hollow Oak", "",
      "The bell chimed once.",
      "The roots answered with a low hum." },
    { 1u, CG_HOLLOW_OAK_AWAKENS, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "The Hollow Oak", "",
      "Bark split apart without a sound, and",
      "daylight spilled across the cold ground." },
    { 1u, CG_HOLLOW_OAK_AWAKENS, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_HERO,
      "The Hollow Oak", "Rowan",
      "Just like before...",
      "Only this time I'm not turning back." },
    { 1u, CG_HOLLOW_OAK_AWAKENS, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "The Hollow Oak", "",
      "Before Rowan could move, Mido darted",
      "straight through the opening." },
    { 1u, CG_PORTAL_STEP, BGM_CINEMA_WONDER, CIN_CAM_ZOOM_IN, CIN_FX_PORTAL_STEP, SFX_TEXT_HERO,
      "The Hollow Oak", "Rowan",
      "Mido, wait!",
      "Rowan reached into the blazing light!" },
    { 2u, CG_PORTAL_VORTEX, BGM_VORTEX, CIN_CAM_ZOOM_IN, CIN_FX_PORTAL_VORTEX, SFX_TEXT_ELDER,
      "Between Worlds", "",
      "Golden light folded around him as the",
      "Hollow Oak carried him across the sky..." }
};

const HearthCinemaBeat HEARTH_CG_WORLD_ARRIVAL_SCRIPT[HEARTH_CG_WORLD_ARRIVAL_CNT] = {
    { 2u, CG_EVERTALE_WORLD_VISTA, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "Evertale", "",
      "The smell of pine vanished, replaced by",
      "warm clover and wind off open water." },
    { 2u, CG_EVERTALE_WORLD_VISTA, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "Evertale", "",
      "Whatever Rowan had expected on the other",
      "side of the oak, it wasn't a whole world." },
    { 2u, CG_EVERTALE_WORLD_VISTA, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_HERO,
      "Evertale", "Rowan",
      "Mido? Mido, where'd you go?",
      "...There. Down the road toward that town." },
    { 2u, CG_EVERTALE_WORLD_VISTA, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_EVERTALE_LANTERNS, SFX_TEXT_ELDER,
      "Evertale", "",
      "Somewhere ahead, Pip was waiting - and a",
      "road that started long before tonight." }
};

/* Alderbrook Expansion Painted Story Cutscenes (4 Full-Screen CG Vignettes) */
const HearthCinemaBeat HEARTH_CG_STATION_SCRIPT[HEARTH_CG_STATION_COUNT] = {
    { 1u, CG_ALDER_GRAND_STATION, BGM_ALDERBROOK, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Alderbrook Grand Terminal", "",
      "Every rail line over the ridge meets",
      "beneath this roof." },
    { 1u, CG_ALDER_GRAND_STATION, BGM_ALDERBROOK, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Alderbrook Grand Terminal", "Sterling",
      "Still coming in just to hear the trains,",
      "Rowan? Most folks take the noise for granted." },
    { 1u, CG_ALDER_GRAND_STATION, BGM_ALDERBROOK, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_HERO,
      "Alderbrook Grand Terminal", "Rowan",
      "Grandma says Dad helped survey the east",
      "tunnel. Feels strange standing under it." },
    { 1u, CG_ALDER_GRAND_STATION, BGM_ALDERBROOK, CIN_CAM_PAN_RIGHT, CIN_FX_STEAM_DUSK, SFX_TEXT_ELDER,
      "Alderbrook Grand Terminal", "Sterling",
      "He did. He and Elena boarded the last",
      "autumn train right here. Never forgot it." }
};

const HearthCinemaBeat HEARTH_CG_GRAVEYARD_SCRIPT[HEARTH_CG_GRAVEYARD_COUNT] = {
    { 1u, CG_ALDER_GRAVEYARD, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Memorial Hill", "",
      "The town keeps its quietest ground",
      "above the tracks, out of the wind." },
    { 1u, CG_ALDER_GRAVEYARD, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Memorial Hill", "",
      "There are no bodies under Elena and",
      "Thomas's stone. Just names, and fresh flowers." },
    { 1u, CG_ALDER_GRAVEYARD, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_HERO,
      "Memorial Hill", "Rowan",
      "Hey, Mom. Hey, Dad.",
      "Grandma's doing alright. Mostly." },
    { 1u, CG_ALDER_GRAVEYARD, BGM_CINEMA_LULLABY, CIN_CAM_ZOOM_IN, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Memorial Hill", "",
      "Far below, the evening whistle carried up",
      "the slope and faded into the trees." }
};

const HearthCinemaBeat HEARTH_CG_SILVERFALL_SCRIPT[HEARTH_CG_SILVERFALL_COUNT] = {
    { 1u, CG_SILVERFALL_WOODS, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Silverfall Deepwood", "",
      "Past the east fork, the trails thin out",
      "and the roar of water takes over." },
    { 1u, CG_SILVERFALL_WOODS, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_FOREST_POLLEN, SFX_TEXT_HERO,
      "Silverfall Deepwood", "Rowan",
      "Loud enough to drown out the whole town.",
      "No wonder Jasper spends his mornings here." },
    { 1u, CG_SILVERFALL_WOODS, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Silverfall Deepwood", "",
      "Grandma always told Rowan not to cross",
      "the upper footbridges alone." },
    { 1u, CG_SILVERFALL_WOODS, BGM_HEARTLAND, CIN_CAM_PAN_RIGHT, CIN_FX_FOREST_POLLEN, SFX_TEXT_ELDER,
      "Silverfall Deepwood", "",
      "Downstream, where the current slows,",
      "the trees give way to low, cold mist." }
};

const HearthCinemaBeat HEARTH_CG_SWAMP_WITCH_SCRIPT[HEARTH_CG_SWAMP_WITCH_COUNT] = {
    { 1u, CG_WITCH_SWAMP_HUT, BGM_SEWERS, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_ELDER,
      "Briarmire Swamp", "",
      "Few people from Alderbrook come past the",
      "falls. The marsh keeps its own company." },
    { 1u, CG_WITCH_SWAMP_HUT, BGM_SEWERS, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_HERO,
      "Briarmire Swamp", "Rowan",
      "Someone actually lives out here...?",
      "There's a light in the window." },
    { 1u, CG_WITCH_SWAMP_HUT, BGM_SEWERS, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_ELDER,
      "Briarmire Swamp", "",
      "The planks groan underfoot, and smoke",
      "smelling of sage curls from the chimney." },
    { 1u, CG_WITCH_SWAMP_HUT, BGM_SEWERS, CIN_CAM_PAN_LEFT, CIN_FX_MOON_FIREFLIES, SFX_TEXT_ELDER,
      "Briarmire Swamp", "Morwen",
      "Either knock or turn around, boy.",
      "You're letting the damp in." }
};

/* ============================================================================
 * BYTECODE CUTSCENE ROM TABLES (Alderbrook & Evertale Storyline)
 * ============================================================================ */

/* Childhood Evertale Flashback Climax */
const HearthCutsceneOp CUTSCENE_SHADOW_GRANDMA[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_SPARK, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Young Rowan",
      "Mido, wait... why did it just get so cold?" },
    { OP_SFX, SFX_BATTLE_SWOOP, 0, 0, NULL, NULL },
    { OP_SHAKE, 3, 18, 0, NULL, NULL },
    { OP_SET_PAL, ZPAL_SHADOW, BGM_SHADOW, 0, NULL, NULL },
    { OP_SHOW_ACTOR, 1, 22, 13, NULL, NULL }, /* Reveal Shadow Grandmother */
    { OP_PAN_CAM, 22, 13, 30, NULL, NULL },
    { OP_WAIT, 18, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC1, SPR_EMOTE_BANG, 30, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Shadow Matron",
      "Come here, Rowan. Why run from your own grandmother?" },
    { OP_SHAKE, 4, 16, 0, NULL, NULL },
    { OP_CAM_FOLLOW, 20, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_BANG, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Young Rowan",
      "You're not her! Stay away from me!" },
    { OP_SFX, SFX_VORTEX, 0, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Memory",
      "Rowan scrambled back through the oak and ran all the way home." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Psst - at the window. That wasn't her, kid. When you're ready, come back to the tree." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Years Later",
      "It was easier to call it a nightmare. Rowan stopped talking about the oak, and the years closed over it." },
    { OP_SET_FLAG, FLAG_FLASHBACK_DONE, 0, 0, NULL, NULL },
    { OP_WARP_ZONE, ZONE_ALDERBROOK, 9, 13, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* Reunion in Windmill Hamlet: Pip grants Rowan the Hearthwood Wand */
const HearthCutsceneOp CUTSCENE_PIP_REUNION[] = {
    { OP_FACE_ACTOR, ACTOR_HERO, DIR_RIGHT, 0, NULL, NULL },
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_PIP, SPR_EMOTE_SPARK, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Well, look at you. Half a head taller, and you finally came back through the oak." },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_QUESTION, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Pip? You weren't a dream at all... Have you seen Mido? He ran straight past me." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Your fox? Headed down the road like he owned the place. Ask around town - he won't have gone far." },
    { OP_SFX, SFX_HEART_GIVE, 0, 0, NULL, NULL },
    { OP_SHAKE, 2, 12, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_HEART, 36, NULL, NULL },
    { OP_SET_FLAG, FLAG_WAND_RECEIVED, 0, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Here - take this wand before you wander off. Bramblekit and Lumina will answer if trouble finds you." },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* Whiskerburgh Mayor Brie grants the Lantern Charm & Sewer Grate Key */
const HearthCutsceneOp CUTSCENE_MAYOR_SEWER_KEY[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_SPARK, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Mayor Brie",
      "You're the boy from beyond the oak, aren't you? Word travels fast from Sunhill." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Mayor Brie",
      "Since that cold mist rolled through, something's been stirring under our drains. Take the grate key and a lantern charm." },
    { OP_SFX, SFX_CHEST_OPEN, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_SEWER_KEY, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_HEART, 32, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Mayor Brie",
      "Stock up with Barnaby if you need supplies. The northern grate is yours whenever you're ready." },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* Boarhold Citadel: Mending Captain Tusk's Hollow Heart */
const HearthCutsceneOp CUTSCENE_MEND_CAPTAIN[] = {
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Hold on, Captain. Let the pendant do its work." },
    { OP_SFX, SFX_HEART_GIVE, 0, 0, NULL, NULL },
    { OP_HEART_ORB, ACTOR_HERO, ACTOR_NPC1, 40, NULL, NULL },
    { OP_SHAKE, 3, 12, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CAPTAIN_MENDED, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC1, SPR_EMOTE_HEART, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Captain Tusk",
      "Hmph... that's better. My head feels clear again. A pale woman in a shawl bewitched Lord Ironfang in the east hall. Watch his wards." },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* Finale after defeating Arc Boss Lord Ironfang */
const HearthCutsceneOp CUTSCENE_IRONFANG_VICTORY[] = {
    { OP_SFX, SFX_VICTORY_FANFARE, 0, 0, NULL, NULL },
    { OP_SHAKE, 3, 14, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_PIP, SPR_EMOTE_HEART, 40, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Lord Ironfang",
      "Ugh... the fog's gone. That woman in the shawl - she wears whatever face will break you, then takes what's left." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "So it really wasn't Grandma in the glade. She used her face against me... Wait - Mido's bell!" },
    { OP_SFX, SFX_COIN, 0, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Ironfang will mend now. Whatever she's after, her trail doesn't end at Boarhold - and neither does ours." },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_INTRO_DEMO[] = {
    { OP_PAN_CAM,    7,  8, 42, NULL, NULL },
    { OP_WAIT,      16,  0,  0, NULL, NULL },
    { OP_SFX,  SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_PIP, SPR_EMOTE_SPARK, 32, NULL, NULL },
    { OP_CAM_FOLLOW, 28, 0,  0, NULL, NULL },
    { OP_FACE_ACTOR, ACTOR_HERO, DIR_LEFT, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Quiet little hamlet, isn't it? Guard Bram looks rattled by the east bridge - might be worth checking on him before we head to Whiskerburgh." },
    { OP_CAM_FOLLOW, 26, 0,  0, NULL, NULL },
    { OP_FACE_ACTOR, ACTOR_HERO, DIR_DOWN, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_ELDER_SEEN, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_ELDER_TALK[] = {
    { OP_FACE_ACTOR, ACTOR_ELDER, DIR_DOWN, 0, NULL, NULL },
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_ELDER, SPR_EMOTE_SPARK, 24, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Elder Wren",
      "Good to see you back, Rowan. The road east to Whiskerburgh has been uneasy since the mist passed through." },
    { OP_PAN_CAM,   37, 13, 42, NULL, NULL },
    { OP_WAIT,      18,  0,  0, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Elder Wren",
      "If something blocks your way, don't fight it alone. Swap between your familiars to break its wards, and time your strikes." },
    { OP_CAM_FOLLOW, 32, 0,  0, NULL, NULL },
    { OP_SET_FLAG, FLAG_ELDER_SEEN, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_TAKE_COURAGE[] = {
    { OP_FACE_ACTOR, ACTOR_HERO, DIR_UP, 0, NULL, NULL },
    { OP_FACE_ACTOR, ACTOR_CLARA, DIR_DOWN, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Clara",
      "I've got plenty of nerve to spare today. Go on - take a piece of it for whoever's lost theirs." },
    { OP_SFX, SFX_HEART_TAKE, 0, 0, NULL, NULL },
    { OP_HEART_ORB, ACTOR_CLARA, ACTOR_HERO, 40, NULL, NULL },
    { OP_SHAKE, 2, 10, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_HEART, 30, NULL, NULL },
    { OP_SET_FLAG, FLAG_HAS_COURAGE, 0, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Got it. Now let's bring that spark to someone who needs it." },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_GIVE_COURAGE[] = {
    { OP_FACE_ACTOR, ACTOR_GUARD, DIR_LEFT, 0, NULL, NULL },
    { OP_FACE_ACTOR, ACTOR_HERO, DIR_RIGHT, 0, NULL, NULL },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Steady, Bram. Here - take this." },
    { OP_SFX, SFX_HEART_GIVE, 0, 0, NULL, NULL },
    { OP_HEART_ORB, ACTOR_HERO, ACTOR_GUARD, 44, NULL, NULL },
    { OP_SHAKE, 3, 14, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_GUARD_MENDED, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_GUARD, SPR_EMOTE_HEART, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Guard Bram",
      "Whew... I don't know what came over me. Feel like myself again. Here, take 25 Guilders and a Sun Tonic for your trouble." },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* ============================================================================
 * CHAPTER 1 ALDERBROOK BYTECODE CUTSCENES (Morning -> Afternoon -> Dusk)
 * ============================================================================ */
const HearthCutsceneOp CUTSCENE_CH1_MORNING_MARA[] = {
    { OP_FACE_ACTOR, ACTOR_NPC0, DIR_DOWN, 0, NULL, NULL },
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_HEART, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Grandma Mara",
      "Morning, Rowan. Look at those sleeves - I only let them out last winter and they're short again. The 7:00 train just pulled in, so you slept straight through the whistle." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Morning, Grandma. I heard it right before I woke up... gave me the strangest feeling, like I forgot something important." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Grandma Mara",
      "A walk in the cold will clear your head. Mind running two errands for me?" },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Grandma Mara",
      "Pick up our honey-rye from Maple in the square, and run this thermos of ginger tea up to Barnaby by the tracks." },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH1_MARA_GREETED, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH1_MAPLE_LOAF[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC1, SPR_EMOTE_SPARK, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Baker Maple",
      "There's Mara's errand boy. One honey-rye, still warm - and a scrap of crust for Mido." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Thanks, Maple. Busy morning?" },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Baker Maple",
      "Train folk bought out half the rolls before seven. Drop by anytime if you need provisions, or if you pull a trout out of the creek." },
    { OP_SFX, SFX_COIN, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH1_MAPLE_LOAF, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH1_BARNABY_THERMOS[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_HEART, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Barnaby",
      "Mara's ginger tea. Tell her she just saved my fingers from freezing to the brake lever." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Barnaby",
      "By the way, Jasper swore he saw fireflies up in Whispering Woods last night. Bit late in the year for bugs, isn't it?" },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Fireflies... in October? Huh." },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH1_BARNABY_THERMOS, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH1_DUSK_TEA[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_QUESTION, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Grandma Mara",
      "Oh... you found Mido's old bell. And that leaf. I put them away years ago, Rowan. I couldn't quite throw them out." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Where did the leaf come from, Grandma? When I touched it, I remembered windmills. We don't have windmills here." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Grandma Mara",
      "You wandered deep into Whispering Woods when you were five and came home terrified. You've grown up well since then - no sense stirring old ghosts." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Grandma Mara",
      "It's getting late, dear. Go get some rest. Keep the bell by your bed if you want." },
    { OP_SFX, SFX_HEAL, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH1_DUSK_TEA, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* ============================================================================
 * CHAPTER 2: SUNHILL MARKET & BRAMBLEWOOD STORY CUTSCENES
 * ============================================================================ */
const HearthCutsceneOp CUTSCENE_CH2_SUNHILL_TESSA[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_HEART, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Tessa the Baker",
      "Let me guess - you're missing a fox in a red scarf?" },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "You saw Mido? Where did he go?" },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Tessa the Baker",
      "Swiped half a scone right off my rack, then trotted up the stairs toward Corin's stall." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Tessa the Baker",
      "Try the upper terrace by the fountain. Corin notices everyone who comes through Sunhill." },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH2_TESSA_CLUE, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH2_SUNHILL_CORIN[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC1, SPR_EMOTE_QUESTION, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Archivist Corin",
      "Your fox is just west of here, waiting by the fountain. Smart little thing." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Archivist Corin",
      "Hold on a moment... may I see that brass bell in your pocket? That leaf-work on the rim... I know that mark." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "It's just Mido's bell from back home. Why?" },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Archivist Corin",
      "Years back, a mapmaker and his wife passed through Sunhill carrying a charm cast from that same brass." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Archivist Corin",
      "They spoke of a mountain town beyond the mist, then headed out on the long roads. Never heard where they ended up. Sorry - go get your fox." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "(Everyone back home said Mom and Dad were lost on the ridge... Could they have come here?)" },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH2_CORIN_HINTS, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH2_SUNHILL_REUNION[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC2, SPR_EMOTE_HEART, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Mido",
      "Mido springs into Rowan's arms, his bell rattling against Rowan's coat." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Don't bolt on me like that, Mido. I had no idea where we even were... Wait. Pip?" },
    { OP_SFX, SFX_HEART_GIVE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_SPARK, 32, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Found you. Made it all the way to Sunhill in one piece, too." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Pip, listen - the archivist here thinks my parents passed through this town years ago. And Grandma's been grieving them ever since." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Then we follow their trail. And if we find the Hearthglass Pendant along the way, it can mend more than just old grief." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "You'll need backup once we leave the main roads, though. Head east to Bramblewood Crossing - time you bonded your first familiar." },
    { OP_SET_FLAG, FLAG_CH2_MIDO_REUNION, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH2_BOND_FAMILIAR[] = {
    { OP_SFX, SFX_HEART_GIVE, 0, 0, NULL, NULL },
    { OP_SHAKE, 2, 12, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_SPARK, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "There they are. Bramblekit and Lumina answered you - not many bond two on their first try." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "That's a strange feeling... like they've been waiting for me." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Now you can handle the wilds. Next stop is Timber Pier to the south - Shipwright Orin's the one to ask if we want to cross the strait." },
    { OP_SET_FLAG, FLAG_CH2_FIRST_FAMILIAR, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

/* ============================================================================
 * CHAPTER 2 EXPANSION: CEDAR RAFT, SUNCREST PARADISE & SANDS OF BABANA
 * ============================================================================ */
const HearthCutsceneOp CUTSCENE_CH2_ORIN_START[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_SPARK, 28, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Shipwright Orin",
      "Looking for passage south? Not many boats make the run past the shoals anymore." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "We're tracking two travelers who came through Sunhill years ago. We need a way across the bay." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Shipwright Orin",
      "A cedar raft will carry you through the shallows easy enough. Problem is, I'm short on seasoned timber." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Shipwright Orin",
      "Last night's tide left three cedar planks along the beach here. Bring them back and I'll lash a raft together for you." },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH2_ORIN_QUEST, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH2_ORIN_RAFT_BUILT[] = {
    { OP_SFX, SFX_CHEST_OPEN, 0, 0, NULL, NULL },
    { OP_SHAKE, 2, 12, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_HERO, SPR_EMOTE_HEART, 36, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Shipwright Orin",
      "Good dry cedar. Tie the crossbeams off... and she's yours." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "Just push off from any shallow shore once we're back on the road. She'll handle the straits fine." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Shipwright Orin",
      "Keep out of the deep swells, though. Stick to the shallows - they'll take you southwest to Coral Cove, or southeast toward Babana." },
    { OP_SET_FLAG, FLAG_CH2_RAFT_BUILT, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH2_CORAL_BARNACLE[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_SPARK, 30, NULL, NULL },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Capt. Barnacle",
      "Came across on one of Orin's rafts, did you? Takes nerve. Welcome to Coral Cove." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Thanks. Do you know anyone with a ship that can cross the open ocean? The raft can't take the deep water." },
    { OP_SAY, SFX_TEXT_ELDER, 0, 0, "Capt. Barnacle",
      "My old ship could, once I replace her torn sail. If you're hunting sea charts, take the east channel to Babana Oasis - the caravan folk trade in older maps than mine." },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH2_CORAL_MET, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};

const HearthCutsceneOp CUTSCENE_CH2_BABANA_CLUE[] = {
    { OP_SFX, SFX_EMOTE, 0, 0, NULL, NULL },
    { OP_EMOTE, ACTOR_NPC0, SPR_EMOTE_HEART, 30, NULL, NULL },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Merchant Zari",
      "Out of the sun, traveler. Stay by the spring a minute - the dunes take more out of you than you think." },
    { OP_SAY, SFX_TEXT_HERO, 0, 0, "Rowan",
      "Did two outsiders ever trade here? A mapmaker and his wife, carrying brass work from the mountains?" },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Merchant Zari",
      "Now that you mention it... yes. Years ago. He traded a brass compass for water and supplies, and spent two nights copying old routes to the northern ice and the eastern spires." },
    { OP_SAY, SFX_TEXT_PIP, 0, 0, "Pip",
      "They didn't stop at the coast, Rowan. Wherever they went, we'll need a real vessel to follow them." },
    { OP_SFX, SFX_CONFIRM, 0, 0, NULL, NULL },
    { OP_SET_FLAG, FLAG_CH2_BABANA_CLUE, 0, 0, NULL, NULL },
    { OP_END, 0, 0, 0, NULL, NULL }
};
