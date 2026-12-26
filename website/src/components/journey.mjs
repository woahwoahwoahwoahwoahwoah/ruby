import { signed } from './arrows.mjs'
import { board, squaresOf } from './board.mjs'
import { count, data, each } from './parts.mjs'

const search = data('search')
const last = search.depths.at(-1)
const { fen } = search

const notes = {
  1: 'At first glance Ruby just wants to castle.', 2: 'Castling still looks fine.', 3: 'Castling still looks fine.',
  4: 'For a moment the bishop sacrifice looks good.', 5: 'No, the knight should go to g5 first.', 6: 'The knight move holds up.',
  7: 'Now it would rather pin the queen with Bg5.', 8: 'Back to castling.', 9: 'Or a quiet pawn move?',
  10: 'Ruby sees that Bxh7+ works.', 11: 'One half-move deeper, and the sacrifice looks better.', 12: 'It looks better again.',
  13: 'The attack is worth three pawns.', 14: 'Small doubts, but the move stays.', 15: 'Black can decline. The move stays.',
  16: 'Worth four pawns now.', 17: 'Nothing else comes close.', 18: 'Nothing else comes close.', 19: 'Every step confirms it.', 20: 'White gives the bishop and gets at the king. Every step confirms it.',
}

const window = `<div class="screen"><div class="screen-page">${board(fen, { look: 'site' })}<div class="screen-text"><i></i><i></i><i></i><i></i><i></i><i></i></div></div></div>`

const crossings = Array.from({ length: 49 }, (_, i) => {
  const x = i % 7 * 100 + 100, y = (i / 7 | 0) * 100 + 100
  return `<path style="--i:${i % 7 + (i / 7 | 0)}" d="M${x - 17} ${y}h34M${x} ${y - 17}v34"/>`
}).join('')
const grid = board(fen, { look: 'plain', extra: `<g class="crossings">${crossings}</g><rect class="fitted" x="3" y="3" width="794" height="794"/>` })

const letters = `<div class="letters" role="img" aria-label="The pieces as letters, White's in blue and Black's in amber">${each(squaresOf(fen), c => `<span${c ? ` class="${c < 'a' ? 'w' : 'b'}"` : ''}>${c || '·'}</span>`)}</div>`

const curve = i => `<path d="M0 104C26 104 18 ${26 + i * 52} 48 ${26 + i * 52}"/>`
const lines = depth => each(depth.lines, ({ san, score }) => `<li><b>${san[0]}</b><span>${san.slice(1, 5).join(' ')}</span><em>${signed(score)}</em></li>`)

const thinking = `<div class="thinking"><svg class="branches" viewBox="0 0 48 208" aria-hidden="true">${[3, 2, 1, 0].map(curve).join('')}</svg><ol class="lines" data-lines>${lines(last)}</ol></div>
<div class="dial"><label for="depth">Depth <output data-depth>${last.depth}</output></label><input id="depth" type="range" min="1" max="${last.depth}" value="${last.depth}" style="--at:100%"><p data-nodes>${count(last.nodes)} positions</p></div>`

const answer = `<div class="answer-board">${board(fen, { label: 'The position with the move Ruby recommends', moves: [{ move: last.lines[0].move, size: 1.6 }] })}</div>`

const stage = (name, title, text, content) => `<li class="stage ${name}"><div class="view">${content}</div><h2>${title}</h2><p${name === 'move' ? ' data-note aria-live="polite"' : ''}>${text}</p></li>`

export const journey = `<section class="journey" aria-label="One position on its way through Ruby"><ol class="stages">
${stage('capture', 'Capture', 'Windows hands Ruby each new picture of the screen, together with the areas that changed.', window)}
${stage('grid', 'Board', 'Where four squares meet, light and dark alternate. Ruby looks for these crossings and fits a grid to them.', grid)}
${stage('position', 'Position', 'A small neural network reads every square. Chess rules settle the close calls.', letters)}
${stage('search', 'Search', 'Ruby Engine compares its candidates one half-move deeper each time. Move the slider and see it think.', thinking)}
${stage('move', 'Move', notes[20], answer)}
</ol></section>
<script type="application/json" id="search-data">${JSON.stringify(search.depths.map(({ depth, nodes, lines }) => ({ depth, nodes, note: notes[depth], lines: lines.map(({ move, score, san }) => [move, score, san.slice(0, 5)]) })))}</script>`
