# Ruby

A UCI chess engine in C++20 with no dependencies beyond the standard library. It plays through any
UCI interface, or as a library that takes a position and returns a move.

## Building

CMake 3.21+ and a C++20 compiler. GCC (MSYS2 UCRT64) and Visual C++ are both tested on Windows x64.

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The result is `build/bin/ruby.exe`, a single file with the neural network inside. It can be copied
and renamed freely. `ruby.bin`, the opening book, is copied next to it and is optional.

| CMake option | Default | Meaning |
| --- | --- | --- |
| `RUBY_ARCH` | `native` | `native`, `avx2`, `sse42` or `generic`; use `avx2` or lower to share the program |
| `RUBY_NETWORK` | `networks/ruby.nnue` | Network to embed; empty for none |
| `RUBY_LTO` | `ON` | Link-time optimisation in Release builds |
| `RUBY_STATIC` | `ON` | Link the runtime libraries statically |
| `RUBY_BUILD_TESTS`, `RUBY_BUILD_TOOLS` | `ON` | Build the tests and the tools; `OFF` within another project |

## Playing

Add `ruby.exe` as a UCI engine in the interface of your choice. It understands `uci`, `isready`,
`ucinewgame`, `position`, `go`, `stop`, `ponderhit`, `setoption`, `debug` and `quit`, with every
standard `go` parameter. `d`, `eval`, `bench [depth]` and `go perft N` are extras for the console.

| UCI option | Default | Meaning |
| --- | --- | --- |
| `Hash` | 64 | Hash table size in MB |
| `Threads` | 1 | Search threads, at most one per logical processor |
| `MultiPV` | 1 | Number of lines to report |
| `Move Overhead` | 20 | Milliseconds kept back per move for delays; longer ones are learnt during the game |
| `Ponder` | false | Tells the clock that pondering is available |
| `Use NNUE` | true | Use the neural network; false selects the handcrafted evaluation alone |
| `EvalFile` | `<embedded>` | Network file to use instead of the built-in one |
| `OwnBook` | false | Play from the opening book |
| `Book File` | `ruby.bin` | Any Polyglot book |
| `Book Depth` | 12 | Last full move the book is used for |
| `Book Variety` | 50 | 0 always plays the main move, 100 follows the book weights |
| `UCI_LimitStrength` | false | Play at the rating given by `UCI_Elo` instead of at full strength |
| `UCI_Elo` | 1500 | Rating to play at, 1000 to 3000 |
| `Playing Style` | None | One of twelve styles, or `None` for the plain evaluation |
| `King Attack` and ten more | 0 | Changes to the parts of the style, -200 to 200 |
| `Humanization` | Off | `Minimal`, `Subtle`, `Natural`, `Moderate` or `Strong` |
| `Move Imperfection` and nine more | 0 | Changes to the habits it consists of, -100 to 100 |
| `Personality Seed` | 0 | Repeats what is left to chance, 0 for something new in every game |
| `Mistake Chance` and six more | 0 | Mistakes on purpose, as often and as costly as set |
| `Fluid Humanization` and four more | 0 | Mistakes on purpose, weighed anew for every position, 0 to 100 |
| `Tactical Vision` | 0 | Full moves up to which captures, checks and sacrifices are seen, 0 for no limit |
| `SyzygyPath` | `<empty>` | Tablebase directories, separated by `;` (`:` outside Windows) |
| `SyzygyProbeDepth` | 1 | Least depth at which the largest tables are probed |
| `SyzygyProbeLimit` | 7 | Largest number of pieces to probe |
| `Syzygy50MoveRule` | true | Treat wins spoiled by the fifty-move rule as draws |
| `Clear Hash` | | Empties the hash table |

Missing or damaged books, networks and tablebases never stop the engine. It reports them in an
`info string` and plays on without them; a damaged tablebase is skipped once it is needed.

### Below full strength, with a style, human, short-sighted

