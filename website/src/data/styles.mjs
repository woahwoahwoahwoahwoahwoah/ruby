export const parts = ['King attack', 'King safety', 'Piece activity', 'Pawn structure', 'Prophylaxis', 'Complexity', 'Sacrifices', 'Endgame play', 'Originality', 'Practical pressure', 'Adaptability']

export const french = 'rnbqkb1r/ppp2ppp/4pn2/3p4/3PP3/2N5/PPP2PPP/R1BQKBNR w KQkq - 2 4'

const bishop = { move: 'c1g5', san: 'Bg5' }, trade = { move: 'e4d5', san: 'exd5' }, push = { move: 'e4e5', san: 'e5' }

export const styles = [
  { name: 'No style', note: 'The plain evaluation, and the strongest setting. Everything below is measured against it.', profile: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0], pick: bishop, score: 12, elo: null },
  { name: 'Balanced', note: 'A bit of everything: active pieces, a safe king, sound pawns.', profile: [25, 25, 25, 20, 10, 0, 0, 0, 0, 0, 0], pick: bishop, score: 15, elo: [-23, -54, 8] },
  { name: 'Aggressive', note: 'Active pieces and the initiative, even at the price of an airy king.', profile: [45, -25, 70, 0, 0, 20, 20, 0, 0, 0, 0], pick: bishop, score: 28, elo: [-29, -61, 4] },
  { name: 'Solid', note: 'A safe king and sound pawns, and few risks. It trades and gets symmetrical pawns.', profile: [-30, 60, -15, 30, 15, -20, -30, 0, 0, 0, 0], pick: trade, score: 24, elo: [-28, -60, 4] },
  { name: 'Tactical', note: 'Pieces on the board, tension and threats, with many ways to go wrong for both sides.', profile: [20, 0, 60, -10, 0, 70, 30, -20, 0, 50, 0], pick: push, score: 25, elo: [-78, -113, -44] },
  { name: 'Positional', note: 'Sound pawns, good squares and patience, for small advantages that last.', profile: [-10, 20, 20, 80, 50, -10, -20, 20, 0, 0, 0], pick: trade, score: 2, elo: [-14, -42, 14] },
  { name: 'Defensive', note: 'Safety first, and no counterplay for the opponent.', profile: [-50, 70, -20, 25, 65, -35, -40, 0, 0, 0, 0], pick: bishop, score: -14, elo: [-60, -90, -30] },
  { name: 'Creative', note: 'Good moves that do not suggest themselves, and now and then a sacrifice.', profile: [10, 0, 25, -10, 0, 30, 20, 0, 80, 10, 0], pick: bishop, score: 22, elo: [-80, -111, -51] },
  { name: 'Universal', note: 'Does what the position asks for. It attacks where there is a target and waits where there is none.', profile: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 100], pick: bishop, score: 9, elo: [-43, -73, -14] },
  { name: 'Endgame specialist', note: 'Exchanges pieces, makes passed pawns and heads for endings that are easy to handle.', profile: [-30, 0, 0, 40, 10, -60, -20, 90, 0, 0, 0], pick: trade, score: 21, elo: [-24, -55, 6] },
  { name: 'Attacking', note: 'Everything at the king, and material for it if need be.', profile: [80, -10, 35, 0, 0, 35, 35, -20, 0, 15, 0], pick: bishop, score: 13, elo: [-81, -114, -50] },
  { name: 'Counterattacking', note: 'Stays safe, lets the opponent come and looks for the moment to strike back.', profile: [20, 50, 10, 0, -35, 35, 0, 0, 0, 20, 40], pick: push, score: 9, elo: [-34, -67, -1] },
  { name: 'Practical', note: 'Sets problems, with positions in which the opponent has few good answers.', profile: [10, 15, 25, 0, 10, 20, 0, 0, 0, 90, 30], pick: push, score: -4, elo: [-61, -93, -31] },
]
