export const squareAt = name => [name.charCodeAt(0) - 97, 8 - Number(name[1])]

export function signed(score, digits = 2) {
  return (score < 0 ? '\u2212' : '+') + (Math.abs(score) / 100).toFixed(digits)
}

const corners = ([x, y], color) => {
  const l = x * 100 + 5, t = y * 100 + 5, r = l + 90, b = t + 90, s = 24
  return `<path d="M${l} ${t + s}V${t}H${l + s}M${r - s} ${t}H${r}V${t + s}M${r} ${b - s}V${b}H${r - s}M${l + s} ${b}H${l}V${b - s}" fill="none" stroke="${color}" stroke-width="4"/>`
}

function drawn({ move, label = '', rank = 1, size = 1 }) {
  const start = squareAt(move), end = squareAt(move.slice(2, 4))
  const color = rank === 1 ? '#DB3350' : '#B5324A'
  const [x1, y1, x2, y2] = [start[0], start[1], end[0], end[1]].map(v => v * 100 + 50)
  const length = Math.hypot(x2 - x1, y2 - y1), ux = (x2 - x1) / length, uy = (y2 - y1) / length
  const at = (along, aside) => `${(x1 + ux * along - uy * aside).toFixed(1)} ${(y1 + uy * along + ux * aside).toFixed(1)}`
  const tip = length - 14
  const shape = `M${at(24, 5)}L${at(tip - 27, 5)}L${at(tip - 36, 17)}L${at(tip, 0)}L${at(tip - 36, -17)}L${at(tip - 27, -5)}L${at(24, -5)}Z`
  const wide = label ? Math.max(52, label.length * 11 + 14) : -7, whole = (label ? wide + 26 : 26) * size
  const left = Math.min(800 - whole - 2, Math.max(2, x2 - whole / 2)), top = Math.max(2, end[1] * 100 + 13 - 25 * size)
  const tag = `<g transform="translate(${left.toFixed(1)} ${top.toFixed(1)}) scale(${size})"><path d="M7 0h${19 + (label ? wide : 0)}v18l-7 7H0V7Z" fill="${label ? '#0B0A0C' : '#C81E3A'}" stroke="${color}" stroke-width="2"/>`
    + (label ? `<path d="M7 0h19v25H0V7Z" fill="${rank === 1 ? '#C81E3A' : '#6E2431'}"/><text x="${26 + wide / 2}" y="18.5">${label}</text>` : '') + `<text x="13" y="18.5">${rank}</text></g>`
  return [`${corners(start, color)}${corners(end, color)}<path d="${shape}" fill="#0B0A0C" stroke="${color}" stroke-width="5" stroke-linejoin="round"/>`, tag]
}

export function arrows(moves) {
  const all = moves.map((move, i) => drawn({ ...move, rank: i + 1 })).reverse()
  return `<g class="arrow">${all.map(([shaft]) => shaft).join('')}${all.map(([, tag]) => tag).join('')}</g>`
}
