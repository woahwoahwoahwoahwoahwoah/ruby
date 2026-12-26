import { readFileSync } from 'node:fs'
import { arrows } from './arrows.mjs'

const art = name => readFileSync(new URL(`../../../assets/${name}.svg`, import.meta.url), 'utf8')
const kinds = [...'KQRBNP'].flatMap(kind => [`w${kind}`, `b${kind}`])
const symbols = kinds.map(name => art(`pieces/${name}`).replace(/<svg[^>]*viewBox="([^"]+)"[^>]*>/, `<symbol id="${name}" viewBox="$1">`).replace('</svg>', '</symbol>').trim())

export const pieces = `<svg class="sprites" aria-hidden="true">${symbols.join('')}</svg>`

export const squaresOf = fen => fen.split(' ')[0].split('/').flatMap(row => [...row].flatMap(c => Number(c) ? Array(Number(c)).fill('') : c))

const field = Array.from({ length: 32 }, (_, i) => {
  const y = i >> 2, x = (i % 4) * 2 + (y % 2 ? 0 : 1)
  return `M${x * 100} ${y * 100}h100v100h-100z`
}).join('')

export function board(fen, { label, moves = [], look = '', under = '', extra = '' } = {}) {
  const men = squaresOf(fen).map((c, i) => c && `<use href="#${c < 'a' ? 'w' : 'b'}${c.toUpperCase()}" x="${i % 8 * 100 + 7}" y="${(i >> 3) * 100 + 7}" width="86" height="86"/>`).join('')
  return `<svg class="board ${look}" viewBox="0 0 800 800" ${label ? `role="img" aria-label="${label}"` : 'aria-hidden="true"'}>`
    + `<rect class="light" width="800" height="800"/><path class="dark" d="${field}"/>${under}${men}<g class="answer">${arrows(moves)}</g>${extra}</svg>`
}
