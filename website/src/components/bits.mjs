const rays = { b: [[1, 1], [1, -1], [-1, 1], [-1, -1]], r: [[1, 0], [-1, 0], [0, 1], [0, -1]] }
rays.q = [...rays.b, ...rays.r]
const leaps = { n: [[1, 2], [2, 1], [-1, 2], [-2, 1], [1, -2], [2, -1], [-1, -2], [-2, -1]], k: rays.q }
const kinds = { p: 'pawn', n: 'knight', b: 'bishop', r: 'rook', q: 'queen', k: 'king' }

export function attacksOf(squares, from) {
  const piece = squares[from], kind = piece.toLowerCase(), white = piece !== kind, x = from % 8, y = from >> 3
  const steps = kind === 'p' ? [[1, white ? -1 : 1], [-1, white ? -1 : 1]] : leaps[kind] ?? rays[kind]
  const found = []
  for (const [dx, dy] of steps)
    for (let a = x + dx, b = y + dy; a >= 0 && a < 8 && b >= 0 && b < 8; a += dx, b += dy) {
      found.push(b * 8 + a)
      if (squares[b * 8 + a] || !rays[kind]) break
    }
  return found
}

export const nameOf = (squares, square) => `${squares[square] < 'a' ? 'White' : 'Black'} ${kinds[squares[square].toLowerCase()]} on ${'abcdefgh'[square % 8]}${8 - (square >> 3)}`

export const numberOf = squares => `0x${squares.reduce((sum, square) => sum | 1n << BigInt((7 - (square >> 3)) * 8 + square % 8), 0n).toString(16).toUpperCase().padStart(16, '0')}`