**Rating.** `UCI_LimitStrength` holds the engine back in two ways. It looks at only so many positions
per move, from 60 at a rating of 1000 to 250,000 at 3000, and it misjudges each of its four best
moves by a random amount before it takes the one that looks best, by some 300 centipawns at 1000 and
by 4 at 3000. The steps in between were measured in matches against Stockfish 19 at the same
`UCI_Elo`. A rated search uses one thread, and limits given with `go` still apply.

**Style.** A style is a set of eleven parts, and the options with their names are added to it. Eight
of them weigh terms of the evaluation more or less than they are worth, in favour of the engine's own
side: `King Attack`, `King Safety`, `Piece Activity`, `Pawn Structure`, `Prophylaxis`, `Complexity`,
`Sacrifices` and `Endgame Play`. `Originality` and `Practical Pressure` are about the move itself:
the first prefers moves that do not suggest themselves, the second those that leave the opponent few
good answers, both by 30 centipawns at most. `Adaptability` lets the position shift all the others.
Without a style the engine is strongest. The reported score leaves the style out.

| Style | Attack | Safety | Activity | Structure | Prophylaxis | Complexity | Sacrifices | Endgames | Further |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `Balanced` | 25 | 25 | 25 | 20 | 10 | | | | |
| `Aggressive` | 45 | -25 | 70 | | | 20 | 20 | | |
| `Solid` | -30 | 60 | -15 | 30 | 15 | -20 | -30 | | |
| `Tactical` | 20 | | 60 | -10 | | 70 | 30 | -20 | Pressure 50 |
| `Positional` | -10 | 20 | 20 | 80 | 50 | -10 | -20 | 20 | |
| `Defensive` | -50 | 70 | -20 | 25 | 65 | -35 | -40 | | |
| `Creative` | 10 | | 25 | -10 | | 30 | 20 | | Originality 80, pressure 10 |
| `Universal` | | | | | | | | | Adaptability 100 |
| `Endgame Specialist` | -30 | | | 40 | 10 | -60 | -20 | 90 | |
| `Attacking` | 80 | -10 | 35 | | | 35 | 35 | -20 | Pressure 15 |
| `Counterattacking` | 20 | 50 | 10 | | -35 | 35 | | | Pressure 20, adaptability 40 |
| `Practical` | 10 | 15 | 25 | | 10 | 20 | | | Pressure 90, adaptability 30 |

**Humanization.** Ten habits make the engine play less like a machine, and `Humanization` sets all of
them at once. Again the options with their names are added.

| Habit | What it does |
| --- | --- |
| `Move Imperfection` | Compares the best moves roughly, the better it plays the less so |
| `Thinking Time Variation` | Spends more of its time, or at a rating more nodes, on hard positions and less on easy ones |
| `Consistency` | Below 100 the form drifts during a game, and with it the nodes and the exactness |
| `Risk Tolerance` | Shifts the style towards sharp positions above 50 and clear ones below |
| `Mistake Frequency` | Plays an inaccuracy on so many of a hundred moves, at most 25 |
| `Blunder Prevention` | Limits what a move may cost by all of this, to 40 centipawns at 100 and more at lower ratings. 0 allows anything. |
| `Opening Familiarity` | Plays openings with more nodes and more exactly |
| `Endgame Precision` | Plays endgames better above 50 and worse below |
| `Tactical Awareness` | Leaves the habits out where there is much to calculate or one move stands out |
| `Performance Variation` | Plays some kinds of positions better than others, new ones in every game |

