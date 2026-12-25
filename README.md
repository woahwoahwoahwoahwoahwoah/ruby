<div align="center">

<img src="assets/ruby.svg" alt="Ruby logo" width="136">

# Ruby

**Finds the chessboard on your screen, reads the position and shows what a chess engine would play.**

[![Version 1.0.0](https://img.shields.io/badge/version-1.0.0-C81E3A?style=flat-square&labelColor=191619)](#installation-and-setup)
[![Windows 10 and 11, 64-bit](https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-C81E3A?style=flat-square&labelColor=191619)](#system-requirements)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-C81E3A?style=flat-square&labelColor=191619)](#building-from-source)
[![Qt 6.12](https://img.shields.io/badge/Qt-6.12-C81E3A?style=flat-square&labelColor=191619)](#building-from-source)
[![License GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-C81E3A?style=flat-square&labelColor=191619)](#license)
[![Works offline](https://img.shields.io/badge/works-offline-C81E3A?style=flat-square&labelColor=191619)](#privacy)

[Download](https://github.com/woahwoahwoahwoahwoahwoah/ruby/releases) &nbsp;·&nbsp;
[Install](#installation-and-setup) &nbsp;·&nbsp;
[Use](#how-to-use-ruby) &nbsp;·&nbsp;
[Engines](#engine-documentation) &nbsp;·&nbsp;
[Build](#building-from-source) &nbsp;·&nbsp;
[Troubleshooting](#troubleshooting)

<img src="assets/screenshots/advisor.png" alt="The Advisor page: a mirrored board with three numbered arrows, and beside it the recommended moves with their evaluations" width="100%">

</div>

## Contents

- [What Ruby is](#what-ruby-is)
- [Features](#features)
- [How Ruby works](#how-ruby-works)
- [Installation and setup](#installation-and-setup)
- [How to use Ruby](#how-to-use-ruby)
- [Engine documentation](#engine-documentation)
- [Configuration and settings](#configuration-and-settings)
- [Building from source](#building-from-source)
- [Frequently asked questions](#frequently-asked-questions)
- [Troubleshooting](#troubleshooting)
- [Project structure](#project-structure)
- [Dependencies and credits](#dependencies-and-credits)
- [License](#license)
- [Contributing](#contributing)
- [Support and links](#support-and-links)

## What Ruby is

Ruby is a high-performance external chess advisor that automatically detects any on-screen chessboard and visually recommends the best moves using its own native human-like C++ engine, Maia-3 or Stockfish 19. Open a game, a puzzle, a lecture or a diagram, start detection, and Ruby looks for the board in the picture on your display. It works out which piece stands on which square, hands the position to a chess engine and shows the moves that come back, both in its own window and as arrows on the board you are looking at.

You never type in a position, and there is nothing to connect or install in your browser. Ruby reads the pixels on the screen, so it does not matter whether the board belongs to a website, a program, a video or a PDF, as long as it is a flat, digital board.

Ruby can shrink to the system tray, and its overlay can be hidden from recordings, screenshots and screen sharing while it stays visible on your screen.

### How it looks in-game (chess.com)
<img width="900" alt="image" src="https://github.com/user-attachments/assets/3ec8dfb9-2715-4adf-82ba-2716636af57d" />

### How it differs from a chess engine

A chess engine on its own has no board and no eyes. It receives a position as text and answers with a move as text. Everything around that is left to other software, and usually to you.

Ruby is that surrounding part. It sees the board, follows the game from move to move, runs the engine and draws the answer where you need it. It also brings an engine of its own, and it lets you replace it with two others that think in different ways:

| | Ruby Engine | Stockfish 19 | Maia-3 |
| --- | --- | --- | --- |
| Made by | This project | The Stockfish developers | CSSLab, University of Toronto |
| Way of thinking | Calculates ahead | Calculates ahead | Predicts what people play |
| Good for | Personalities that shape the search itself, limited tactical vision, varied openings | The most reliable evaluation | Seeing a position the way a player of a given rating does |

### What is inside

Ruby is written in C++20 with a Qt Quick interface. The detection engine, the game tracking, the interface and Ruby Engine were developed for this project. Stockfish, the Maia-3 models and the model that recognizes the pieces are the work of others, and [Dependencies and credits](#dependencies-and-credits) says who made what.

> [!IMPORTANT]
> Using an engine while you play against another person is cheating unless you both agreed to it, and chess sites and federations forbid it. Ruby only looks at the screen and draws on it. It does not click, type or play moves for you. Ruby is not responsible for any bans.

## Features

### New since version 1.0.0

- **Twelve [playstyles](#playstyles)** instead of three, each with a profile of eleven parts that you can change.
- **[Humanization](#humanization)** in five degrees, or as your own mix of ten habits. A chosen rating keeps its meaning.
- **[Personality variation](#personality-variation)** from match to match, which a seed makes repeatable.
- **A [countdown](#the-countdown-before-a-move) for each move,** which hides the move until zero or runs beside it on the board.
- **Engine and Settings pages that fill the window,** with their sections in two columns on wide displays.
- **[Configuration files](#configuration-files) of version 2,** which hold the new settings too. Older files still load.

The ZIP file of version 1.0.0 does not contain these yet. If the Releases page has nothing newer, you can [build Ruby from source](#building-from-source).

### Board detection

- **Searches the whole display.** You do not mark an area. Ruby looks over the entire screen and finds boards of any color in any place. The smallest board in the tests was 240 pixels wide.
- **Several boards at once.** Every board gets a number. Pick the one you want to analyze from a list.
- **Keeps up with changes.** Known boards are followed on every screen update, also when their window moves. New boards are looked for in the background.
- **Copes with awkward pictures.** Slightly rotated or tilted boards, partly covered boards and hatched print diagrams can be recognized as well.
- **Looks past itself.** Ruby leaves its own window and overlay out of the picture, so a board behind them is still read.
- **Supports several displays.** Choose the one Ruby captures in the settings. So far this has been tested with a single monitor only.

### Piece recognition

- A small neural network reads every square and tells how sure it is.
- Squares that are hard to read are looked at again in several ways. Identical artwork on other squares and the brightness of all pieces help to settle the answer.
- Basic chess rules, such as one king for each side, decide close calls.
- Anything below a confidence you choose is outlined in amber, so you know which squares to check.

### Following the game

- A picture shows only where the pieces are. Ruby works out the rest from the moves: whose turn it is, castling rights and en passant.
- When it joins a game halfway, it looks for the two tinted squares most sites use to mark the last move.
- It keeps up when up to three moves were played between two looks, when moves are taken back and when you return to one of the last four games.
- The side at the bottom is detected from the position. If there are too few pieces left to tell, Ruby asks.

### Move recommendations

- One to five moves side by side (MultiPV), each with its evaluation and the continuation the engine expects.
- Evaluations in pawns from White's point of view, or mate in a number of moves. With Maia-3, how likely people are to play the move and how likely the game then ends in a win, a draw or a loss.
- Depth, time, positions examined and speed while the engine calculates.
- A short reason when the recommended move is not simply the engine's first choice, for example "Easier to understand than Qe2" or "From the opening book".
- The full position as FEN, ready to paste into any other chess program.

### On the board itself

<table>
<tr>
<td width="50%"><img src="assets/screenshots/overlay.png" alt="A chessboard on the desktop with Ruby's overlay: corner marks, outlined pieces and three numbered arrows with evaluations"></td>
<td width="50%" valign="top">

**Arrows** show the recommended moves on the board you are looking at. They are numbered and carry their evaluation, and a small countdown if you want one. The best move is drawn in the brightest red.

**Marks** are optional. Ruby can outline the board, show its number and how well it matches, and trace the pieces, White's in blue and Black's in amber. You can limit the marks to your own pieces.

The overlay never takes a click. Everything you do goes straight through to the window below.

**Streamer Mode** keeps the overlay out of screenshots, recordings and screen sharing, so that viewers get the plain board. Cameras, capture cards and mirrored displays still show it.

</td>
</tr>
</table>

### Three engines, each set up its own way

- **Playing strength** from beginner to maximum, in presets (1200, 1800, 2500, 3000) or as an exact rating.
- **Twelve playstyles** from Solid to Counterattacking, or none. Each has a profile of eleven parts that you can change.
- **Humanization** with ten habits, such as how surely openings are played or how often something is overlooked, in five degrees or as your own mix.
- **Personality variation,** which brings an engine back as a slightly different player after a match. A seed makes it repeatable.
- **A countdown for each move,** with a recommended length. It hides the move until its time has come or runs beside it. It is only for show, and the engine calculates as always.
- **Varied openings** from a built-in opening book, or, with Maia-3, as varied as people play them.
- **Explainable moves** and **simple wins** as tie-breakers between moves that are nearly as good.
- **Tactical vision,** which limits how many moves ahead captures, checks and sacrifices are noticed.
- **Time, depth, threads and memory** for the engines that calculate.
- **Model, opponent's rating, randomness** and the use of a graphics card for Maia-3.
- **Configurations** you can save under a name, load again, export and import as JSON files.

### Pages and everyday use

<table>
<tr>
<td width="50%"><img src="assets/screenshots/overview.png" alt="The Overview page with the mirrored board, confidence bars and the latest activity"></td>
<td width="50%"><img src="assets/screenshots/pieces.png" alt="The Pieces page with a confidence for every square and a count of all pieces"></td>
</tr>
<tr>
<td><b>Overview</b> mirrors the board, highlights the squares that just changed and sums up what Ruby sees.</td>
<td><b>Pieces</b> shows the confidence for every square and lists the ones worth checking.</td>
</tr>
</table>

- **Detection** shows a live preview of the captured display, all boards found and the time each step takes.
- **Activity** records boards, positions, advice and system events. You can filter, search and copy it.
- The pages adapt to the size of the window. On wide displays, **Engine** and **Settings** show their sections in two columns.
- Ruby can stay in the notification area next to the clock while its window is closed.
- Keyboard shortcuts, tooltips, notifications and an option to reduce motion.

### Privacy

Everything happens on your computer. Ruby makes no network connections of its own, needs no account and does not save pictures of your screen. The only thing that ever opens your browser is the source code link on the Engine page.

## How Ruby works

```mermaid
flowchart TB
    screen([Your display])
    subgraph app [Ruby.exe]
        direction LR
        capture[Screen capture] --> boards[Board detection]
        boards --> pieces[Piece recognition]
        pieces --> game[Game tracking]
        game --> advisor[Advisor]
        advisor --> window[Window and overlay]
    end
    subgraph programs [Engines, one at a time]
        direction LR
        ruby[Ruby Engine] ~~~ stockfish[Stockfish 19] ~~~ maia[Maia-3]
    end
    screen --> app
    app <-->|UCI| programs
    classDef gem fill:#221E23,stroke:#C81E3A,color:#EEEAEC
    class screen,capture,boards,pieces,game,advisor,window,ruby,stockfish,maia gem
    style app fill:transparent,stroke:#C81E3A
    style programs fill:transparent,stroke:#C81E3A
```

### From pixels to a position

1. **Capture.** Windows hands Ruby each new screen image through Desktop Duplication, together with the areas that changed. Ruby copies only the area around boards it already knows, and the whole display when it looks for new ones. If a Ruby window covers a board, that area is read through the Magnification API with Ruby's own windows filtered out.
2. **Board detection.** Where four squares meet, light and dark alternate in a pattern that is rare elsewhere on a screen. Ruby looks for these crossings, fits a grid of eight by eight squares to them and checks that the colors alternate. The result is a mapping between the board and the screen that also holds for boards that are turned or seen at a slight angle. If nothing convincing turns up, a second pass on a softened image looks for hatched print diagrams.
3. **Piece recognition.** The board is straightened and cut into 64 small gray tiles. A neural network gives each tile a probability for every piece and for an empty square. Ruby then weighs the tiles against each other and applies basic chess rules before it settles on an answer. Afterwards only squares whose pixels changed are read again.
4. **Settling.** A new piece must be seen twice in a row, and a position counts only once it has held still for a moment. That hides pieces that are being dragged or animated.

Capture, search and recognition run on three separate threads, so a slow search never holds up a board that is already being followed.

### From a position to a game

An engine needs more than the pieces. It must know who is to move, which castling rights remain and whether a pawn can be taken en passant. Ruby finds out by explaining each new picture with legal moves from the one before. The first position of a game is treated like this:

- The starting position is recognized as such, and White is to move.
- If a king is in check, that side is to move.
- Otherwise Ruby looks for the tinted squares of the last move.
- If all of that fails, it asks you. The next move played answers the question as well.

Castling is assumed to be possible while the king and the rook stand on their original squares. A position that could not occur in a game is not sent to the engine. Ruby says "Position unclear" instead and names the squares that were hard to read.

### From a game to a recommendation

The engines are programs of their own. Ruby starts the chosen one as a separate process and talks to it over [UCI](https://en.wikipedia.org/wiki/Universal_Chess_Interface), the usual text protocol for chess engines. It sends the starting position with all moves since, the options from the Engine page and the limits for the search. The engine reports lines of play while it thinks, and Ruby passes them on to the window and the overlay.

- **Ruby Engine** and **Stockfish** search. They try moves and replies to a growing depth and return the best lines with an evaluation.
- **Maia-3** does not search. A neural network looks at the position, the recent moves and both ratings, and answers how likely a person is to play each move.

Ruby Engine plays a style and human habits by itself. The other two know nothing of them, so Ruby tells them through their own options how strong to play each position and then makes the final choice among their lines. A varied opening and the other preferences are Ruby's choice with every engine. It never gives up more than the small margins listed under [Preferences between moves](#preferences-between-moves).

If an engine crashes or stops answering, Ruby starts it again. Only after more than three failures within a minute does it give up and offer a **Try again** button. The engine works in the background, so the interface stays usable in the meantime.

### What is Ruby's own work and what is not

| Part | Origin |
| --- | --- |
| Interface, overlay, game tracking, choice between nearly equal moves, configurations | Written for Ruby |
| Board detection, piece logic, tracking on screen (`c/`) | Written for Ruby, uses OpenCV and ONNX Runtime |
| Neural network that recognizes pieces | [Fenshot](https://github.com/scoriiu/fenshot), used unchanged |
| Ruby Engine and its neural network (`ruby_engine/`) | Written and trained for Ruby |
| Stockfish 19 | Official program, used unchanged |
| Maia-3 models | Published models, used unchanged |
| Program that runs the Maia-3 models (`maia/`) | Written for Ruby |

## Installation and setup

### System requirements

| Requirement | Details |
| --- | --- |
| **Operating system** | Windows 10 version 2004 or later, or Windows 11, 64-bit. Ruby is developed and tested on Windows 11. |
| **Processor** | 64-bit Intel or AMD processor. Ruby Engine needs AVX2 and BMI2, which Intel Core processors have since the 4th generation (2013) and AMD processors since Ryzen (2017). |
| **Memory** | Tested with 8 GB. Ruby itself takes about 90 MB after the start, and the engine you choose comes on top. |
| **Disk space** | About 700 MB. The three Maia-3 models account for 430 MB of it. |
| **Graphics** | No special graphics card. Maia-3 can make use of one that supports DirectX 12. |

Nothing else has to be installed. Qt, OpenCV, the Visual C++ libraries and all three engines are part of the download.

> [!NOTE]
> The N editions of Windows come without media components that OpenCV needs. Add the free Media Feature Pack under **Optional features** in the Windows settings.

### Download and start

1. Download `Ruby-1.0.0-windows-x64.zip` from the [Releases](https://github.com/woahwoahwoahwoahwoahwoah/ruby/releases) page. The file is about 550 MB in size.
2. Right-click the file, choose **Extract All** and pick a folder you can write to, for example `Documents\Ruby`. Do not start Ruby from inside the ZIP file.
3. Open the folder and start `Ruby.exe`.

There is no installer, and Ruby needs no administrator rights. The folder can be moved, renamed or carried on a USB drive, as long as its contents stay together:

```text
Ruby.exe      the app
engines/      Ruby Engine, Stockfish 19, Maia-3 and its models
runtime/      Qt, OpenCV and the other libraries Ruby.exe needs
licenses/     licenses, notices and the source code that belongs to the engines
```

`Ruby.exe` is not digitally signed. Windows SmartScreen may therefore show a warning at the first start. If you downloaded Ruby from the Releases page, choose **More info** and then **Run anyway**.

### First setup

Ruby works without any configuration. These settings are worth a look:

- **Display.** With more than one monitor, choose the one with the chessboard under **Settings**, **Screen capture**.
- **Engine.** Ruby Engine is selected at first. The **Engine** page lists all three.
- **Hide to system tray.** Closing the window leaves Ruby running next to the clock. Turn this off in **Settings** if you want the close button to end the program.

### Updating and removing Ruby

Ruby does not update itself. To install a newer version, right-click Ruby's icon next to the clock, choose **Exit** and replace the old folder with the new one. Settings and saved configurations are kept outside the folder and carry over.

To remove Ruby, exit it and delete the folder. If you also want to delete your settings and saved configurations, run:

```powershell
Remove-Item HKCU:\Software\Ruby\Ruby, $env:APPDATA\Ruby -Recurse
```

### Common installation problems

| What you see | What to do |
| --- | --- |
| "The application has failed to start because its side-by-side configuration is incorrect" | The `runtime` folder is missing. Extract the whole ZIP file and leave `Ruby.exe` next to `runtime`. |
| The first recommendation takes unusually long | Windows checks new programs when they start for the first time, and Stockfish alone is larger than 100 MB. Later starts are quick. |
| An engine is reported as missing | A virus scanner may have moved it to quarantine. Restore it there or extract the ZIP file again. |

More help is in [Troubleshooting](#troubleshooting).

## How to use Ruby

### 1. Start detection

Open a chessboard on your screen, start Ruby and choose **Start detection** on the Overview page, or press <kbd>F5</kbd>. As soon as a board is found, Ruby reports it and mirrors it in the window. **Rescan** looks for boards right away instead of waiting for the next search.

If you always want this, turn on **Start detection when Ruby opens** in the settings.

### 2. Check what Ruby sees

The mirrored board on the left should match the one on your screen.

- **Board match** tells how well the grid fits. **Piece confidence** is the average over all pieces. The small mark on each bar is the limit you have set.
- Squares outlined in amber were read with less confidence than you want. The **Pieces** page lists them.
- If there is more than one board, choose the one you want by its number. Advice is given for that board.

### 3. Read the recommendations

Open the **Advisor** page. The recommended move is at the top of the list, with the expected continuation next to it.

| Display | Meaning |
| --- | --- |
| `+0.50` | White is better by about half a pawn. |
| `-1.20` | Black is better by a little more than a pawn. |
| `M3` | White mates in three moves. With a minus sign, Black does. |
| `Book` | The move comes from the opening book and was not evaluated. |
| `34%` | Maia-3 only: about a third of the people at this rating would play the move. |
| **Depth** 29 of 38 | The search looked 29 half-moves ahead everywhere and up to 38 in sharp lines. |

Below the list you can correct which side is **at the bottom** and who is **to move**, choose how many **moves** are shown and copy the position with **Copy FEN**.

The engine calculates for the time set on the Engine page (10 seconds at first) and then rests until the position changes. Below full strength or with humanization, Ruby Engine and Stockfish 19 show their move only when they have finished, because they pick it at the end.

If you have turned on the [countdown](#the-countdown-before-a-move), the seconds left stand where the best move will appear, and also on the board and on the Overview page. **Show now** skips them. If you prefer to see the moves at once, choose **Immediate** display. Each move then has a small countdown beside it on the board.

### 4. Show the moves on the board

**Show on the board** draws the recommended moves as arrows over the board on your screen. **Overlay** on the Overview page adds the outline of the board, its number and the marks around the pieces. The two switches work independently. On small boards the arrows carry only their number, and the countdown if there is one, since there is no room for more.

### 5. Choose an engine

Open the **Engine** page and click one of the three cards. Each engine keeps its own settings, so you can switch back and forth without setting anything twice.

<img src="assets/screenshots/engine.png" alt="The Engine page of Ruby Engine with the playing strength, the twelve playstyles and the degrees of humanization" width="100%">

- **Play like** sets the strength in one click. Use **Exact rating** for anything in between.
- **Playstyle** changes the character of the moves. The text below it says what the chosen style does, and **Personality in detail** lets you adjust it.
- **Humanization** makes the engine less exact and less even, as people are. **Habits in detail** shows what each degree consists of.
- **Personality variation** changes the player a little from match to match.
- **Move timing** adds a countdown to each move, if you like.
- **Restore defaults** resets only the engine you are looking at.

All of these are off at first. [Playstyles](#playstyles) and the sections after it explain them.

### 6. Save a configuration

Under **Configurations** you can store all settings of the current engine under a name, load them again later or move them to the recycle bin with **Remove**. **Export** and **Import** write and read JSON files, for a backup or to share a setup. A configuration belongs to one engine and is refused by the others. The [file format](#configuration-files) is described below.

### Keyboard shortcuts

| Keys | Action |
| --- | --- |
| <kbd>F5</kbd> | Start or stop detection |
| <kbd>Ctrl</kbd> + <kbd>1</kbd> to <kbd>7</kbd> | Open a page: Overview, Advisor, Engine, Detection, Pieces, Activity, Settings |
| <kbd>Ctrl</kbd> + <kbd>Tab</kbd> | Next page |
| <kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>Tab</kbd> | Previous page |

## Engine documentation

### Ratings are targets, not guarantees

A rating only has a meaning within the group of players it was measured in. The three engines use different scales, and none of them is a FIDE rating:

| Engine | Range in Ruby | Scale | How it gets there |
| --- | --- | --- | --- |
| Ruby Engine | 1000 to 3000, or maximum | Measured in matches against Stockfish's own rating levels | Looks at fewer positions (from about 60 to 250,000 per move) and misjudges its best moves by a random amount |
| Stockfish 19 | 1000 to 3190, or maximum | Stockfish's `UCI_Elo`, which its authors tied to the CCRL computer rating list. Stockfish itself starts at 1320, and Ruby extends the scale downwards. | Stops at a lower depth and picks weaker moves now and then |
| Maia-3 | 600 to 2600 | Lichess blitz ratings | Predicts the moves of people with this rating |

Think of a setting such as 1800 as "roughly this strong under test conditions". Two engines set to the same number will not play equally well, a weakened engine makes other mistakes than a person of the same rating, and results against people have not been measured.

### Ruby Engine

Ruby's own engine and the default. It uses a principal variation search with a transposition table and several threads. Its evaluation combines handcrafted chess knowledge with a small neural network trained on games the engine played against itself.

At full strength it was measured at about **3060** on Stockfish's `UCI_Elo` scale, with a 95% interval from 3015 to 3115, in 90 games with 250,000 positions per move. That is well above human level and clearly below Stockfish at full strength. All matches, conditions and open questions are documented in [ruby_engine/README.md](ruby_engine/README.md#measurements).

Choose it if you want to shape how the engine plays. Its playstyles change the evaluation itself, so they influence the whole search and not just the final choice, and its human habits are part of how it decides on a move.

It is a complete UCI engine, so you can also add `engines\ruby.exe` to other chess programs.

### Stockfish 19

One of the strongest chess programs in the world, developed by a large open source community. Ruby includes the official Windows program without any changes. Choose it when you want the most reliable evaluation.

Stockfish has one setting the others lack. **Skill level** runs from 0 to 20 and makes it choose weaker moves on purpose. It applies only while the playing strength is at maximum, because an exact rating takes its place.

Stockfish has no playstyles, no human habits and no tactical vision of its own. Ruby adds them from outside: it sets the strength for each position, compares the lines Stockfish returns and recommends the one that fits. The search itself is left alone.

### Maia-3

Maia-3 answers a different question. It does not look for the best move but for the move a person would play. It learned this from Lichess games, and it takes the ratings of both players into account.

<img src="assets/screenshots/advisor-maia.png" alt="The Advisor page with Maia-3: likely moves in percent and the chances for White, a draw and Black" width="100%">

The percentages are likelihoods and not evaluations. The most popular move can be a mistake. Maia-3 shows what players at a level tend to do, and what you can expect from an opponent. Below the moves you see how games between such players are likely to end.

| Model | Size | Character |
| --- | --- | --- |
| 5M | 21 MB | The quickest |
| 23M | 92 MB | Recommended, and the default |
| 79M | 316 MB | Closest to people, and the slowest |

The number is the approximate count of parameters. Larger models predict human moves a little better.

Maia-3 looks at a position once and is done, so there is no time limit, depth or tactical vision to set. The moves shown after the first one are the model's guess at how the game goes on.

### Playstyles

A style is a taste in moves. When one move is clearly best, every style plays it, so you notice a style over a whole game more than in a single position.

| Style | Character |
| --- | --- |
| Balanced | A bit of everything: active pieces, a safe king, sound pawns |
| Aggressive | Active pieces and the initiative, even at the price of an airy king |
| Solid | A safe king and sound pawns, and few risks |
| Tactical | Pieces on the board, tension and threats, with many ways to go wrong for both sides |
| Positional | Sound pawns, good squares and patience, for small advantages that last |
| Defensive | Safety first, and no counterplay for the opponent |
| Creative | Good moves that do not suggest themselves, and now and then a sacrifice |
| Universal | Does what the position asks for: attacks where there is a target, waits where there is none |
| Endgame specialist | Exchanges pieces, makes passed pawns and heads for endings that are easy to handle |
| Attacking | Everything at the king, and material for it if need be |
| Counterattacking | Stays safe, lets the opponent come and looks for the moment to strike back |
| Practical | Sets problems, with positions in which the opponent has few good answers |

Every style is a profile of eleven parts. **Personality in detail** shows them, and you can change each one. Your changes stay with this style and this engine until you choose **Restore the profile**.

| Part | Above zero | Below zero |
| --- | --- | --- |
| King attack | Danger to the opponent's king | Leaves it in peace |
| King safety | Cover for its own king | Takes chances with it |
| Piece activity | Freedom for its own pieces, space and threats | Cares less about them |
| Pawn structure | Sound pawns, and weak ones for the opponent | Puts up with weaknesses |
| Prophylaxis | Little freedom for the opponent's pieces | Lets them come |
| Complexity | Pieces and tension on the board | Welcomes exchanges |
| Sacrifices | Gives material for an attack and avoids quick draws | Holds on to material |
| Endgame play | Passed pawns and favorable endings | Thinks less of them |
| Originality | Good moves that do not suggest themselves | |
| Practical pressure | Positions in which the opponent has few good answers | |
| Adaptability | The position decides about all the other parts | |

A style is not free. At maximum strength Ruby Engine lost between about 15 and 80 rating points with one, in matches of 400 games each: least with Positional, most with Attacking, Creative and Tactical. At a rating it looks at more positions to make up for that, and there the styles tried were as strong as its plain play. So were those tried with Stockfish 19 at 1800 and with Maia-3 at 1500.

### Humanization

An engine plays every position with the same care. People do not: they have better and worse phases, compare moves roughly, know some positions by heart and overlook something now and then. **Humanization** gives an engine such habits. The degrees **Minimal**, **Subtle**, **Natural**, **Moderate** and **Strong** are sets of ten of them. Change one under **Habits in detail** and you have a mix of your own, **Custom**.

| Habit | Effect |
| --- | --- |
| Move imperfection | How roughly moves are compared, so that the best one is not always found |
| Thinking time variation | More calculation for hard moves and less for easy ones |
| Consistency | How steadily strength and style are kept up during a game |
| Risk tolerance | Below 50 clear positions are preferred, above it sharp and uncertain ones |
| Mistake frequency | On how many of a hundred moves something is overlooked, up to 25 |
| Blunder prevention | How little a move may cost at the most. At 0 anything goes. |
| Opening familiarity | How much surer openings are played than the rest of the game |
| Endgame precision | At 50 endgames are played as well as the rest, above it better and below it worse |
| Tactical awareness | How well decisive moments are noticed. The more, the less the other habits show in them. |
| Performance variation | How much better some kinds of positions are played than others. Which ones changes with every match. |

The three engines get there in different ways:

- **Ruby Engine** has these habits built in. They decide how many positions it looks at for a move and how exactly it compares the best ones.
- **Stockfish 19** keeps its search. At a rating or a lower skill level, Ruby sets this strength anew for each position and Stockfish picks the move, as always. At maximum strength, Ruby compares the moves Stockfish has found as roughly as a person would.
- **Maia-3** already errs as people do. Ruby lets it be a slightly stronger or weaker person from position to position, and has it draw more or less freely from the moves these people play. **Blunder prevention** keeps what it draws about as good, or as bad, as the move most of them play.

A rating keeps its meaning. Ruby gives the engines a little more strength for what the habits cost, and in matches of 200 to 400 games at ratings between 1500 and 2700, **Natural** and **Strong** made none of the three measurably stronger or weaker. Close to its highest rating of 2600, Maia-3 has nothing more to give, so there the habits do cost something.

At maximum strength nothing makes up for the habits. These are the rating points they cost:

| At maximum strength | Minimal | Natural | Strong |
| --- | --- | --- | --- |
| Ruby Engine, 4,000 positions per move, 400 games each | 45 | 194 | 433 |
| Stockfish 19, depth 8, 200 games each | 19 | 109 | 387 |

Thinking time variation is real calculation and has nothing to do with the countdown below. It does not exist for Maia-3, which takes one look at each position. For Stockfish it applies only at maximum strength or at a skill level, because at a rating Stockfish calculates to a fixed depth.

### Personality variation

With **Personality variation** an engine comes back as a slightly different player: a little bolder or calmer, more tactical or more positional, fonder of the middlegame or of endgames. The parts of its style and its risk tolerance shift together, so that each player makes sense as a whole. The rating and your own settings stay as they are.

- **Low, Moderate, High** or **Custom** decide how large the shifts are.
- The personality can change after every match, after 2, 3 or 5 matches, or at random intervals. It never changes during a match. A match begins when a new game appears on the board.
- **Seed** makes it repeatable. The same number brings the same personalities in the same order.
- **In this match** shows how the current personality differs from your settings. The Advisor page shows it as well.

### The countdown before a move

**Count down for each move** gives every recommendation a few seconds. The countdown is only for show. The engine starts at once, calculates exactly as it would without it and knows nothing of it. **Display** decides what you see meanwhile:

- **Delayed** hides the moves until the countdown reaches zero. The move that appears is the one the engine had chosen. If it is still calculating by then, you see its moves as you would without a countdown.
- **Immediate** shows the moves as soon as the engine has them. A small countdown follows the number and the evaluation of each move, for example `1 63% 5s`, on your screen as well as on the board of the Advisor page. It disappears at zero. If you compare several moves, each has a countdown of its own. New evaluations change the numbers and the order, but not the time that is left.

**Recommended move delay** is the number of seconds that suits the engine, its rating, its humanization and the time it really needs. You can keep to it, choose another pace from **Instant** to **Slow**, or set the seconds yourself. In automatic mode each position gets a delay of its own: longer where there is much to calculate, shorter in the opening and where the move suggests itself. With **Immediate** display the moves of a position differ as well: one that is hard to see gets longer than an obvious one. With humanization, no two delays are quite the same. The shortest and the longest delay limit all of this, and **Restore** goes back to the recommendation.

The Advisor page tells the two times apart: **Calculated** is the time the engine worked, and the countdown is the time you wait. With **Delayed** display, **Show now** skips the countdown for the current move.

### How the settings change the play

| Setting | Ruby Engine | Stockfish 19 | Maia-3 |
| --- | --- | --- | --- |
| Playing strength | Fewer positions, random misjudgments | Lower depth, weaker picks | Predicts players of that rating |
| Playstyle | Changes the evaluation during the search | Chooses among nearly equal moves | Chooses among nearly equal moves |
| Humanization | Built into the engine | Strength set for each position. At the maximum, chooses among its moves. | A person of a slightly different rating for each position |
| Personality variation | Shifts the style | Shifts the style | Shifts the style |
| Countdown | Only for show | Only for show | Only for show |
| Vary the opening | Ruby's opening book | Ruby's opening book | Plays openings as often as people do |
| Tactical vision | Built into the search | Added by Ruby | Not available |
| Time, depth, memory | Yes | Yes | Not needed |

**Strength** has the largest effect by far.

**Tactical vision** is a harsh limit. With a vision of five moves Ruby Engine lost about 160 rating points in tests, and with three about 600.

**Depth and time** work together, and whichever limit is reached first ends the search. More time finds deeper ideas, but each further step takes longer than the one before.

### Preferences between moves

Style, explainable moves and simple wins decide only between moves that are nearly as good. This is the most they may cost compared with the best move:

| Preference | What Ruby prefers | Largest cost |
| --- | --- | --- |
| Playstyle | What the [profile](#playstyles) asks for | 0.30 pawns |
| Explainable moves | Developing, castling and recapturing over quiet retreats and long forcing lines | 0.20 to 0.40 pawns |
| Prefer simple wins | Trades and safe moves, once the position is winning by at least 2.5 pawns | 0.40 to 1.50 pawns |
| Vary the opening | A move from the opening book | 0.60 pawns |

In Ruby Engine the style works inside the search instead of through this limit. With Maia-3, which has no evaluation in pawns, the limits are applied to the likelihood of the moves and the expected result. There a style also looks no further than the first exchanges, because more foresight would lift Maia-3 above its rating. That leaves it about one move in ten to change. What humanization may cost is set separately, with **Blunder prevention**.

## Configuration and settings

All settings take effect at once and are saved automatically. **Restore defaults** on the Settings page resets everything, including the settings of all engines. Saved configurations are not touched.

### General settings

<details open>
<summary><b>General, advisor and capture</b></summary>
<br>

| Setting | Default | Effect |
| --- | --- | --- |
| Start detection when Ruby opens | Off | Begins to look for boards right after the start |
| Keep Ruby above other windows | Off | The window stays in front |
| Hide to system tray | On | Closing or minimizing keeps Ruby running next to the clock |
| Show notifications | On | Short messages in the corner of the window. Failures are always shown. |
| Reduce motion | Off | Turns off animations |
| Recommend moves | On | Turns the advisor on or off |
| Engine | Ruby Engine | Which engine finds the moves |
| Show them on the board | On | Draws the moves as arrows on your screen |
| Compare several moves | On | Shows more than the best move (MultiPV) |
| Number of moves | 3 | 1 to 5 |
| Display | Primary display | The display Ruby captures |
| Update limit | 60 per second | 5 to 60. Lower limits use less processor time. |

</details>

<details>
<summary><b>Detection, performance and overlay</b></summary>
<br>

| Setting | Default | Effect |
| --- | --- | --- |
| Accept a board from | 70% | 70 to 95%. Raise it if Ruby reports boards that are not there. |
| Flag squares below | 90% | 75 to 99%. Squares read with less confidence are outlined. |
| Side at the bottom | Detect | Detect, White or Black |
| Look for new boards every | 1.0 s | 0.5 to 5 seconds. Known boards are followed on every update anyway. |
| Give other apps priority | Off | Detection slows down when the processor is busy |
| Show the overlay | Off | Marks detected boards on your display |
| Outline | Corners | Corners or a full frame |
| Show board number and match | On | A small label above the board |
| Mark the pieces | On | Outlines White's pieces in blue and Black's in amber |
| Hide opponent's pieces | Off | Marks only the pieces of the side at the bottom |
| Opacity | 90% | 30 to 100% |
| Streamer Mode | Off | Keeps the overlay out of screenshots, recordings and screen sharing |

</details>

### Engine settings

Each engine has its own set.

<details open>
<summary><b>All engines</b></summary>
<br>

| Setting | Default | Range |
| --- | --- | --- |
| Playing strength | Maximum. Maia-3: 1500 | See [the table above](#ratings-are-targets-not-guarantees) |
| Playstyle | Off | Off, or one of [twelve](#playstyles) |
| Personality in detail | As the style has it | Eight parts from -100 to 100, three from 0 to 100 |
| Humanization | Off | Off, Minimal, Subtle, Natural, Moderate, Strong, Custom |
| Habits in detail | As the degree has it | 0 to 100, mistake frequency 0 to 25%. Maia-3 has no thinking time variation. |
| Personality variation | Off | Off, Low (30%), Moderate (60%), High (100%), Custom (5 to 100%) |
| Changes | Every match | Every match, every 2, 3 or 5 matches, at random intervals |
| Seed | Drawn at random | 1 to 999999 |
| Count down for each move | Off | On or off |
| Display | Delayed | Delayed or Immediate |
| Length | Automatic | Automatic, or 1 to 60 seconds |
| Pace | Natural | Instant, Fast, Natural, Deliberate, Slow |
| Shortest and longest delay | 1 s and 30 s | 0 to 60 and 1 to 60 seconds |
| Vary the opening | Off | On or off |
| Variety | 50% | 10 to 100%. A little keeps to the main lines, 100% uses everything the book knows. |
| Explainable moves | Off | On or off |
| Prefer simple wins | Off | On or off |
| Processor threads | Automatic | Automatic uses half of the processor threads, at most 8 |

</details>

<details>
<summary><b>Ruby Engine and Stockfish 19</b></summary>
<br>

| Setting | Default | Range |
| --- | --- | --- |
| Tactical vision | No limit | 1 to 8 moves, or no limit |
| Time per position | 10 s | 1 to 60 seconds, or no limit |
| Depth limit | None | Up to 40 half-moves |
| Memory for positions | Automatic | 16 to 1024 MB. Automatic uses 32 MB per thread and at most a sixteenth of your memory. |
| Skill level (Stockfish only) | 20 | 0 to 20. Applies while the strength is at maximum. |

</details>

<details>
<summary><b>Maia-3</b></summary>
<br>

| Setting | Default | Range |
| --- | --- | --- |
| Model | 23M | 5M, 23M, 79M |
| Opponent's rating | Same as its own | 600 to 2600 |
| Randomness | 0 | 0 to 1.5. At 0 the likeliest move is always recommended, at 1 every move as often as people play it. |
| Leave out unlikely moves | All moves | 50 to 100%. Has an effect only while moves are drawn at random. |
| Look at the last moves | On | Lets the model see how the position came about |
| Calculate on | Automatic | Automatic, Processor or Graphics. Automatic uses a graphics card with at least 1 GB of its own memory, otherwise the processor. |

</details>

### Configuration files

A configuration is a small JSON file. This one makes Ruby Engine play tactically at about 1800, with more sacrifices than the style has by itself, natural humanization, a new personality every three matches and a short countdown beside each move:

```json
{
    "engine": "ruby",
    "format": "ruby-engine-config",
    "settings": {
        "countdown": true,
        "countdownDisplay": "immediate",
        "humanization": "natural",
        "pace": "fast",
        "profiles": {
            "tactical": {
                "sacrifices": 60
            }
        },
        "rating": 1800,
        "style": "tactical",
        "variation": "low",
        "variationEvery": 3
    },
    "version": 2
}
```

`engine` is `ruby`, `stockfish-19` or `maia-3`. A `0` stands for maximum, automatic or no limit, depending on the setting. `profiles` holds the parts you have changed, style by style. Settings that are left out get their default, and the files Ruby writes contain all of them. Ruby checks every value when it loads a file and tells you what is wrong with it. Files of version 1, from before there was humanization, still work.

### Where Ruby keeps its data

| Data | Place |
| --- | --- |
| Settings | Registry, `HKEY_CURRENT_USER\Software\Ruby\Ruby` |
| Saved configurations | `%APPDATA%\Ruby\Ruby\configs`, one folder for each engine |

## Building from source

Ruby is a native C++ program built with CMake and Visual Studio. The instructions below were checked on Windows 11 with a clean copy of the sources and the versions listed here.

### What you need

| Tool | Version used | Notes |
| --- | --- | --- |
| [Visual Studio](https://visualstudio.microsoft.com/) | 2026 Community | With the workload **Desktop development with C++**, which includes the Windows SDK |
| [CMake](https://cmake.org/download/) | 4.5.1 | 4.2 or later for Visual Studio 2026. Add it to the `PATH` during the installation. |
| [Qt](https://www.qt.io/download-qt-installer) | 6.12.1 | The component **MSVC 2022 64-bit**, installed to `C:\Qt` |
| [Git](https://git-scm.com/) | Any recent version | To get the sources |

Plan for about 1 GB of downloads and 5 GB of disk space for sources, packages and build files, in addition to the tools themselves.

### Get the sources

```powershell
git clone https://github.com/woahwoahwoahwoahwoahwoah/ruby.git
```

```powershell
cd ruby
```

All commands below are run from this folder.

### Download the libraries

This script downloads OpenCV 4.12.0 and ONNX Runtime 1.23.2 (about 310 MB) into `c\.deps`, checks them against known checksums and unpacks them. It installs nothing on your system.

```powershell
powershell -ExecutionPolicy Bypass -File c\tools\dependencies.ps1
```

### Configure

```powershell
cmake -S . -B build
```

The first run also downloads Stockfish 19, the three Maia-3 models and the DirectML build of ONNX Runtime into `.deps` (about 730 MB). Every file is checked against its checksum and is not downloaded again.

If Qt is installed somewhere else, say where:

```powershell
cmake -S . -B build -DCMAKE_PREFIX_PATH=D:/Qt/6.12.1/msvc2022_64
```

### Build

```powershell
cmake --build build --config Release
```

The finished app is in `build\Release`. The build puts everything Ruby needs beside it, so you can start it directly:

```powershell
.\build\Release\Ruby.exe
```

### Package a release

```powershell
cpack --config build\CPackConfig.cmake -C Release
```

This writes `build\package\Ruby-1.0.0-windows-x64.zip`, the file that goes on the Releases page.

### What the build produces

| Place | Content |
| --- | --- |
| `build\Release` | The complete app, ready to run |
| `build\package` | The ZIP file made by CPack |
| `build\lib` | Static libraries used while linking |
| `.deps`, `c\.deps` | Downloaded packages. Keep them to avoid downloading again. |

The release holds 71 files in 6 folders. `Ruby.exe` contains the interface, the artwork and the QML modules it uses. The libraries are in `runtime`, declared to Windows as a private side-by-side assembly in `runtime.manifest`. Windows therefore loads them from there directly, with no launcher and nothing to unpack at the start. CMake writes the manifest during the build, so there is no list to maintain by hand.

### Build options

| Option | Default | Meaning |
| --- | --- | --- |
| `CMAKE_PREFIX_PATH` | `C:/Qt/6.12.1/msvc2022_64` | Where Qt is installed |
| `RUBY_TESTS` | `OFF` | Also builds `advisor_check`, the tests for everything behind the advisor |
| `OpenCV_DIR` | `c/.deps/opencv/build/x64/vc16/lib` | Another OpenCV 4.12 |
| `RUBY_ORT_DIR` | `c/.deps/ort` | Another unpacked ONNX Runtime package |
| `RUBY_DEPS_DIR` | `.deps` | Where the engines and models are downloaded to |

### Run the tests

```powershell
cmake -S . -B build -DRUBY_TESTS=ON
```

```powershell
cmake --build build --config Release --target advisor_check
```

```powershell
$env:PATH = "C:\Qt\6.12.1\msvc2022_64\bin;$env:PATH"; .\build\Release\advisor_check.exe
```

The three parts of the project can also be built and tested on their own. Their documents explain how: [Ruby Engine](ruby_engine/README.md), [board detection](c/README.md) and [Maia-3](maia/README.md).

### When the build fails

<details>
<summary><b>CMake does not find Qt 6</b></summary>
<br>

Check that the component **MSVC 2022 64-bit** is installed. The MinGW version does not work. If Qt is not in `C:\Qt\6.12.1`, pass its folder with `-DCMAKE_PREFIX_PATH` as shown above.

</details>

<details>
<summary><b>CMake does not find OpenCV</b></summary>
<br>

Run `c\tools\dependencies.ps1` before you configure. If it was interrupted, delete the incomplete file in `c\.deps` and run it again.

</details>

<details>
<summary><b>CMake picks Ninja or GCC instead of Visual Studio</b></summary>
<br>

This happens when a different CMake, for example the one from MSYS2, comes first in the `PATH`. Delete the `build` folder and name the generator:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
```

</details>

<details>
<summary><b>A download fails or has the wrong checksum</b></summary>
<br>

Run the same command again. Files that are already complete are kept. Behind a proxy or a strict firewall you can download the files with a browser and put them into `.deps` under the names used in `CMakeLists.txt`.

</details>

<details>
<summary><b>"The redistributable libraries of Visual C++ were not found"</b></summary>
<br>

Open the Visual Studio Installer, choose **Modify** and make sure that the workload **Desktop development with C++** is installed completely, including the redistributable files.

</details>

<details>
<summary><b>The linker cannot write Ruby.exe</b></summary>
<br>

Ruby is still running, most likely next to the clock. Right-click its icon, choose **Exit** and build again.

</details>

## Frequently asked questions

<details>
<summary><b>Ruby does not start. What now?</b></summary>
<br>

Make sure the ZIP file was extracted completely and `Ruby.exe` is next to the folders `engines` and `runtime`. If nothing seems to happen, Ruby may already be running. A second start only opens the window of the first, so look for the ruby next to the clock. On an N edition of Windows, install the Media Feature Pack.

</details>

<details>
<summary><b>Why is my board not detected?</b></summary>
<br>

The board must be on the display chosen in the settings, mostly uncovered and at least about 240 pixels wide. It has to be a flat board with alternating light and dark squares. Photos of real boards and three-dimensional views are not supported. Boards that span two displays may be missed.

</details>

<details>
<summary><b>Why are some pieces read incorrectly?</b></summary>
<br>

Unusual piece designs, low contrast and very small boards are harder to read. Enlarge the board or choose a common piece set. The **Pieces** page shows which squares are uncertain. If squares are too uncertain when a new position appears, Ruby names them and gives no advice, so that you do not get an analysis of the wrong position.

</details>

<details>
<summary><b>The engine does not respond. Is that normal?</b></summary>
<br>

After the time limit the engine rests until the position changes, and the Advisor page says that it has finished. With a rating below maximum or with humanization, the move of Ruby Engine and Stockfish 19 appears only at the end of the search. A countdown with **Delayed** display holds every move back a little longer. If the page reports a failure, choose **Try again** and look at the **Activity** page for the reason.

</details>

<details>
<summary><b>Stockfish or Maia-3 does not load. Why?</b></summary>
<br>

Usually a file is missing from the `engines` folder, often because a virus scanner removed it or the extraction was incomplete. Extract the ZIP file again. Maia-3 also needs its models in `engines\models`. If the largest model does not run on your computer, choose 23M or 5M.

</details>

<details>
<summary><b>Why does Ruby use so much of my processor?</b></summary>
<br>

A calculating engine uses all the threads it is given until its time is up. To lower the load, reduce **Processor threads** or **Time per position** on the Engine page. In the settings, a lower **Update limit** and **Give other apps priority** make detection more modest.

</details>

<details>
<summary><b>Do I need a graphics card or an internet connection?</b></summary>
<br>

Neither. All three engines run on the processor, and Ruby works offline. A graphics card with its own memory can speed up Maia-3.

</details>

<details>
<summary><b>Can Ruby play the moves for me?</b></summary>
<br>

No. It has no function that clicks, drags or types.

</details>

<details>
<summary><b>Files are missing after an update. How do I repair Ruby?</b></summary>
<br>

Exit Ruby, delete its folder and extract the ZIP file again. Your settings and configurations are stored elsewhere and are not lost. See [Updating and removing Ruby](#updating-and-removing-ruby).

</details>

<details>
<summary><b>How do I build Ruby myself?</b></summary>
<br>

You need Visual Studio, CMake and Qt, and then a handful of commands. [Building from source](#building-from-source) explains each step.

</details>

## Troubleshooting

Start with the headline on the Advisor page and the entries on the **Activity** page. They say what Ruby is waiting for or what went wrong.

### Detection

| Message or symptom | Cause | Solution |
| --- | --- | --- |
| "No board on screen" | No board was found on the captured display | Check the preview on the **Detection** page. If it shows the wrong display, choose another one. Enlarge the board or uncover it, then choose **Rescan**. |
| Boards are reported that do not exist | Something on the screen resembles a chessboard | Raise **Accept a board from** |
| "Position unclear" | Squares were hard to read, or the position is not possible | The message names the squares. Enlarge the board or move windows away from it. |
| "Which side is at the bottom?" | Too few pieces are left to tell | Choose White or Black, or fix the side in the settings |
| "Whose move is it?" | The board does not show the last move | Choose the side to move, or play on. The next move settles it. |
| "Screen capture interrupted" | Windows took the display away for a moment, for example at the lock screen or a change of resolution | Ruby tries again every second. If the message stays, close other programs that capture the screen. |
| "The recognition model chess-tiles-v2.onnx is missing" | The `runtime` folder is incomplete | Extract the ZIP file again |

### Engines

| Message or symptom | Cause | Solution |
| --- | --- | --- |
| "... is missing" | The program is no longer in `engines` | Restore it from the quarantine of your virus scanner, or extract the ZIP file again |
| "Ruby Engine stopped unexpectedly", again and again | The processor may lack AVX2 or BMI2 | Use Stockfish 19, which also runs on older processors |
| "... stopped answering" | The computer is overloaded, or a virus scanner is checking the program | Wait for the scan to finish and choose **Try again**. Use fewer threads. |
| "Maia-3 cannot play" | The chosen model is missing or could not be loaded | Check `engines\models`, or choose a smaller model |
| A notice that the graphics card is not used | No suitable card was found, or its driver refused the model | Maia-3 goes on with the processor. Update the graphics driver or set **Calculate on** to **Processor**. |
| Moves differ from what you expect | A rating, a style, humanization or another preference is active | Choose **Restore defaults** on the Engine page |
| A move appears although the engine has long finished | The countdown is on | Choose **Show now**. On the Engine page you can also set **Display** to **Immediate** or turn off **Count down for each move**. |

### Overlay and performance

| Message or symptom | Cause | Solution |
| --- | --- | --- |
| No arrows on the board | The arrows are turned off, or there is no advice at the moment | Turn on **Show on the board** and check the Advisor page |
| The overlay does not appear over a game in full screen | Programs in exclusive full screen cover all other windows | Use windowed or borderless mode |
| "Streamer Mode is not working" | Windows did not accept the request | The overlay is visible in captures. The mode needs Windows 10 version 2004 or later. |
| The computer becomes slow | The engine and detection compete with other programs | Lower **Processor threads**, **Time per position** and **Update limit**, and turn on **Give other apps priority** |

If none of this helps, open an [issue](https://github.com/woahwoahwoahwoahwoahwoah/ruby/issues) and include your Windows version, what you did, what happened and the relevant entries from the Activity page. A picture of the board helps with detection problems. Check that nothing private is visible in it.

## Project structure

```text
ruby/
├── src/                the app in C++: detection session, game tracking, advisor, engine processes, windows
├── qml/                the interface in Qt Quick
│   ├── pages/          one file for each page
│   ├── parts/          larger building blocks such as the board, the overlay and the move list
│   └── controls/       buttons, switches, sliders and other basic elements
├── assets/             logo, icon, piece artwork, screenshots
├── c/                  the detection engine: capture, board detection, piece recognition
│   ├── src/  tests/    source code, test images and test programs
│   └── tools/          the script that downloads OpenCV and ONNX Runtime
├── ruby_engine/        Ruby Engine, a UCI engine without dependencies
│   ├── src/            board, search, evaluation, neural network, opening book, endgame tables, UCI
│   ├── books/          the opening book and the lines it is made from
│   ├── networks/       the neural network that is built into the engine
│   └── tests/  tools/  benchmarks/
├── maia/               the program that plays with the Maia-3 models
├── tests/              tests for everything behind the advisor
├── tools/              scripts that draw the logo and the pieces
├── CMakeLists.txt      the build, the layout of the release and the package
├── LICENSE             the GNU General Public License, version 3
└── THIRD-PARTY.txt     notices that are passed on with every release
```

The most important files in `src/`:

| File | Task |
| --- | --- |
| `Detector`, `Session` | Run detection and turn its results into boards, positions and events |
| `Chess`, `GameTracker` | The rules, and the way from pictures to a game |
| `Advisor` | Decides when to ask the engine and what to show |
| `Engines`, `UciEngine` | The three engines, their options, and the process that is running |
| `Persona`, `Moment` | Whom an engine plays as in this match, and what that means for a position |
| `MoveTiming` | The countdowns of the moves |
| `MoveChooser` | Opening book, styles and other preferences |
| `EngineConfig`, `ConfigStore` | Configurations as JSON files |

The detection engine began as a program of its own called BoardSight and can still be built that way. It has its own [documentation](c/README.md) and [test results](c/TESTING.md).

## Dependencies and credits

### Engines and models

| Component | By | License | Use in Ruby |
| --- | --- | --- | --- |
| [Stockfish 19](https://github.com/official-stockfish/Stockfish/releases/tag/sf_19) | [The Stockfish developers](https://stockfishchess.org) | GPL-3.0 | Included unchanged as a separate program, together with its source code |
| [Maia-3 models](https://huggingface.co/UofTCSSLab) | [CSSLab, University of Toronto](https://github.com/CSSLab/maia3) | AGPL-3.0 | Included unchanged. Described in the paper [Chessformer](https://arxiv.org/abs/2605.19091). |
| [chess-tiles-v2](https://github.com/scoriiu/fenshot) | Danubian Research AG (Fenshot) | MIT | Recognizes the pieces |

### Libraries

| Library | Version | License | Use in Ruby |
| --- | --- | --- | --- |
| [Qt](https://www.qt.io) | 6.12.1 | LGPL-3.0 | Interface, processes, settings |
| [OpenCV](https://opencv.org) | 4.12.0 | Apache-2.0 | Image processing in board detection |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) | 1.23.2 and 1.23.0 | MIT | Runs the piece recognition (1.23.2) and Maia-3 (1.23.0, DirectML build) |
| [DirectML](https://github.com/microsoft/DirectML) | 1.15.4 | Microsoft license terms | Lets Maia-3 use a graphics card |
| Microsoft Visual C++ runtime | From Visual Studio | Visual Studio license terms | Needed by `Ruby.exe`, its libraries and the Maia-3 program |

### Developed for Ruby

The app and its interface, the detection engine in `c/`, Ruby Engine with its neural network, evaluation and opening book in `ruby_engine/`, the Maia-3 program in `maia/`, and the logo and piece artwork.

Thanks to everyone who works on Stockfish, to the CSSLab for publishing its models, and to the authors of Fenshot, Qt, OpenCV and ONNX Runtime. Ruby is not affiliated with any of them.

## License

Ruby is free software. You may use, study, share and change it under the terms of the GNU General Public License, version 3. If you pass on Ruby or a program based on it, you must do so under the same license and make the source code available.

These terms apply to the individual parts:

| Part | Terms |
| --- | --- |
| The app, the detection engine and Ruby Engine | [GNU General Public License 3.0](LICENSE) |
| `maia/` and the Maia-3 models | [GNU Affero General Public License 3.0](maia/LICENSE.txt) |
| Stockfish 19 | GNU General Public License 3.0 |
| Qt, OpenCV, ONNX Runtime, DirectML, Fenshot | Their own licenses, listed [above](#libraries) |

Stockfish and the Maia-3 program run as separate processes and communicate with Ruby over UCI. When you pass on a release, keep the `licenses` folder. It holds the texts of all licenses, the notices and the source code of Stockfish and the Maia-3 program, which their licenses require. [THIRD-PARTY.txt](THIRD-PARTY.txt) has the details. The Qt libraries in `runtime` can be replaced by other builds of the same version, as the LGPL asks.

None of these components comes with a warranty.

## Contributing

Bug reports, ideas and corrections are welcome in the [issues](https://github.com/woahwoahwoahwoahwoahwoah/ruby/issues). For larger changes, please open an issue first to avoid double work. Contributions come under the license of the part they change.

If you send a pull request:

- Keep it to one topic and leave unrelated code as it is.
- Follow the style of the surrounding code: C++20, short functions, and names that explain the code. The source files contain no comments.
- Build without new compiler warnings and run `advisor_check` if you touch anything behind the advisor.
- Changes to the search or evaluation of Ruby Engine need a match that shows their effect. [ruby_engine/README.md](ruby_engine/README.md#testing) describes the tools for it.
- Changes to detection should pass the regression tests in [c/README.md](c/README.md#build-from-the-source-folder). New test images must not show private content.

## Support and links

| Topic | Where to look |
| --- | --- |
| Downloads | [Releases](https://github.com/woahwoahwoahwoahwoahwoah/ruby/releases) |
| Problems and suggestions | [Issues](https://github.com/woahwoahwoahwoahwoahwoah/ruby/issues) |
| Ruby Engine: options, measurements, tuning | [ruby_engine/README.md](ruby_engine/README.md) |
| Board detection: method, limits, test results | [c/README.md](c/README.md), [c/TESTING.md](c/TESTING.md) |
| Maia-3 program | [maia/README.md](maia/README.md) |
| Third-party notices | [THIRD-PARTY.txt](THIRD-PARTY.txt) |

<div align="center">
<br>
<img src="assets/ruby-small.svg" alt="" width="32">
</div>
