# Slay the Scarlet

A deck-building run mod for Touhou 12.3 Hisoutensoku, inspired by Slay the Spire and by the OCE
Hisoutensoku community's "Slay the Scarlet" wauvent.

You draft a deck for one character, one card at a time. After each match you are offered new cards
to swap in, so the deck changes as the run goes on.

**This is a beta.** Expect rough edges, and please tell us what you find: problems (see
[Reporting problems](#reporting-problems)), and above all how the card rarities feel. They are a
first draft, and the community will balance them. Runs may be reset between beta versions: when an
update changes the rules, your runs need starting over.

## Mod Tutorial

See [docs/tutorial.md](https://github.com/TheStooges/SlayTheScarlet/blob/master/docs/tutorial.md)

## Requirements

- Hisoutensoku **v1.10a**, either the original (`th123`) or the English translation (`th123e`).
- Windows 8 or newer.
- **SWRSToys**, the mod loader included in the usual community bundles.
- A fully unlocked save (`score123.dat`), as the community normally uses. Other saves have not
  been tested.
- **EasyDecks and InfiniteDecks must be disabled.** Slay the Scarlet does not work alongside them,
  so they are refused while either one is loaded.

[Giuroll](https://github.com/Hagb/giuroll-hagb) is supported for online play.

## Install

1. Download the zip of the latest release from the
   [Releases page](https://github.com/TheStooges/SlayTheScarlet/releases).
2. Unzip it, and copy the `SlayTheScarlet` folder into the game's `modules` folder.
3. Add this line to `SWRSToys.ini`, in the game's folder:

   ```
   SlayTheScarlet=modules/SlayTheScarlet/SlayTheScarlet.dll
   ```

4. In the same file, put a `;` at the start of the `EasyDecks` and `InfiniteDecks` lines if they
   are enabled.
5. Start the game. The main menu should show `Use Card (...) or F7: Slay the Scarlet` in the bottom
   right corner, with your own Use Card key or pad button in the brackets.

The mod's menus follow the game's language: Japanese on the Japanese game (`th123`), and English
under the English translation (`th123e`).

**To uninstall**, remove the line and delete the folder. The mod never changes your profiles or
`score123.dat`, so your real decks are untouched.

**To update**, delete the `SlayTheScarlet` folder and unzip the new one in its place. This also
deletes your rules (`settings.ini`) and your decks and progress (the `runs` folder), so copy those
back afterwards to keep them. During the beta, an update may still need your runs started over.
Online, both players should use the same version: character select warns you when they differ.

## How to play

Each screen lists its buttons at the bottom, using your own key config.

1. **Press Use Card or F7 on the main menu** and choose a character, or Random at the bottom. Use Card
   is the game's own button, so it works on a controller or a keyboard without F7. Each character has
   one run.
2. **Draft your deck.** Each pick is a choice of 3 cards, and the deck is full after 20 picks. A
   finished draft goes into use straight away.
3. **Play a VS match** as that character on Deck 1 (![green Deck 1 symbol](docs/images/deck1.svg)),
   offline or online. Your real Deck 1 is safe: the mod's deck only replaces it in memory, while
   in use.
4. **Take an offer after the match.** Choose 1 of 3 offers. An offer can give more than one copy
   of its card, and you then choose that many cards in your deck for it to replace. A card cannot
   replace another copy of itself.
5. **Back to character select.** Your next match uses the changed deck.

Decks are always 20 cards, with at most 4 copies of a card.

Every card is common, uncommon, or rare, and the cards of one pick or offer are all of the same
rarity, shown by the colour of the offer's outline.

A match on another character or deck slot is a normal match: your deck is unchanged.

### Runs

Each profile has its own runs, and only one of them can be in use at a time. On the F7 menu, the button
shown at the bottom starts or stops using the selected character's deck. The deck screen does the
same, and lets you look through your deck or start over. The F7 menu can also delete a
character's progress. Starting over and deleting both need two presses. The deck screen after a match
only shows the deck: starting over and starting or stopping the deck are only on the F7 menu, so a
run's deck stays the same between the games of a set, apart from its offers.

Under the offers are four buttons, each usable once per run (the settings can turn them off): Skip
leaves your deck as it is, Reroll swaps the offers for other cards, Pin sets one aside to take after
a later match, and Ban replaces one and keeps it from being offered again. They are not there when
the offered card is picked at random.

An offer is saved, so closing the game brings back the same cards, not new ones. If the connection
drops during an offer, the game goes back to the title with the offer still on screen, and the
game's network menu appears once you have taken or skipped it.

By default a run ends after 2 sets lost, as in a double-elimination tournament. It can instead be endless,
or end after a number of matches or sets (up to 20), counting all of them, only those you won, or only
those you lost. Matches count, not rounds. When a run reaches its end,
the mod asks "Is this the end of the run?" Yes ends it and shows its score, and the last match gives no
offer. No keeps the run going with no end, starting with that match's offer; only that run changes, not
your settings.

A set is every match against one opponent until you disconnect. Whoever won more matches won the set; a
tie counts only when all sets count. If the connection drops during a match, the set goes on when you next
play the same opponent; but quitting a match (closing the game, or Esc) ends the set. Your opponent
quitting is only seen if they have the mod too; without it, it looks like a dropped connection. The
question after the last set comes on the main menu. If the last set was cut off and you then play someone
else, that match asks instead.

You can also end any run that has played a match yourself, to see its score: Strong Shot twice on the
character in the F7 menu, or on the deck screen. A run with no match yet is deleted or started over
instead.

When a run ends it shows its score, with your wins and losses and what each match's offer changed.
Choosing a match shows the deck as it was after it: cards it brought in are outlined in green, and the ones it took
out are shown beside them in red. The deck slot goes back to your own deck, and the score can still
be viewed from the F7 menu until you start that character over.

### Player 2

In VS Player, player 2 can play a run too, on their own profile. The Player 1 / Player 2 switch at
the top of the F7 menu chooses whose characters it shows. After a match, each player who used the
mod's deck gets their own offer, player 1 first. Online, only player 1's runs are used.

### Gallery

The Gallery, at the bottom right of the F7 menu, shows every card in the game by type and character.
A card turns face up once it has been offered to you, taken or not. Its outline shows its rarity:
grey for common, cyan for uncommon, gold for rare, and dark grey for the cards starting decks are
made of.
The gallery can be unlocked, if you prefer to have all cards available to you from the start.
Cards you have not been offered yet then show without an outline, so you can still tell them apart.

The Use Card button plays the sounds the card under the cursor makes in a match. This works on the
offers, on the deck screen, and in the Gallery.

### Online

Only you need the mod. Your opponent sees a normal deck, and after a match sees the usual black
screen while you choose. Nothing about the online protocol changes.

If your opponent has the mod too:

- Each of you plays your own run and takes your own offers. Your offers after a match are of the
  same rarity, so if one of you is offered rare cards, so is the other. They also bring the same
  number of copies in all, spread differently: 4, 1, and 1 copies for you could be 2, 2, and 2 for
  your opponent.
- With "Share deck changes with your opponent" on for both of you (on by default), you both see
  the cards each deck gained and lost after the match. Whoever finishes first waits, with "Girls are
  now praying...", until the other is done.
- If their version of the mod differs from yours, character select says so at the bottom left. With
  "Warn about different rules" on (off by default), it also says when their rules or set seed differ.
  It does not stop you playing, and shows nothing when they match.

A spectator with the mod sees each player's deck changes while the next match loads, on the same
Deck changes screen the players see: it opens by itself as soon as either player takes their reward,
fills in as the other does, and gives way to the match when it starts, with no button to press. A
player with no change says why when it is known: "Not playing a run deck." or "Not using the mod."
If a player's change never arrives (for example, that player has no mod), it shows instead at the
start of the match, as small cards under that player's side of the screen. Turn this off with "Show deck
changes when spectating".

The mod only sends its own messages to machines that answer that they have it too, so players and
spectators without it are not affected.

## Settings

Open the mod's menu (Use Card or F7) and choose **Settings**, under the characters. The settings are in five menus:

- **Draft:** a starting deck, and which card types are offered.
- **Rewards:** whether there are offers at all, when you get one (after every match, only if you
  win, or only if you lose), whether you choose the card that comes in or it is picked at random,
  what leaves the deck (cards you choose, a type you choose, or random cards), whether you can skip,
  reroll, pin, and ban, a time limit, and which card types are offered.
- **Runs:** a set seed, when a run ends (never, or after a number of matches or sets; by default after 2
  sets lost),
  which deck slot is used, and whether a deck continues after a rule change.
- **Netplay:** sharing deck changes with your opponent, showing them when spectating, and warning
  when your opponent's rules or set seed differ from yours.
- **Display:** the effects and sounds of uncommon and rare offers (their outlines stay either way),
  the roulette animation for random picks, and whether the deck so far is shown while drafting.

In a menu, up and down choose a setting, left and right change it, and the lines below explain it.
Changes are kept across menus until you save. Saving writes only what changed to `settings.ini`, so
the file keeps its comments and can be shared as a set of rules. The file holds the same settings
as the screen, and explains each one.

The defaults are provisional, until the community has played with them.

**Starting deck** (off by default): each draft starts from 8 set cards for the character: 2
copies each of Spiritual Strike Talisman, Divine Raiment of the Dragon Fish, a default skill, and a
spell card. 12 picks fill the rest.

**Time limit** (off by default): 30 seconds to take an offer. When it runs out, any choices you
made are kept and the rest are made at random. The time spent is saved, so closing the game does not give you more.

**Set seed**, for events: a word such as `OCE2026`, typed with the keyboard (Enter to keep it, Esc
to cancel; capitals count). Everyone on the same character then gets the same draft, and starting
over gives the same draft back. The score screen shows the seed, the rules fingerprint, and how many
times that character's run was started over, for a screenshot.
Every run has a seed, random ones too (such as `K7Q2-MX9P`), shown on the deck screen under the
card count. Set it as the seed to play the same draft again, with the same character and rules.

**Rule changes:** a run made under other rules can go back to its own rules, which puts them back
in `settings.ini`. It first lists each setting that would change, and any other characters that
would then need the same. Otherwise, it can only start over, unless "Continue after rule changes" is
on and the deck is still legal.

## Reporting problems

Send `sts.log` from the `SlayTheScarlet` folder, along with what you were doing, through the
[Issues page](https://github.com/TheStooges/SlayTheScarlet/issues) or to the OCE Hisoutensoku
community. It is rewritten each time the game starts, so copy it before restarting. It contains no IP
addresses or player names.

## Building from source

See [docs/building.md](https://github.com/TheStooges/SlayTheScarlet/blob/master/docs/building.md).

## Licence

Slay the Scarlet is released under the MIT licence: see `LICENSE`, or `LICENSE.txt` in a release.

## Credits

See [docs/credits.md](https://github.com/TheStooges/SlayTheScarlet/blob/master/docs/credits.md).

#

wau [?!]
