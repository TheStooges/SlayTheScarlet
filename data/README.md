# Data files

The `.csv` files here are plain CSV, so GitHub shows each as a table you can search: the first line
is the header row, every row has the same number of fields, and a field holding a comma or a quote is
wrapped in quotes (a quote inside one is doubled). Keep them that way: GitHub shows the raw text
instead of a table if a file has a comment line or a row with too many or too few fields. Notes on a
file go in this README, not in the file.

The mod reads `cards.csv`, `rarity.csv` and `card_sounds.csv` with its own small parser (in `core/`),
and they are built into the DLL, so rebuild after editing them. The parser skips the header row and
blank lines, and splits on commas: only the last field of a row may hold a comma or a quote (the name
in `rarity.csv`, which the mod does not read).

## cards.csv

Card table for Hisoutensoku v1.10a, taken once from the game's `data/csv/*/spellcard.csv` files.
Names and descriptions are not kept here: the mod reads them from the game, in whatever language it
was launched with.

| Column | Meaning |
| --- | --- |
| `owner` | `system`, or the character |
| `id` | The card's ID in the game |
| `type` | `system`, `skill` or `spell` |
| `cost_or_slot` | Spell and system cards: the card cost. Skill cards: the input, `0`=236 `1`=214 `2`=623 `3`=421 `4`=22. All versions of one skill share a value. |

## rarity.csv

Card rarity for offers, one row per card, built into the mod (see `docs/design.md`). These tiers are
a draft for the community to balance. Every card needs exactly one row.

| Column | Meaning |
| --- | --- |
| `owner`, `id` | As in `cards.csv` |
| `rarity` | `common`, `uncommon`, `rare` or `starter` |
| `name` | Only for people editing this file: English, from th123e. The mod always takes names from the game. |

`starter` marks Spiritual Strike Talisman, Divine Raiment of the Dragon Fish, and each character's
starter skill and spell. In offers, the two system cards count as uncommon and the skills and spells
as common.

How the draft was made: it started from card usage across about 10.6 million games
(`card_scores.csv`, not in this repository), with each skill ranked against the character's other
skills and each spell against their other spells, and a system card given one rarity for every
character. The tiers were then adjusted by hand.

## card_sounds.csv

Which sounds each card makes in a match, for the offer screens and the gallery. Collected by playing
each card in the game with a sound probe, then tuned by ear (the probe and its scripts are in
`debug/sound_probe/`). Only numbers are kept: the mod loads the sounds themselves from the game.

| Column | Meaning |
| --- | --- |
| `owner`, `id` | As in `cards.csv` |
| `sounds` | Each play, in order, as `folder/number@frame`, separated by spaces |

The folder is the character's (`data/se/<folder>/NNN.wav`) or `common` (`data/se/NNN.wav`); the frame
is how far after the card's move started it plays. A sound played several times is listed each time.
A card whose sounds vary lists each outcome in full, separated by `>`: the gallery plays each in turn,
and the offer screens play the first.

`common/54` is the card-use sound of skills and system cards, and `common/23` the spell card
declaration: the defaults for a card with no row.

## settings.ini

Every setting and its default; see `docs/design.md`.