Chance decides about form, inaccuracies and errors, and everything about it follows from
`Personality Seed` and the position. With the same seed the engine errs in the same way again. With
`UCI_LimitStrength` the engine looks at more nodes to make up for what its style and its habits cost,
so that the rating keeps its meaning. At full strength they cost what they cost. How much that is has
been [measured](#measurements).

**Mistakes on purpose.** Habits change how the engine plays. Mistakes on purpose are separate from them
and make it weaker, at a rating too. Before each search, chance decides whether this move is to be a
mistake, and like everything left to chance it follows from `Personality Seed` and the position. If so,
the engine searches 10 to 40 moves properly and plays one that costs what it should, preferably one that
suggests itself. If there is none, it plays the closest milder move, or else its usual one. At a rating it
finds its usual move first and keeps it if it is worse anyway, because a small mistake could otherwise
make a weak engine stronger. The proper search has a memory of its own then, so all other moves are the
same as if nothing were set.

| Option | Default | What it does |
| --- | --- | --- |
| `Mistake Chance` | 0 | How many of a hundred moves with a choice are to be mistakes |
| `Least Mistake`, `Greatest Mistake` | 60, 150 | What a mistake costs, in centipawns |
| `Inaccuracy Frequency` | 0 | On how many of a hundred other moves a slightly weaker one is played, from 10 centipawns up to the least mistake |
| `Blunder Chance` | 0 | How many of a hundred mistakes are blunders, which cost 200 centipawns or more and no less than the greatest mistake |
| `Maximum Loss` | 300 | No mistake costs more centipawns than this. 0 removes the limit. |
| `Mistake Protection` | 1 | 0 allows any move. 1 leaves no piece hanging and allows no mate in one. 2 is stricter and always plays the only good move. 3 also makes no mistakes in tense positions. |

`Fluid Humanization` sets an intensity instead, and the engine then decides for itself how likely a
mistake is and what it costs. Both rise in complicated positions, with a king in danger, after losing
material, while captures and checks follow each other, in decided games and in weaker spells. They fall
in the opening and in simple or calm positions. They also grow the lower `UCI_Elo` or the depth given
with `go` is, and a best move that stands out is found more often. In endgames they rise further at lower
ratings and fall at higher ones. `Mistake Chance`, `Inaccuracy Frequency`, `Blunder Chance` and
`Maximum Loss` are ignored then, while the least and the greatest mistake are the limits it keeps to and
the protection applies as usual.

| Option | Default | What it does |
| --- | --- | --- |
| `Fluid Adaptation` | 50 | How much the phase, the kings, the material and the course of the game count |
| `Fluid Complexity` | 50 | How much complicated positions count |
| `Fluid Least Chance`, `Fluid Greatest Chance` | 0, 40 | The chance of a mistake stays between these, in percent |

**Tactical vision.** Beyond the given number of moves the search overlooks captures, checks and
sacrifices, except for taking back, while quiet play is searched as deep as ever. Depth and vision
can therefore be limited independently of each other.

## Embedding the engine

`Engine` in [src/engine/engine.hpp](src/engine/engine.hpp) chooses moves and knows nothing about how
they are delivered; that belongs to the host program, which is also responsible for using only the
interfaces the other application offers and permits.

```cpp
#include "chess/notation.hpp"
#include "engine/engine.hpp"

ruby::Engine engine;
ruby::MoveRequest request;
request.fen = "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3";
request.moves = {"f1b5", "a7a6"};
request.limits.moveTime = 500;
request.allowedMoves = {};  // optional restriction, for example {"b5a4", "b5c6"}

std::string error;
const ruby::MoveDecision decision = engine.decide(request, &error);
const std::string move = ruby::to_uci(decision.move);
// also .ponder, .score, .depth, .nodes, .nodesPerSecond, .timeMs and .pv; no move means see error
```

In CMake, `add_subdirectory(ruby)` provides the target `ruby_core` to link against. `Engine::go` and
`Engine::stop` offer the same search asynchronously.

## Testing

```
ctest --test-dir build -j 4 --output-on-failure
```

The suite covers move counts against published perft results, generated moves, exchange evaluation
and incremental state against slow reference implementations, draw rules, mates and elementary
endings, network updates, the UCI protocol including stop and ponder, the book, and tablebase
decoding against positions solved by brute force. `ruby_tests <part of a name>` runs a selection.
With the environment variable `RUBY_SYZYGY` naming a directory of published Syzygy tables, for
example all tables with up to four pieces, these are checked as well.

`ruby bench` searches a fixed set of positions and prints the node count. The count is the same on
every machine and compiler, and only changes when the search or the evaluation does.

```
ruby_bench [all|perft|eval|search] [ms per position] [most threads]
ruby_suite tests/suites/tactics.epd movetime 1000
ruby_match old.exe new.exe games=2000 concurrency=2 openings=tests/suites/openings.epd tc=10+0.1 sprt=0,5
```

`ruby_match` plays any two UCI engines against each other, every opening twice with colours
reversed. It reports the Elo difference with its 95% interval, computed from game pairs, and stops
early when the sequential test (`sprt`) is decided. `delay=300` holds every move back for that many
milliseconds at its player's expense, as a slow interface would. An `A` or `B` after the name of a
limit or option applies it to one engine only, as in `nodesB=400000`. On a computer that is busy
with other work, limit the nodes instead of the time.

No change to the search or evaluation should be kept without such a match, at search lengths near
those of real games: margins tuned on 5,000-node searches gained 65 Elo at 8,000 nodes per move but
showed no gain at 100,000.

## Measurements

Intel Core i3-7100U (two cores, four logical processors, 2.4 GHz), GCC 16.2, `RUBY_ARCH=native`.
Matches use `tests/suites/openings.epd`, 16 MB of hash and no opening book. No game was lost on time,
with the runner's usual tolerance of 20 ms.

| Match | Clock | Games | Won, drawn, lost | Elo, 95% interval |
| --- | --- | --- | --- | --- |
| This version against the first complete one | 10 s + 0.1 s | 48 | 33, 10, 5 | +232 (+153 to +341) |
| Network against handcrafted evaluation alone | 2 s + 0.02 s | 160 | 50, 78, 32 | +39 (+4 to +76) |
| Two threads against one | 3 s + 0.03 s | 80 | 35, 36, 9 | +117 (+68 to +172) |
| Four threads against two | 3 s + 0.03 s | 80 | 24, 41, 15 | +39 (−14 to +95) |

| Rated opponent | Games | Won, drawn, lost | Score | Rating of Ruby, 95% interval |
| --- | --- | --- | --- | --- |
| Stockfish 19 limited to 3000 | 50 | 19, 19, 12 | 57% | 3049 (2991 to 3110) |
| Stockfish 19 limited to 2900 | 40 | 28, 5, 7 | 76% | 3103 (3010 to 3233) |

Together these give a rating of about 3060 (3015 to 3115) on Stockfish's `UCI_Elo` scale, which its
authors tied to the CCRL computer rating list; it is not a FIDE rating. The games had no clock. Ruby
searched 250,000 nodes per move, about a quarter of a second, with one thread and 32 MB of hash.
Stockfish searched 400,000 and 200,000, with which at least nine in ten of its searches reach the
depth at which these levels choose their move:

```
ruby_match ruby.exe stockfish.exe games=50 openings=tests/suites/openings.epd option=Hash:32
           nodesA=250000 nodesB=400000 optionB=UCI_LimitStrength:true optionB=UCI_Elo:3000
```

Held back by `UCI_LimitStrength`, with one thread and no clock, Stockfish reporting four lines:

| Ruby at | Stockfish 19 at | Games | Won, drawn, lost | Elo difference, 95% interval |
| --- | --- | --- | --- | --- |
| 1000 | 1320 | 100 | 20, 1, 79 | −235 (−319 to −171) |
| 1200 | 1320 | 100 | 41, 1, 58 | −60 (−133 to +9) |
| 1350 | 1350 | 100 | 40, 4, 56 | −56 (−124 to +8) |
| 1650 | 1650 | 100 | 44, 5, 51 | −24 (−87 to +37) |
| 1950 | 1950 | 100 | 63, 6, 31 | +115 (+49 to +191) |
| 2100 | 2100 | 100 | 47, 7, 46 | +3 (−56 to +63) |
| 2250 | 2250 | 100 | 47, 7, 46 | +3 (−60 to +67) |
| 2550 | 2550 | 100 | 47, 19, 34 | +45 (−12 to +105) |
| 2700 | 2700 | 100 | 40, 25, 35 | +17 (−38 to +73) |
| 3000 | 3000 | 60 | 13, 28, 19 | −35 (−96 to +24) |

At a rating, styles and human habits are meant to change how the engine plays and not how well. These
are Elo differences, with 95% intervals, against the engine without them at the same rating, in 400
games each at 1500 and 2100, 300 at 2400 and 200 at 2700:

| Setting | 1500 | 2100 | 2400 | 2700 |
| --- | --- | --- | --- | --- |
| Humanization `Natural` | −7 (−41 to +27) | +9 (−23 to +41) | +30 (−6 to +67) | |
| Humanization `Strong` | +16 (−18 to +50) | 0 (−35 to +35) | +20 (−19 to +59) | −10 (−50 to +28) |
| Style `Solid` | +17 (−16 to +51) | 0 (−30 to +30) | | |
| Style `Tactical` | +11 (−20 to +43) | +19 (−13 to +51) | | |
| Style `Attacking` | +18 (−17 to +54) | +17 (−16 to +51) | | |

At full strength nothing makes up for them. Against the plain engine, 4,000 nodes per move and 400
games each:

| Setting | Elo difference, 95% interval | In its games, compared with its opponent |
| --- | --- | --- |
| Style `Balanced` | −23 (−54 to +8) | A safer king and more pressure on the other one |
| Style `Aggressive` | −29 (−61 to +4) | More active pieces, weaker pawns, further behind in material |
| Style `Solid` | −28 (−60 to +4) | Better pawns and a safer king, less active pieces |
| Style `Tactical` | −78 (−113 to −44) | More active pieces, weaker pawns, further behind in material |
| Style `Positional` | −14 (−42 to +14) | Much better pawns, less behind in material |
| Style `Defensive` | −60 (−90 to −30) | More retreats, fewer sacrifices and checks, better pawns |
| Style `Creative` | −80 (−111 to −51) | More sacrifices, and moves that are 43% less obvious |
| Style `Universal` | −43 (−73 to −14) | A safer king and more pressure on the other one |
| Style `Endgame Specialist` | −24 (−55 to +6) | Better pawns, and queens off by move 30 in 68% of the games, with the other styles in 47% |
| Style `Attacking` | −81 (−114 to −50) | More pressure on the other king, more sacrifices, furthest behind in material |
| Style `Counterattacking` | −34 (−67 to −1) | A much safer king and yet more pressure on the other one |
| Style `Practical` | −61 (−93 to −31) | Replies that are 39% harder to find, further behind in material |
| Humanization `Minimal` | −45 (−76 to −14) | |
| Humanization `Natural` | −194 (−229 to −163) | |
| Humanization `Strong` | −433 (−496 to −386) | |

The last column goes by the terms of the engine's own evaluation from move 5 to 30 and names only
what differed by more than its 95% margin. How obvious moves and replies are comes from five moves in
each of 727 positions.

Mistakes on purpose against the same engine without them, with the other options at their defaults:

| Setting | Strength | Games | Elo difference, 95% interval | Mistakes and inaccuracies per 100 moves | Their mean loss in centipawns |
| --- | --- | --- | --- | --- | --- |
| `Mistake Chance` 25 | `UCI_Elo` 1800 | 120 | −241 (−339 to −168) | 17 | 88 |
| `Mistake Chance` 25 | Depth 9 | 60 | −398 (−613 to −295) | 18 | 86 |
| `Fluid Humanization` 55 | `UCI_Elo` 1200 | 120 | −187 (−260 to −126) | 21 | 89 |
| `Fluid Humanization` 55 | `UCI_Elo` 1800 | 120 | −101 (−169 to −41) | 16 | 67 |
| `Fluid Humanization` 55 | Depth 9 | 60 | −313 (−460 to −223) | 17 | 61 |

`Fluid Humanization` had mistakes from 20 to 220 centipawns and a greatest chance of 35, which the Ruby app
calls Balanced.

Tactical vision against the plain engine, 15,000 nodes per move:

| Setting | Games | Won, drawn, lost | Elo difference, 95% interval |
| --- | --- | --- | --- |
| `Tactical Vision` 5 | 100 | 12, 33, 55 | −160 (−215 to −111) |
| `Tactical Vision` 3 | 100 | 1, 4, 95 | −604 (−979 to −489) |
| `Tactical Vision` 2 | 100 | 0, 0, 100 | |

| Speed and tactics | Result |
| --- | --- |
| Search with 1, 2 and 4 threads | 0.99, 1.72 and 2.61 million nodes per second |
| Average depth after half a second, one thread | 22 |
| Perft | 158 to 203 million nodes per second |
| Handcrafted evaluation, network | 348 ns, 103 ns |
| `tactics.epd`, 1 s per position | 28 of 29 |
| `bratko_kopec.epd`, 1.5 s per position | 20 of 24 |

What these numbers do not show:

- Matches between versions of Ruby tend to exaggerate differences.
- The rating interval covers chance only. The rating also depends on how well Stockfish's levels are
  calibrated, which its authors did at two minutes plus one second. Longer searches have not been
  rated.
- Tablebase probing agrees with Stockfish 19 in 191,000 random positions with the published tables
  of up to four pieces, and 392 endings played against it with these tables ended as they should.
  Larger tables, and with them wins too long for the fifty-move rule, are untested.
- The protocol has been tested with scripts and the match runner, not with a graphical interface.
- Stockfish picks its move at a whole number of plies, so its levels rise in steps of about 100 Elo.
  1950 lies just below such a step, which explains most of the deviation there.
- How styles and habits do against people, or in longer searches, has not been measured.
- Everything was built and run on Windows only. The code for Linux and macOS is untested.

## Tuning and training

Both evaluations are fitted to games the engine plays against itself:

```
ruby_datagen selfplay games.bin 5000000 4 300
ruby_tune games.bin src/engine/eval_weights.hpp 1200000 40 4 0.5
ruby_datagen variations games.bin lines.bin 3000000 4 40
ruby_train lines.bin games.bin correction=1 scale=200 threads=4 out=networks/ruby.nnue
```

The first command records quiet positions with their search score and game result, the second fits
the handcrafted weights. The third adds cheaply scored side lines, the fourth trains the network.
`networks/ruby.nnue` is built into the engine; rebuild after replacing it. Networks without
`correction=1` replace the handcrafted evaluation and may have up to 512 hidden units and 32 king
buckets; the engine accepts both kinds through `EvalFile`.

The bundled network was trained on 15 million positions from more than 200,000 games, played by
three successive versions of Ruby at 300 nodes per move, and 3 million side lines. The bundled book
is `books/openings.txt` compiled with `ruby_book books/openings.txt books/ruby.bin`. Neither uses
games, networks or evaluations of other engines.

## Layout

| Path | Contents |
| --- | --- |
| `src/chess` | Board, Zobrist hashing, move generation and validation, FEN and move notation |
| `src/engine` | Search, move ordering, hash table, clock, handcrafted evaluation, styles and habits, engine interface |
| `src/neural` | Network format, inference and incremental accumulators |
| `src/endgame` | Endgame knowledge and Syzygy probing |
| `src/opening` | Polyglot book |
| `src/protocols` | UCI |
| `tests`, `benchmarks`, `tools` | Test suite, speed measurements, match runner, tuning and training |

**Move generation.** Bitboards with PEXT or magic slider attacks; legal moves are generated
directly, in stages.

**Search.** Iterative deepening principal variation search with aspiration windows, a lock-free hash
table, null move, reverse futility, razoring, ProbCut, late move reductions and pruning, SEE and
history pruning, singular extensions, check extensions, internal iterative reductions, quiescence
search and evaluation correction histories. Extra threads search the same tree and share only the
hash table (Lazy SMP).

**Evaluation.** The handcrafted part covers tapered material and piece-square values, pawn structure,
passed pawns, mobility, threats, king safety, space and endgame scaling. A small efficiently
updatable network (768 inputs per side, 128 hidden units, 8 output buckets) adds a correction learnt
from self-play. Endings with known results are evaluated by rule.
