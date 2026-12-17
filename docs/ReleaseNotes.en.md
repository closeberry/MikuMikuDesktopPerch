# Release notes

[日本語](ReleaseNotes.md)

## 1.8.1

### New

- **Speak with Irodori-TTS**: choose "Irodori-TTS" in the box below the voice under Talking and voice in the settings, and replies are spoken with [Irodori-TTS-Server](https://github.com/Aratako/Irodori-TTS-Server) (a version for the v5 models) running on this computer (at `http://127.0.0.1:8088`)
  - "Get list" offers the reference voices in the server's `voices` folder
  - `none` makes the voice described in "Voice in words". A sample of each described voice is made once and every phrase follows it, so the voice stays the same. With a reference voice the same box describes how it speaks
  - Each character has its own voice and description; the voices chosen for VOICEVOX and AivisSpeech are kept
  - The lip-sync follows the sound
  - It takes about 10 GB of GPU memory as it comes; with half precision and fewer steps in the server's `.env` it runs faster in about 3.5 GB (see the README)

## 1.8.0

### New

- **Visiting (within the home)**: your character and the one on another computer in the same home (the same network) visit each other: both desktops show both characters. Use "Visiting" in the right-click menu (when "Visiting (within the home)" under Motion and display is on; on by default)
  - Choose "Have someone over" on one computer, and "Go visiting (choose in the home)..." on the other to pick it from a list of those waiting
  - The other character stands on your floor; the distance between the two and their heights are the same on both screens
  - What you type with "Say..." appears in your character's bubble on the other screen; there are gestures too (wave, nod, clap, peace, surprised, thumbs up)
  - **Playing together**: "Invite to a game" offers Reversi, gomoku, shogi, chess, poker, gin rummy, Page One, Old Maid, hanafuda (koi-koi), Three Forts and two-player mahjong
  - Only the finished picture of the character, numbers such as where she stands, and what you type are sent: never the model's files or your desktop. It connects only to addresses within the home
  - Both computers need 1.8.0. On the waiting side, allow MikuMikuDesktopPerch.exe to receive on TCP and UDP port 50505 in the firewall

## 1.7.10

### New

- **Do not hide for full-screen apps**: a new setting under Motion and display. When on, she stays shown while a full-screen app runs (off by default)

### Fixed

- The window of the NVIDIA overlay could be taken for a full-screen app, hiding the character. Windows that only lie over the screen are no longer counted

## 1.7.9

### Fixed

- Addressed the character hiding with no full-screen app, for example when closing a window with "×" left the desktop in front. She now hides only when a window really covers the whole screen

## 1.7.8

### Fixed

- "Never doze off" was not kept: the check was gone when the settings were opened again

## 1.7.7

### New

- **Calendar reminders again**: the notice before a calendar event now has two buttons, "Got it" and "Again in 5 min". The second tells you again in 5 minutes (until the event has been going for 30 minutes)
- **Never doze off**: turn on "Never doze off" under Motion and display in the settings, and she no longer dozes when you are away

## 1.7.6

### New

- **Repeating reminders**: besides every day, a reminder can now repeat on weekdays (Monday to Friday), on weekends (Saturday and Sunday), or on the days of the week you name. Ask like "remind me on weekdays at 7am to get up", "remind me every monday and thursday at 8am to take out the trash", or write "weekdays at 7am get up" in the list window

## 1.7.5

### New

- **Bowling**: "Mini games" → "Go bowling" in the right-click menu lets you bowl against the character (ten frames, taking turns frame by frame; 3D view only). You see the lane from behind the approach
  - Move the mouse sideways to choose where you stand; hold the left button, draw the mouse back, push it forward and let go to throw (how fast you push is the ball's speed, its sideways way the ball's direction). The wheel sets the spin (a hook either way)
  - On her turn she takes her ball from the ball return, carries it to the approach and bowls with a four-step approach
  - The pins fall by physics. She speaks of strikes, spares, turkeys and more
  - Keys 1-3 choose how strong she is. P pauses; drag with the middle button to turn the camera
  - The design (in Japanese): docs/Bowling.md
- **Table tennis**: her forehand is now played one of three ways, a drive, a loop or a block, by the ball's height and the time she has. Her other hand moves in the stroke too

## 1.7.4

### New

- **Table tennis**: "Mini games" → "Play table tennis" in the right-click menu lets you play table tennis against the character (first to 11, two clear from 10 all; 3D view only). She stands at the far end with her racket; on your side only your racket is seen
  - The mouse moves your racket forward, back and sideways (its height follows the ball). The left button strikes, the right button cuts, Space or the mouse's back button smashes (a high ball). A swinging racket goes up to a racket's width sideways to the ball by itself
  - On the half of the table away from your racket hand the racket turns to the backhand (H changes hand). The ball goes the way the mouse is moving as you strike, and a cut bends sideways
  - She goes to where the ball comes, chooses forehand or backhand and plays with her whole body. She throws the ball up with her other hand to serve. A ball her hand does not reach, she swings at and misses
  - Keys 1-3 choose how strong she is. P pauses; drag with the middle button to turn the camera
  - The design (in Japanese): docs/TableTennis.md

## 1.7.3

### Fixed

- On some Intel GPUs (such as UHD Graphics 730, even with a new driver), nothing of the model was drawn with anti-aliasing on. Also, when nothing of the character is drawn 3 seconds after starting, she is drawn without anti-aliasing from then on (`log.txt` shows `MSAA x4: drawing without it from now on`)
- Block tower: a block turned sideways on its level by the friction of the one being pulled could count as the tower falling

### Changed

- The READMEs' requirements name the Visual C++ Redistributable needed (14.44 or later) and how to see the installed one

## 1.7.2

### New

- **Block tower**: "Mini games" → "Play the block tower" in the right-click menu lets you play the block tower against the character (3D view only). From a tower of 18 levels of wooden blocks, three to a level, you take turns drawing one block out by magic and laying it on the top; whoever brings the tower down loses
  - Click a block and drag it, and it slides along its length (or use W and S). Once out it floats over the top: click where it goes
  - The tower moves by physics, friction and all. A block carrying weight is tight (the resistance shows it); forcing it drags the levels around it, the tower sways and falls. While less than a third is out, a block can go back (B)
  - She thinks which blocks are loose, then holds out her hand and draws one out by magic
  - Tab shows the rules in the game; the design (in Japanese): docs/BlockTower.md

## 1.7.1

### New

- **Page One**: "Mini games" → "Play Page One" in the right-click menu lets you play Page One, a traditional card game, against the character. Play a card of the same suit or rank as the top of the pile; the first to play out their hand wins the hand, and the first to 150 points wins the game
  - A 2 makes the other draw two (answered with a 2 of your own), J skips, A reverses, an 8 names the suit, and the joker names the suit and makes the other draw four
  - Call "Page one!" as you play down to your last card; forget, get caught, and you draw two
  - Tab shows the rules in the game; the design (in Japanese): docs/PageOne.md
- **Mahjong solitaire**: "Start over" (R) plays the same deal again from the start, also from the end screen
- Auto-update downloads now try up to three times, waiting a little, when GitHub's servers are busy (502, 503, 504)

### Fixed

- Chess could be opened while a gin rummy game was going on

## 1.7.0

### New

- **Golf**: "Mini games" → "Play golf" in the right-click menu lets you play golf against the character (3D view only), over 3 holes, 3 holes (random), 6 holes or 9 holes
  - Nine holes with water, bunkers, doglegs and slopes. The wind, the slope and the lie (rough, bunker, wet grass on a rainy day) change how the ball goes
  - Choose the club, the aim, where to strike the ball, and the power and strike on the gauge. Backspin and topspin shots, and special shots (boost, meteor)
  - Strike the light pillar over the pin in the air and the ball is drawn down into it. Add backspin, and...
  - She swings a club of her own, reading the wind and the slope. At the end, a thumbs-up when she wins, an "oops" when she loses
  - Each round's conditions (sunny, windy, rain, dusk, hard pins) and a mission on each hole
  - 22 achievements, records for each hole and round, looks they unlock (shot trail, magic circle, ball, meteor fire) and her rank, which rises and falls with your games; C opens the album
  - A hole in one brings the camera down by the cup just before the ball drops
  - The design (in Japanese): docs/Golf.md

## 1.6.8

### Fixed

- With no other window open on the desktop, the character could fail to appear (the app took its own window for a full-screen app and hid)

## 1.6.7

### Fixed

- With some models (ones that hide glasses by parking a bone far away, for example), the app could crash when an idle motion that moves the character sideways, such as "Leaning", began

## 1.6.6

### New

- **Exporting and importing the persona**: "Export..." in the persona dialog saves the name and persona to a text file, and "Import..." reads one in (it takes effect with OK)
- **Exporting memories and adding many at once**: "Export..." in the memory dialog saves the memories to a text file, one per line (date, tab, text). "Add many..." adds many at once: write or paste one per line (or read a text file in). A line starting with a date keeps it, and lines already remembered are skipped
- When switching models, export both from the old model and import them into the new one

### Fixed

- The persona's character count did not change after pressing "Default"

## 1.6.5

### New

- **Three Forts**: an original card game under "Mini games" in the right-click menu. You and the character fight over three forts, and the first to 8 points wins
  - A fort with only your soldiers at it scores at the start of your turn (left 1, centre 2, right 1)
  - There are three decks: Knights, Forest Folk and Mage College. Mage College opens once you have 10 of its cards, one for each game you win; the deck choice shows the ones you have
  - A card you don't need can be given up for magic (the gems on its picture, 1 to 3). Cards costing 5 or more are in rainbow colours
  - The character hints at the fort she wants next with a glance or a word, though it may be a bluff
  - Tab shows how to play during the game. The design (in Japanese): `docs/Forts.md`
- **Usual face**: the morphs on a VMD's first frame can be kept on, per character ("Open usual face...")

### Fixed

- Maximizing some mini games (gin rummy, shogi, mahjong solitaire and others) could make them very heavy and nearly stop the characters

## 1.6.4

### New

- **Mahjong solitaire**: a new game under "Mini games" in the right-click menu. From 144 stacked tiles, seasons and flowers among them, take pairs of matching tiles that have nothing on them and their left or right side open
  - **Alone**: clear them all to win, with hints, undo and shuffle. Every deal can be cleared (though how you take them can leave you stuck)
  - **Against the character**: take one pair each in turn. Whoever has no pair to take loses, and all taken is a draw. She will try to stop you
  - The tiles stack in eleven ways, such as a turtle, a castle or a butterfly, or leave it to chance
  - The design (in Japanese): `docs/MahjongSolitaire.md`

### Fixed

- With some models, cords and sashes could look as if they stretched and shrank as the character moved

## 1.6.3

### New

- **Moonwalk**: a new built-in idle motion
- **Her hands when seated in the mini games**: they now rest on her thighs. While moving the chair in, she holds the sides of the seat with both hands

### Fixed

- With some models, the character could not be seen once a mini game started
- As a mini game began, the character could come in from a position shifted toward the viewer
- Starting mahjong or hover hockey during a conversation could leave her mouth open

## 1.6.2

### New

- **Stay put**: when enabled in the settings or the right-click menu, she no longer moves of her own accord and stays where you drag her. Gestures and idle motions still play on the spot. If let go off the screen, she runs back

### Fixed

- Taking a character to a monitor with no taskbar, or with a taskbar that hides itself, could be mistaken for a full-screen app running, and all the characters disappeared

## 1.6.1

### New

- **Chess**: "Mini games" → "Play chess" starts a game of chess with that character. The men are 3D, white crystal and black metal; their bodies and necks move, they hop along and headbutt the other side's men off the board, and an aura rises from the feet of the man you point at or choose. See `docs/Chess.md` in the package (Japanese)

### Changed

- **A Western room**: chess and the card games (blackjack, Old Maid, poker, gin rummy) now take place in a Western parlour with a fireplace, curtained windows, a bookshelf and a candlelit chandelier

## 1.6.0

### New

- **Poker**: "Mini games" → "Play poker" starts heads-up Texas hold'em with that character, who plays from the cards they can see and how you bet. See `docs/Poker.md` in the package (Japanese)
- **Gin rummy**: "Mini games" → "Play gin rummy" starts gin rummy with that character. Build melds, cut your unmatched points, knock or go gin; the first to 100 points wins. See `docs/GinRummy.md` in the package (Japanese)
- **English lines for the mini games**: when the app's language is English, the characters speak English in every mini game

### Changed

- **Game names**: Othello is now Reversi, and air hockey is now hover hockey. They play the same. The keys in lines files (`lines\<PMX name>.json`) stay `"othello"` and `"airhockey"`, so your files go on working

## 1.5.9

### Fixed

- **Standing on the chair in the mini games**: a model without a groove (グルーブ) bone stood on the chair at the game tables instead of sitting on it. Such models now sit there, and can also sit on, hang from and lie along a window's edge

## 1.5.8

### New

- **Aircraft in Hex Front**: the ruined city gains fighters, attack aircraft and anti-aircraft missile trucks (one each for both sides at the start; factories there build them too)
  - Fighters and attack aircraft fly over any hex at a cost of one, rivers, mountains and foundations alike, and get no cover from the ground
  - Only units with an attack on aircraft can shoot at them (fighters, missile trucks, and weakly infantry and anti-tank infantry). Fighters are made to bring down aircraft; attack aircraft strike the ground from above
  - Only allies with an attack on aircraft support an aircraft's battle. Aircraft stop next to the other side and are weakened when caught between two, as units on the ground are
- **Experience in Hex Front**: a unit now gains experience for coming through a battle, attacking or defending, even without destroying anyone; more against one that ranks above it, little against one below
  - The top level comes after some eight battles with equals, and doubles the unit's attack (its defence stays)
  - The battle screen shows what was gained ("+N") at its end

### Changed

- **Hex Front's moves**: with a unit chosen, the hexes it can neither reach nor attack are darkened, so where it may go stands out
- **The ruined city**: hexes such as those where a large building's foundations still stand are now "foundations", closed to vehicles (infantry may enter, +50% defence), marked with dark hatching. Two factories moved

## 1.5.7

### New

- **Shogi**: Mini games > Play shogi, to play shogi (Japanese chess, no handicap) with the character
  - The board is drawn large, seen from above, with her upper body at the right. Click one of your pieces, then where it goes (pieces in hand from the stand below the board); she asks whether to promote when you may
  - Illegal moves (two pawns on a file, mate by a dropped pawn and so on) can't be made; a fourfold repetition is a draw (lost by the side giving check every time), and Esc resigns
  - She reads the board and plays fairly well, and resigns once she sees her own king mated. Details (in Japanese): `docs/Shogi.md`
- **Hex Front**: Mini games > Play Hex Front, a turn-based tactics game with the character
  - Move your units (tanks, infantry and, on some maps, scout cars, heavy tanks, self-propelled guns and anti-tank infantry) over a map of hexes and attack the units next to them. Terrain sets how far a unit goes and how well it holds; allies next to the target support the attack, and a surrounded unit is weaker
  - Every attack opens a battle scene: both sides come in from the screen's edges and fire at once (with sound)
  - Wipe out her units, or take her headquarters with infantry, to win. Once a turn, as commander, you may give an order (focus fire, barrage, smoke, supply, forced march)
  - Five maps (river valley, gorge, mountains, ruined city, volcano isle); the next opens once the one before is won or played a few times. Choose your side too (left, right or at random)
  - Take a factory with infantry to mend and build units there (one taken mid-build goes to the taker). On the first two maps, infantry can bridge a river
  - Your turn ends itself when no unit is left to move. Details (in Japanese): `docs/HexWar.md`
- Shogi and Hex Front raise the bond when played to the end, and their scenes are in the lines file (`lines/Example.json`)

## 1.5.6

### New

- **Your own lines for the mini games (a lines file)**: put a JSON file named after the model's PMX in the `lines` folder of the app's folder (`Miku.pmx`: `lines\Miku.json`) to set what that character says in each scene of the mini games
  - A scene you fill in is said as written (no rewording by the LLM); the others keep the app's own lines
  - Give a line a sound file (WAV, MP3 and so on) and it is played in place of VOICEVOX or the like; how often a scene is spoken can be set too
  - The file may be in UTF-8, UTF-16 or Shift-JIS; a mistake in it is reported with where it is
  - The template `lines/Example.json` lists every scene. The details (in Japanese): `docs/GameLines.md`
  - **WARNING: using someone else's voice (a voice actor, a real person, a game's or anime's character) without the rights holder's permission may infringe copyright or break terms of use. Check the rights and terms of any voice yourself. The author of this app bears no responsibility for, and will not deal with, any problem arising from lines or voice files.**
- **Old Maid's last card**: when you hold only one card, she takes it at once, a little sad, owning the loss; when she holds her last card and it is your draw, she has won and beams and gloats
- **Gomoku and blackjack**: she says something fitting once the win or the loss is certain. Hanafuda and gomoku gain a scene for a draw

### Changed

- **The mini games' lines**: every mini game now picks her lines from ones prepared for each scene. With a local LLM they are put in the character's own way of talking once and kept, so there is no waiting on the LLM while you play. With speaking aloud on, they are voiced by VOICEVOX or the like as before
- **Her gaze**: while she looks at one spot, her eyes shift to points nearby and now and then glance aside, and her head sways a little (in the mini games she could stare at you without moving). A large shift of the eyes or a turn of the head often brings a blink
- **Old Maid**: when she takes your card she looks at the card rather than up at you. On models whose face stands far before their hands, the card you point at no longer goes into her face

## 1.5.5

### New

- **A Mini games menu**: with more games, the right-click menu's games are now under "Mini games" (the dungeon, mahjong, hanafuda, Reversi, gomoku, blackjack, Old Maid, hover hockey)
- **Gomoku**: "Mini games" → "Play gomoku" to play gomoku against that character (15 by 15, the first to make five in a row wins)
  - Black, who moves first, may not make a double three, a double four or six or more in a row (white may); such a point is refused
  - Click where the lines cross (or the arrow keys and Enter). Who has black is drawn by lot for the first game, then goes back and forth
  - She sits at the same table as for mahjong, talks when you are one stone short of five and at the game's end; a game played to its end raises bond by 3
  - The design (in Japanese): `docs/Gomoku.md`
- **Blackjack**: "Mini games" → "Play blackjack" and that character deals for you (one 52-card deck, ten hands, 200 chips to start)
  - Bet 10, 20, 50 or 100 each hand and play it with Hit, Stand, Double and Split toward 21 (a blackjack pays 3 to 2; the dealer draws to 17)
  - Cards are dealt from a shoe and chips stacked on the table; she talks over blackjacks, busts and the end; ten hands played raise bond by 3
  - The design (in Japanese): `docs/Blackjack.md`
- **Old Maid**: "Mini games" → "Play Old Maid" to play Old Maid (babanuki) with that character (52 cards and a joker), a game more for the talk with her than the score
  - No table: she holds her cards up in both hands close before you, and yours float at the lower right. Pointing at a card of hers draws it up; click it (or the arrows and Enter) to take it
  - While she holds the joker, her face and words change with the card you point at (she may smile on purpose to fool you); she looks at the card you point at and says something at every draw
  - When she draws, she wavers over your cards, looking at the card and at you by turns, before she takes one
  - Her lines come from about 200 set lines, put in her own way of talking by the local LLM when there is one (kept for each character)
  - A game played to its end raises bond by 3. The design (in Japanese): `docs/OldMaid.md`
- **The speech bubbles' font and text size**: "Speech bubbles" on the "Talking and voice" tab of the settings sets the bubbles' font (any installed one) and text size, on the desktop and in the mini games

### Changed

- Her smile now closes her eyes fully (it could look as if her eyes were half open)

## 1.5.4

### New

- **A choice of gestures for each character**: "Gestures..." in the settings has "A choice for (name) only". Checked, the character the settings were opened on gets its own choice of which idle gestures, built-in idle motions and window motions to use, apart from the other characters (it starts as a copy of the shared choice; unchecking it goes back to the shared one). Characters without one follow the shared choice as before. In the ini, it is `OwnGestures` / `OwnDisabledGestures` in `[Mascot]`–`[Mascot6]`

## 1.5.3

### New

- **Reversi**: "Play Reversi" in the right-click menu opens a window where you play Reversi against that character
  - She comes to the same Japanese-style room as for mahjong and hanafuda, sits at the table and reads ahead (the ending she reads through to the last disc)
  - The squares you can lay on are marked in gold; pointing at one puts a gold dot on the discs that would turn over. Click (or the arrow keys and Enter) to lay your disc; with nowhere to go, you pass by yourself
  - Discs are laid on the board, and those caught turn over one after another outward from the one laid (with the sounds of discs laid and turned). The last disc laid has a red dot
  - Who has black (and moves first) is drawn by lot for the first game, then goes back and forth
  - She talks when you take a corner, at a pass and at the game's end, those watching now and then comment, and she says what she thought back on the desktop. The camera turns as at mahjong
  - Playing a game to its end raises bond by 3 (up to 9 a day)
  - The design (in Japanese): `docs/Reversi.md`

## 1.5.2

### New

- **Hanafuda (koi-koi)**: "Play hanafuda (koi-koi)" in the right-click menu opens a window where you play koi-koi against that character (twelve rounds, January to December)
  - She comes to the same Japanese-style room as for mahjong and sits at the table, playing her own hand from the cards she can see (taking the cards your yaku need, and weighing koi-koi against stopping)
  - The field, the pile and both piles taken lie on the 3D table, and the cards fly across it as they are dealt, played, turned up and taken (with the sound of cards slapped down)
  - Click a card in your hand (or ←→ and Enter) to play it. On your turn, the cards in your hand that would take from the field are rimmed in gold. When a card matches two on the field, click the one to take. With a yaku made, choose koi-koi or stop with the buttons (or 1 and 2)
  - The yaku: the five, four, rainy four and three brights, viewing the cherry and the moon with sake, boar-deer-butterflies, red poem and blue ribbons, animals, ribbons and chaff, and the deal wins (four of a month, four pairs). Seven points or more, and a win after the other's koi-koi, are doubled
  - She talks at a koi-koi, a win and the game's end, those watching now and then comment, and she says what she thought back on the desktop. The camera turns as at mahjong
  - Playing all twelve months raises bond by 3 (up to 9 a day)
  - The design (in Japanese): `docs/Hanafuda.md`

### Fixed

- In the games (mahjong, hover hockey and the others), the expression of a line she said (smiling eyes and the like) stayed on her face for good
- Her lines in the games are voiced too, as the voice settings say
- Her lines through the LLM in the games fit the moment better (she no longer congratulates you on her own win, for one)

## 1.5.1

### Changed

- **More natural walking and running**: remade after the way people walk and run. The knee straightens as the foot lands, and the feet land on a narrow track under the hips. The run has a real flight and bounce, and the arms swing as people's do. It is fitted to each model's legs, shins, feet and stance, so it looks alike on every model (the knees point the same way on knock-kneed and bow-legged models too)
- **Natural standing, sitting and jumping**: the stance and the way the toes turn out, the hanging arms and the head's tilt when standing, the posture and arms when sitting, and the arm swing and knee bend of a jump follow how people stand, sit and jump, alike on every model
- Entering hover hockey, mahjong and the other games stops her gestures, expression and talk, and she starts standing with a plain face

### Fixed

- At hover hockey, her hand could reach only one side of the table when the game began after she had walked or during a gesture
- At mahjong, an eye morph from her expression before the game could stay
- At mahjong she looks across at you as she talks, not up at the ceiling
- At hover hockey, mahjong and the dungeon, "Stop" and "Continue" after Esc can be clicked with the mouse

## 1.5.0

### New

- **Hover hockey**: "Play hover hockey" in the right-click menu opens a window where you play hover hockey against that character (first to 7)
  - She comes from the desktop and stands across the table, bent over it with her mallet in her hand, guarding and striking forward. Her upper body turns toward her hand, and her eyes follow the puck
  - The mouse moves your mallet; the cursor stays over your half while you play
  - Keys 1-4 choose the puck's speed and 5-8 the size of the puck and mallets (kept for the next time). Space pauses, Esc stops, and Enter plays again once a game is over
  - Drag with the right button to turn the camera (the middle button or Shift and the right button to move it, the wheel to come nearer, a right double-click or F1 to put it back)
  - At the start, a goal, match point and the end she speaks in a bubble just right of her head. With an LLM, she says lines of her own asked for all at once as the window opens, with no wait. Her face changes at each goal, and at the end she claps or goes "oops"
  - The room is a playroom with a plank floor and a rug, a wainscot and wallpaper, windows and framed pictures
  - See `docs/HoverHockey.md` (in Japanese)
- **She talks at mahjong**: at the game's start, a riichi, a win, a draw and the game's end she says something in a bubble just right of her head, looking at you (in her own words with an LLM, otherwise a line of her own). Her words for a pon and as she stops to think are asked for ahead, all at once
- **Those watching comment**: the characters watching mahjong or hover hockey now and then cheer or comment in their own bubbles
- **A word afterwards**: back on the desktop from mahjong or hover hockey, she says what she thought of the game (stopped midway too)
- **Nothing through the table**: hair and skirt fall on the table, and her arms and her lean stop short of it

### Changed

- The mahjong camera no longer moves with the left button; drag with the right button to turn it (the middle button or Shift and the right button to move it, a right double-click or F1 to put it back)
- At mahjong and hover hockey, her words come out a character at a time, as on the desktop

## 1.4.0

### New

- **Mahjong**: "Play mahjong" in the right-click menu opens a window where you play two-player mahjong against that character (an East and a South round, four hands, no chi, 24 draws each). She plays her own hand from what she can see (riichi, pon on value tiles, and folding against your riichi), and yaku, fu and points are counted properly
  - She comes from the desktop and sits at a 3D table in a Japanese-style room, where both hands, both rivers and the melds are set out. Each hand begins with the tiles dropping into the hands one by one as they are dealt. Her discards vanish from her hand and appear softly in her river. She ponders, smiles at her wins and goes "oops" at yours
  - Keys: click a tile (or ←→ and Enter) to discard; tsumo, riichi, kan, ron and pon are the buttons above your hand on the right (or their number keys). Space, or a click anywhere off the buttons, lets a tile go, except one you could ron on. After riichi, your draws are discarded for you
  - While you choose the tile for riichi, the waits it leaves, what each would pay and how many are left are shown for the tile you point at; before riichi the tsumo button says what the tsumo pays
  - Tiles set down, drawn and called, the riichi stick and the deal have their sounds
  - Drag over the table to turn the camera as in MMD (middle button or Shift-drag to move it, the wheel to come nearer, double-click or F1 to put it back)
  - The room has a hanging scroll, washi wallpaper, shoji on either side and a lamp. The floor is set to her legs, so her feet never go through it
  - See `docs/Mahjong.md` (in Japanese)
- **Watching**: the other characters on the desktop step aside from the mahjong window and watch it, now and then thinking or nodding
- **Closeness**: +3 for a mahjong game played to its end (at most 9 a day)

### Fixed

- While a full-screen app hid the characters, a speech bubble stayed on top of it. The bubble is hidden too
- A character walking when drawing stalled for a moment could pass where she was going and walk on off the screen. She now stops once past it

## 1.3.0

### New

- **Dungeon**: "Go to the dungeon" in the right-click menu opens a window where you and that character explore a randomly made dungeon, turn by turn. Meanwhile she leaves the desktop and walks the dungeon in 3D, fights with a sword, casts magic, and talks about what happens in a speech bubble (in her own words with the LLM)
  - Keys: arrow keys or WASD to move, moving into a monster attacks with the sword, F for magic, Space to wait or look for traps, number keys to use or equip, Shift with a direction to jump ahead, step back or step aside (nothing can hurt her in the air), M to switch between the 2D map and 3D, V to switch cameras, P for a picture, Z for the records
  - There are chests, traps, shops (Enter buys, Shift with a number sells), locked vaults, monster houses, dark rooms, campfires to rest at (press C beside one to talk with her), crystal rooms and flooded floors, and a boss every five floors. Each kind of monster has its own shape and ways, and the dragon breathes fire. The walls and floors change as you go deeper, and stairs once found are marked on the small map
  - Skills: skill points add up across adventures, and at each new skill level she learns one of three random skills she does not know yet (vacuum blade, heal, sleep, haste, teleport and more, seventeen in all). Learned skills are ready on F1-F12, and the effects that make her stronger or monsters weaker wear off after some turns
  - The deepest floor, the records (monsters defeated, things and treasures found) and titles are kept for each character. Press T at the very start to play today's dungeon, the same for the whole day
  - The memory for drawing it in 3D is taken only while the dungeon is open; "Draw the 3D view light" under Advanced in the settings makes it lighter still
  - See `docs/Dungeon.md` (in Japanese)
- **Look at a treasure**: with "Look at a treasure" in the right-click menu, she turns aside, holds a treasure brought home from the dungeon on her palm and says when and where you found it (the others lean in to see). See `docs/Treasures.md` (in Japanese)

### Changed

- "Every minute" for how often the characters chat with each other. With it, a chat longer than a minute is followed by the next as soon as it ends

## 1.2.9

### New

- **Closeness**: each character counts how close you two have become. It grows while she is on the desktop as you use the computer, when you talk to her, click her, finish a focus mode round or check off a to-do (at most 30 a day; it never goes down), from "just met" to "partners" in about a month. The LLM is told how close you are, so she gradually talks more openly, keeping to her persona (never colder than it). The number keeps growing after that, and she brings up a stage reached, 7, 30 and 100 days together (then every 100), every year since you met, and closeness passing 1,000 to 10,000 (then every 10,000). Ask "how close are we?" and she tells you. It grows without the LLM too, and she then says the milestones in set words. "Closeness" under Talking and voice turns it off. See `docs/Bond.md` (in Japanese)
  - Characters you already had start as if together since their oldest memory (or, with none, since the settings ini was made), "friends" at least, so updating never sends them back to "just met"
- **Album**: pictures of the characters with their speech bubbles. One is taken when she brings up a day or a stage reached together, and you can take one any time with "Take a picture" in the menu or a shortcut that works anywhere (Ctrl+Alt+Shift+S by default), with a shutter sound you can turn off. **It does not capture the screen: it uses the characters and bubbles as the app drew them, so windows behind them and the desktop are never in it.** Each is saved with and without the bubbles, with the words in `album.txt`. The key, the shutter sound and the folder (changing it copies the pictures so far over, and leaves the old folder as it was) are under Album on the Assistant page. "Open album" in the menu opens the folder. See `docs/Album.md` (in Japanese)

### Changes

- The persona window shows how much of the 4,000 characters is written (a line break counts as one). OK with more than that says so, with why a shorter persona works better, and keeps the window open. Before, typing stopped at 4,000 and a line break counted as two

### Fixes

- Turning on anti-aliasing could make the model vanish. MSAA is now checked against the depth format too, and when it cannot be set up the app draws without it (and logs why)
- Old Intel graphics drivers (older than WDDM 2.7) get no anti-aliasing, and a character suggests updating the driver (once per driver)

## 1.2.8

### New

- **Speak with AivisSpeech**: choose "AivisSpeech" in the box below the voice under Talking and voice in the settings, and replies are spoken with [AivisSpeech](https://aivis-project.com/), started beforehand (at `http://127.0.0.1:10101`). "Style strength" (0.5 to 2.0, standard 1.0) sets how clearly styles such as sweet or sleepy come through. AivisSpeech's voices set their own pace, so the lip-sync follows the sound
- **Reset pose and physics**: "Reset pose and physics" in the right-click menu smoothly stops the motion or gesture playing from where it is, eases hair and skirt back to their shape, and then resumes physics (1.5 s). From the tray icon, with more than one character, it is "Reset everyone's pose and physics"

### Changes

- Chats between characters have 45 topics instead of 10 (including one about today's date) and a way to start (a question, a quiz, teasing, musing aloud, ...). Two characters who talked before don't repeat their last chats
- After the app updates itself, one of the characters says the update is done and which version this is
- A gesture cut short lowers its arms smoothly instead of dropping them

### Fixes

- The documentation said AivisSpeech could be used, but its address could not be chosen in the settings and its voice and lip-sync went out of step, so it did not work. It does now (above)
- With a voice, each phrase lasts as long as its sound, so phrases no longer overlap

## 1.2.7

### New

- **Choose the GPU to draw on**: "GPU for drawing" under Advanced in the settings. Choose "Auto" or one of this PC's GPUs by name (the one in use is marked). On a laptop with an integrated and a discrete GPU, if something looks wrong on one, try the other

### Changes

- "Auto" uses the GPU Windows picks for this app (changed in Settings > System > Display > Graphics). Until now, the power-saving GPU was always used
- The log lists every GPU found and the one chosen in the settings

## 1.2.6

### New

- **Motions on top of a window**: when a character gets on a window's top edge, she can rest or move along it with VMD motions, besides the sitting and hanging the app makes. Choose your own VMDs with "Motion" > "Open window motions..." in the right-click menu (one or more, kept per character), and choose which to use with "Gestures..." in the settings. How to make them, and how to offer them for everyone, is in the bundled `docs/WindowMotions.en.md`

### Changes

- The settings window is split into tabs (Motion and display, Talking and voice, Assistant, Advanced). It is less than half as tall, so it fits on smaller screens

## 1.2.5

### New

- **Control from other apps (HTTP API)**: turn on "Remote API" under Advanced in the settings (off by default; port 50080), and other apps and scripts on this computer can have the characters talk (`/say`), be talked to (`/talk`), make gestures (`/gesture`), play VMDs (`/motion`: a file's path or the VMD itself), walk (`/walk`), and tell their state (`/state`). It listens on 127.0.0.1 only and refuses requests from web pages
- **Lines with a sound**: hand over a sound made elsewhere (MP3, AAC, WAV, FLAC, ...) with the line, and she says it with that sound. The mouth follows how loud it is, so it fits in any language
- **News from the app, and handing over the conversation**: connected to `/events`, other apps hear when a character is talked to, finishes a line, is clicked, and so on. Connected with `/events?chat=external`, what you say goes to that app instead of the LLM, and it decides the answer (when it disconnects, the LLM answers again)

### Changes

- Ten built-in idle motions: a dogeza, a double peace, a ballet twirl, "Let's go!", exercises, looking around, floating, knee bends, a spin on one leg and "Listen, listen!" (by 結廼 (Yuno)). Each eases in from the standing pose and back out to it, and the movement was smoothed

## 1.2.4

### Fixes

- Part of the speech bubble could be hidden behind the character's head; it now always shows in front of the characters

### Changes

- Up to 6 characters at once instead of 4 (the load grows about in step with their number)
- Four built-in idle motions: a yawn, "Hmm... oh!", "Excuse me" and leaning (by 絢姫 (AKI)). "Gestures..." in the settings lists them with their author and chooses whether to use them
- The log notes the drawing settings (antialiasing, motion blur) and whether the model is drawn 3 seconds after starting

## 1.2.3

### Fixes

- Some models loaded but did not show. A hidden accessory or stray vertices placed far away made the window larger than the screen, with the character pushed off it. The size and place are now measured on the vertices of drawn materials near the skeleton only
- 32-bit TGA and BMP textures whose alpha is 0 everywhere are taken as opaque (they look as in MMD, instead of the material vanishing)
- When the GPU stops responding and nothing can be drawn, the app says so and asks whether to restart

### Changes

- With several monitors, the app starts on the one with the mouse cursor
- Let go past the edge of the screen, a character comes running back onto it
- A log for looking into problems: `%LOCALAPPDATA%\MikuMikuDesktopPerch\log.txt` (the last run's in `log.old.txt`; two files at most, 512 KB each). When a model does not show, please attach it when telling about it

- When updating, the app restarts after the character has finished their line
- "Gestures..." under Motion in the settings: check only the idle gestures (and built-in idle motions) to use. All are used by default, including ones added later
- VMDs embedded in the exe can be played as one of the idle gestures (the means to add built-in idle motions; none are included yet)
- Twenty casual idle gestures: dangling the arms, swinging one arm, shaking the hands loose, rolling a wrist, moving the fingers, rolling the shoulders, a shrug, a sigh, looking back, looking down at the feet, looking up, a quick glance, stretching the neck, nodding, nodding off for a moment, swaying, twisting the waist, peering forward, bouncing at the knees and tapping the toes. The arms only move forward, back and out from the standing pose, so the hands do not sink into the body on any model
- A "Check now" button under Display in the settings checks for a new version at once and says so when this is the latest. The automatic check is now labeled "Check for updates"

## 1.2.2

### Fixes

- Outlines were drawn only around the model's silhouette; the ones inside it (where the face meets the neck, inside the ears, where arms and clothes overlap) were missing. Fixed

## 1.2.1

### What's new

- **Timers, reminders and to-dos**: ask a character things like "remind me in 5 minutes", "remind me at 3pm to call mom" or "add milk to my todo list". Works without an LLM; with one, the characters answer in their own words and understand other ways of asking. When it is time, a character tells you with a chime, and you can choose "Got it" or "Again in 5 min". "Timer" in the menu sets a timer at once, and "Reminders and to-dos..." shows, adds and deletes them. They survive exiting the app
- **Deadlines for to-dos**: "add the report to my todo list by friday" and the like. Listed soonest first; ones due tomorrow, today or already are told once a day
- **Google Calendar**: set the calendar's "Secret address in iCal format", and its events are told in the morning summary and when asked, and announced a little before they start. Read only. The address is kept encrypted and only sent to calendar.google.com
- **Morning summary**: when you start using the computer in the morning, a character tells you today's reminders and to-dos. Asking "what do I have today" does too
- **Focus mode (pomodoro)**: 25 minutes of work and 5 of break in turn (lengths in the settings), with a character telling you at each turn. The characters do not start talking during work
- **Break reminder**: after 60 minutes at the computer without a break (changeable in the settings), a character suggests a rest

### Motion improvements

- **Hands together**: in the clap the palms face each other and meet, neither staying apart nor going through each other, whatever the model's shoulder width, standing pose (T-stance or A-stance) or hand thickness. When the lowered hands are held together in front, the elbows and hands no longer sink into the body
- **Shoulders**: raising an arm in a gesture moves the shoulder too, by the same formula as MotionTraceEditor's automatic shoulder; gently in gestures that bring a hand up to the face (the wave, the peace sign and so on). Over a motion the user registered, the shoulder is left as the motion has it
- **Arms in the standing pose**: how far the arms hang is set from each model's build (a skirt, the shoulder width and so on), as low as they go without the hands sinking into the body
- **Each character on its own timing**: with several characters, gestures, blinks and weight shifts come at each one's own random times, so they no longer strike the same pose together
- **Thinking pose**: the lowered hand no longer sinks into the body and sits a little outward
- **Yawn**: the palm of the hand brought to the mouth faces the mouth. The mouth is found on each model from its あ morph

### Fixes

- The user's name and "Speak first" in the settings were not saved and came back empty the next time; fixed

### Settings file

- New keys: `MorningSummary`, `RestMinutes`, `FocusMinutes`, `FocusBreakMinutes`, `CalendarAddress` (stored encrypted) and `CalendarLeadMinutes`. Reminders and to-dos are kept in `%LOCALAPPDATA%\MikuMikuDesktopPerch\planner.txt`

## 1.2.0

### What's new

- **Multiple characters**: with "Add character..." in the menu, up to 4 characters can be on the desktop. The model, the motions (idle, now and then, click, walk and run), the position, and the voice are remembered for each character. The size is shared by all. The load grows with the number of characters, so when it is heavy, use fewer characters or lower the drawing settings
- **Characters chatting together**: with two or more characters, now and then two of them stand side by side, turn to face each other, and take turns talking while looking each other in the eyes (raising or lowering the neck and head when their heights differ). The interval can be chosen in the settings (10 minutes to 1.5 hours, or "Never")
- **Interval for speaking first**: the interval of "Remarks" can be chosen from 10 minutes to 2 hours
- **No overlapping**: characters avoid places where other characters are when walking, and step aside when standing on top of each other. Bubbles are also shifted sideways so they do not overlap other characters or bubbles
- **Checking for updates**: shortly after starting and once a day, the app checks the latest release on GitHub. When there is a new version, a character says so, and choosing "Yes (update)" does everything automatically: the download (with a SHA-256 check), replacing the files, and restarting. It can be turned off with "Check for new versions" in the settings (on by default)
- **English**: Japanese or English can be chosen under Display → Language in the settings (the default, "Auto", follows the Windows display language). Besides the menus, the settings window and the messages, talks with the LLM are in English too, and the mouth moves for English replies. The voice (VOICEVOX) supports Japanese only
- Each character's voice plays on its own output, so when two talk at once, one does not cut the other off
- **Relaxed hands**: in generated motions (the standing pose, walking, running and so on), the fingers curl a little instead of staying straight

### Documents

- Added the English README ([README.en.md](../README.en.md)) and English versions of the docs ([LocalLLM.en.md](LocalLLM.en.md), [MotionRules.en.md](MotionRules.en.md))

### Settings file

- New keys: `Language`, `ChatterMinutes`, `BanterMinutes`, `UpdateCheck`. The second to fourth characters go in `[Mascot2]`–`[Mascot4]`. Existing settings keep working as they are

## Contents of the release zip

Under `MikuMikuDesktopPerch\`:

- `MikuMikuDesktopPerch.exe`, `LICENSE`, `licenses\*`
- `README.md`, `README.en.md`
- `docs\LocalLLM.md`, `docs\LocalLLM.en.md`, `docs\MotionRules.md`, `docs\MotionRules.en.md`
