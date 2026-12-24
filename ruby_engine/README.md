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
| `Playing Style` | Balanced | `Solid`, `Balanced` or `Aggressive` |
| `Tactical Vision` | 0 | Full moves up to which captures, checks and sacrifices are seen, 0 for no limit |
| `SyzygyPath` | `<empty>` | Tablebase directories, separated by `;` (`:` outside Windows) |
| `SyzygyProbeDepth` | 1 | Least depth at which the largest tables are probed |
| `SyzygyProbeLimit` | 7 | Largest number of pieces to probe |
| `Syzygy50MoveRule` | true | Treat wins spoiled by the fifty-move rule as draws |
| `Clear Hash` | | Empties the hash table |

Missing or damaged books, networks and tablebases never stop the engine. It reports them in an
`info string` and plays on without them; a damaged tablebase is skipped once it is needed.

### Below full strength, with a style, short-sighted

**Rating.** `UCI_LimitStrength` holds the engine back in two ways. It looks at only so many positions
per move, from 60 at a rating of 1000 to 250,000 at 3000, and it misjudges each of its four best
moves by a random amount before it takes the one that looks best, by some 300 centipawns at 1000 and
by 4 at 3000. The steps in between were measured in matches against Stockfish 19 at the same
`UCI_Elo`. A rated search uses one thread, and limits given with `go` still apply.

**Style.** `Solid` counts dangers to its own king and gaps in its cover for more than they are worth
and prefers pieces to come off, `Aggressive` counts attacks on the other king, active pieces and
pieces left on the board for more and its own king's safety for less. `Balanced` is the plain
evaluation, at which the engine is strongest. The style applies to the side to move; the reported
score leaves it out.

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

Styles and tactical vision against the plain engine, 15,000 nodes per move:

| Setting | Games | Won, drawn, lost | Elo difference, 95% interval |
| --- | --- | --- | --- |
| `Solid` | 200 | 53, 70, 77 | −42 (−81 to −4) |
| `Aggressive` | 200 | 69, 32, 99 | −53 (−95 to −12) |
| `Tactical Vision` 5 | 100 | 12, 33, 55 | −160 (−215 to −111) |
| `Tactical Vision` 3 | 100 | 1, 4, 95 | −604 (−979 to −489) |
| `Tactical Vision` 2 | 100 | 0, 0, 100 | |

Per position from move 8 to 35, the aggressive side had 15% (2% to 27%) more pieces bearing on the
other king than its opponent, and 8% (2% to 13%) fewer pawns in front of its own. The solid side had
10% (5% to 14%) more of these.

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
- Which of the two causes a deviation such as the one at 1950 is open. Stockfish picks its move at a
  whole number of plies, so its levels probably do not rise evenly either.
- How the styles do against people, or in longer searches, has not been measured.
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
| `src/engine` | Search, move ordering, hash table, clock, handcrafted evaluation, engine interface |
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
