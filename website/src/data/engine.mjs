export const levels = [
  [1000, 60, 300], [1200, 250, 138], [1500, 600, 45], [1800, 2200, 29],
  [2100, 3600, 28], [2400, 10000, 24], [2700, 30000, 14], [3000, 250000, 4],
]

export const cuts = [
  ['Null move', 'Let the opponent move twice. If the position is still too good to be allowed, a real move would be too, and the branch is done.', '4 half-moves shallower, plus a third of the depth, plus up to 5 more. From depth 16 a second search has to confirm it.'],
  ['Reverse futility', 'The evaluation is already so far above the bound that nothing within reach will change it.', 'Up to depth 10, with a margin of up to 75 centipawns per half-move'],
  ['Razoring', 'The position is so bad that only captures could save it, so only captures are looked at.', 'Below the bound by more than 230 centipawns plus 150 times the depth squared'],
  ['ProbCut', 'A good capture beats the bound by a wide margin in a shallower search. That is taken as proof.', 'From depth 5, margin 150 centipawns, search 4 half-moves shallower'],
  ['Late move pruning', 'Moves are sorted. After enough of them failed, the remaining quiet ones are skipped.', 'After 3 plus the depth squared, or half of that if the position isn\'t improving'],
  ['Exchange and history pruning', 'Skips captures that lose too much material and quiet moves that have failed again and again.', '80 centipawns per half-move for captures, less for quiet moves'],
  ['Late move reductions', 'Later moves are searched less deeply first and only get the full depth if they surprise.', 'Counted in 1/1024 of a half-move, from depth, position in the list and history'],
]
export const extras = [
  ['Singular extension', 'If one move is clearly better than all others, its line is searched deeper, because everything hangs on it.', 'From depth 5, up to 3 half-moves'],
  ['Check extension', 'Checks that don\'t lose material get one half-move more.', 'From depth 8'],
]

export const order = [
  ['The move from memory', 'What was best here in an earlier or shallower search. Often it is all that is needed.'],
  ['Good captures', 'Captures and promotions that don\'t lose material, the most valuable victims first.'],
  ['Two killer moves', 'Quiet moves that refuted something else just as far from the start.'],
  ['The counter move', 'The quiet move that last answered the opponent\'s previous move.'],
  ['Quiet moves', 'Sorted by experience from this search: by squares, by pawn structure, and by the moves played 1, 2, 3, 4 and 6 half-moves earlier.'],
  ['Losing captures', 'Last of all. Sometimes a sacrifice is right after all.'],
]

export const matches = [
  ['Ruby Engine against its first complete version', [
    ['Clock of 10 s + 0.1 s', 48, 232, 153, 341],
  ]],
  ['What the parts are worth', [
    ['Network, against the handcrafted evaluation alone', 160, 39, 4, 76],
    ['Two threads against one', 80, 117, 68, 172],
    ['Four threads against two', 80, 39, -14, 95],
  ]],
  ['Ratings, against Stockfish 19 at the same rating', [
    ['1350', 100, -56, -124, 8], ['1650', 100, -24, -87, 37], ['1950', 100, 115, 49, 191], ['2100', 100, 3, -56, 63],
    ['2250', 100, 3, -60, 67], ['2550', 100, 45, -12, 105], ['2700', 100, 17, -38, 73], ['3000', 60, -35, -96, 24],
  ]],
]

export const vision = [['5 moves', 100, -160, -215, -111], ['3 moves', 100, -604, -979, -489]]

export const sample = `#include "chess/notation.hpp"
#include "engine/engine.hpp"

ruby::Engine engine;
ruby::MoveRequest request;
request.fen = "rnbq1rk1/pppn1ppp/4p3/3pP3/1b1P4/2NB1N2/PPP2PPP/R1BQK2R w KQ - 5 7";
request.limits.moveTime = 500;

std::string error;
const ruby::MoveDecision decision = engine.decide(request, &error);
const std::string move = ruby::to_uci(decision.move);`
