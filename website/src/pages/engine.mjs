import { signed } from '../components/arrows.mjs'
import { attacksOf, nameOf, numberOf } from '../components/bits.mjs'
import { board, squaresOf } from '../components/board.mjs'
import { contents, count, data, each, next, table } from '../components/parts.mjs'
import { cuts, extras, levels, matches, order, sample, vision } from '../data/engine.mjs'
import { parts, styles } from '../data/styles.mjs'
import { site } from '../site.mjs'

const { depths, fen } = data('search')
const ratings = data('ratings')
const source = (path, text) => `<a href="${site.file(`ruby_engine/src/${path}`)}">${text}</a>`

const head = `<header class="page-head wide"><h1>How Ruby Engine thinks</h1>
<div><p class="lead">It takes a position and a limit and returns a move. In between are a board made of 64-bit numbers, a search that throws nearly everything away and an evaluation that learned from its own games.</p>
<p>This page follows the source code part by part. The numbers in it are the ones the engine uses, and the results come from matches with their conditions beside them.</p></div></header>`

const sacrifice = 'Bxh7+'
const ledger = `<section class="ledger" id="ledger"><div class="wide"><div class="ledger-head"><h2>One search, depth by depth</h2>
<p>For every depth from 1 to 20 you see the four moves Ruby Engine liked best at that point, with their evaluations. Follow the bishop sacrifice: it shows up at first glance, disappears at depth 5 because it seems to lose a bishop, and comes back for good at depth 10.</p></div>
<div class="scroll" tabindex="0" role="region" aria-label="The search in columns, one for each depth"><table class="ledger-table"><thead><tr data-rank="">${each(depths, ({ depth }) => `<th scope="col">${depth}</th>`)}</tr></thead>
<tbody>${each([0, 1, 2, 3], rank => `<tr data-rank="${rank + 1}">${each(depths, ({ lines }) => { const { san, score } = lines[rank]; return `<td${san[0] === sacrifice ? ' class="hit"' : ''}><b>${san[0]}</b><span>${signed(score)}</span></td>` })}</tr>`)}</tbody>
<tfoot><tr data-rank="Seen">${each(depths, ({ nodes }) => `<td>${nodes < 1e4 ? count(nodes) : nodes < 1e6 ? `${Math.round(nodes / 1000)} k` : `${(nodes / 1e6).toFixed(1)} M`}</td>`)}</tr></tfoot></table></div>
<p class="small">White to move after 1.e4 e6 2.d4 d5 3.Nc3 Nf6 4.e5 Nfd7 5.Nf3 Bb4 6.Bd3 O-O. Full strength, four lines, one thread, no opening book. The counts are the positions looked at so far. At depth 13 the attack is worth more than three pawns for the first time.</p></div></section>`

const men = squaresOf(fen), chosen = 43, attacked = attacksOf(men, chosen)
const bits = `<section id="board"><h2>The board is a set of 64-bit numbers</h2>
<p>A chessboard has 64 squares and a processor works with 64 bits at a time. So Ruby Engine keeps one number for each kind of piece and each color, with a bit for every square. "All white pawns that can capture something" is then a shift and two logical operations instead of a loop over the board.</p>
<p>The hard part is the bishops, rooks and queens, because other pieces block them. Their attacks come from a table. The PEXT instruction of newer processors collects the blockers in the way into a compact index, and one lookup returns all squares at once. Where PEXT is missing, the engine can be built with multiplication by magic numbers instead.</p>
<figure class="bitboard"><div class="bitboard-board">${board(fen, { label: 'The position from above. Choose a piece to see the squares it attacks', under: `<g class="attacks">${each(attacked, square => `<rect x="${square % 8 * 100}" y="${(square >> 3) * 100}" width="100" height="100"/>`)}<rect class="from" x="${chosen % 8 * 100 + 3}" y="${(chosen >> 3) * 100 + 3}" width="94" height="94"/></g>` })}<div class="squares">${each(men, (man, i) => man ? `<button type="button" data-square="${i}" aria-pressed="${i === chosen}" aria-label="${nameOf(men, i)}"></button>` : '<span></span>')}</div></div>
<div class="bitboard-side"><p>Choose any piece on the board. These are the squares it attacks, blockers included, as the engine sees them.</p>
<dl><div><dt>Piece</dt><dd data-bit="piece" aria-live="polite">${nameOf(men, chosen)}</dd></div><div><dt>Attacks</dt><dd data-bit="count">${attacked.length} squares</dd></div><div><dt>As a number</dt><dd data-bit="hex">${numberOf(attacked)}</dd></div></dl>
<div class="bits" aria-hidden="true">${each(men, (_, i) => `<i${attacked.includes(i) ? ' class="set"' : ''}>${attacked.includes(i) ? 1 : 0}</i>`)}</div></div></figure><script type="application/json" id="men">${JSON.stringify(men)}</script>
<p>Moves are generated in stages, and only legal ones. If a capture already refutes a line, the quiet moves of that position are never generated. Counting move sequences to a fixed depth, the usual test for a move generator, runs at 158 to 203 million positions per second on the test laptop, and the counts agree with the published numbers.</p>
<p class="source">In the code: ${source('chess/bitboard.hpp', 'bitboard.hpp')}, ${source('chess/movegen.cpp', 'movegen.cpp')}, ${source('chess/position.cpp', 'position.cpp')}</p></section>`

const cutTable = rows => table(['', 'The idea', 'The rule in Ruby Engine'], rows, 'rules stack')
const search = `<section id="search"><h2>Search: look deeper, look at less</h2>
<p>The search tries every move, every reply, every reply to that, and passes the best result back up. It begins with one half-move, then two, then three. That sounds wasteful, but each round is over quickly compared with the next one, and it tells the next one where to look first. It also means there is a sensible move to play at any moment.</p>
<h3>Proving instead of measuring</h3>
<p>Ruby Engine is a <strong>principal variation search</strong>. Only the first move of a position gets an exact evaluation. All others just have to answer a yes or no question: are you better than that one? Asking costs far less than measuring. Only if the answer is a surprising yes, the move is searched again properly.</p>
<p>From depth 4 on the engine also has an expectation. It searches in a window around the last result, 9 centipawns to each side and a little more in lopsided positions, and widens it by half each time the result falls outside.</p>
<h3>What it doesn't look at</h3>
<p>Most of the strength of a modern engine comes from skipping things. Each rule below is a bet that the skipped part doesn't matter. The margins were tuned in matches of the engine against itself.</p>
${cutTable(cuts)}
<p>If the memory holds no good move for an important position, the depth is cut by two and the position comes up again in the next round, with a better idea of where to start.</p>
<h3>Where it looks twice</h3>
${cutTable(extras)}
<h3 id="quiescence">Never stop in the middle of a fight</h3>
<p>If the search simply ended at depth 12, it might stop right after a queen took a pawn and never see her being taken back. So at the end of every line a second, smaller search goes on with captures and promotions, and with all moves if the king is in check, until the position is quiet. Captures that lose more than 40 centipawns in the exchange are left out.</p>
<p class="source">In the code: ${source('engine/search.cpp', 'search.cpp')}</p></section>`

const ordering = `<section id="order"><h2>The best move first</h2>
<p>All of this works only if good moves come early. When the first move is the right one, everything after it can be refuted cheaply. So Ruby Engine takes moves in this order and generates each group only when it gets there:</p>
<ol class="ladder">${each(order, ([name, text]) => `<li><b>${name}</b><span>${text}</span></li>`)}</ol>
<p>The experience behind the quiet moves is collected during the search itself. A move that refutes a line gains points, one that was tried in vain loses them. What the engine learns in one branch helps it in all others.</p>
<p>It even learns about its own evaluation. If the search keeps finding that positions with a certain pawn structure are better than they look, the evaluation of all positions with that structure is corrected while the search goes on.</p>
<p class="source">In the code: ${source('engine/move_ordering.hpp', 'move_ordering.hpp')}</p></section>`

const knowledge = [
  ['Material and squares', 'What each piece is worth, and where'],
  ['Pawns', 'Isolated, doubled, backward and connected pawns, islands, holes, majorities'],
  ['Passed pawns', 'Rank, free path, support by king and rook, the king too far away to stop it'],
  ['Mobility', 'Squares a piece can really use'],
  ['Pieces', 'Outposts, bishop pair, trapped and connected rooks, open files'],
  ['King', 'Shelter, pawn storms, attackers around it, safe checks'],
  ['Threats', 'Hanging pieces, attacks by lesser ones, coming pawn pushes'],
  ['Space', 'Room behind the pawns and control of the center'],
]
const steps = n => Array.from({ length: n }, (_, i) => i)
const net = (kind, { inputs, hidden, x, tall, gap, out, say }) => {
  const spot = (n, i) => (i + .5) * tall / n, low = 20 + tall + gap, end = 20 + 2 * tall + gap, cell = (end - 20) / 8
  const block = (left, n, wide, style) => each(steps(n), i => `<rect class="unit ${style}" x="${left}" y="${(i * tall / n).toFixed(1)}" width="${wide}" height="${(tall / n - 2.4).toFixed(1)}"/>`)
  const side = style => `<path class="threads" d="${each(steps(inputs * hidden), i => `M${x[0] + 12} ${spot(inputs, i % inputs).toFixed(1)}L${x[1]} ${spot(hidden, i / inputs | 0).toFixed(1)}`)}"/>${block(x[0], inputs, 10, '')}${block(x[1], hidden, 12, style)}`
  const goal = end - cell / 2
  return `<svg class="network ${kind}" viewBox="0 0 ${out} ${end + say.room}" role="img" aria-label="The network: 768 inputs for each side, 128 hidden units for each side, one of eight outputs, here plus 0.19">
<path class="threads" d="${each(steps(hidden), i => `M${x[1] + 14} ${(20 + spot(hidden, i)).toFixed(1)}L${x[2]} ${goal.toFixed(1)}M${x[1] + 14} ${(low + spot(hidden, i)).toFixed(1)}L${x[2]} ${goal.toFixed(1)}`)}"/>
<g transform="translate(0 20)">${side('lit')}</g><g transform="translate(0 ${low})">${side('')}</g>
${each(steps(8), i => `<rect class="unit ${i === 7 ? 'lit' : ''}" x="${x[2]}" y="${(20 + i * cell).toFixed(1)}" width="22" height="${(cell - 6).toFixed(1)}"/>`)}
${say.text(end, goal)}</svg>`
}
const network = net('broad', { inputs: 16, hidden: 9, x: [12, 331, 590], tall: 126, gap: 20, out: 760, say: { room: 34, text: (end, goal) =>
  `<text x="12" y="${end + 26}">768 inputs per side</text><text x="337" y="${end + 26}" text-anchor="middle">128 units per side</text><text x="601" y="${end + 26}" text-anchor="middle">8 outputs</text><text class="value" x="626" y="${goal}">+0.19</text><text x="626" y="${goal + 20}">with 32 pieces</text>` } })
  + net('slim', { inputs: 11, hidden: 7, x: [4, 150, 300], tall: 104, gap: 18, out: 350, say: { room: 84, text: end =>
  `<text x="4" y="${end + 22}">768 inputs</text><text x="156" y="${end + 22}" text-anchor="middle">128 units</text><text x="311" y="${end + 22}" text-anchor="middle">8 outputs</text><text x="4" y="${end + 40}">per side</text><text x="156" y="${end + 40}" text-anchor="middle">per side</text><text x="322" y="${end + 72}" text-anchor="end"><tspan>With 32 pieces: </tspan><tspan class="value">+0.19</tspan></text>` } })

const evaluation = `<section id="evaluation"><h2>Evaluation: knowledge first, then a network</h2>
<p>At the end of every line someone has to say who is better. In Ruby Engine two judges do that together. The first one is chess knowledge written by hand. The second one is a small neural network that knows where the first one tends to be wrong.</p>
<h3>Eighty kinds of knowledge</h3>
<p>The handcrafted part has 80 terms made of 784 weights. Most of them exist twice, once for the middlegame and once for the endgame, and the engine blends the two as pieces leave the board. The terms were written by hand. Their weights were fitted to positions from games the engine played against itself.</p>
<dl class="knowledge">${each(knowledge, ([name, text]) => `<div><dt>${name}</dt><dd>${text}</dd></div>`)}</dl>
<h3>A network that corrects</h3>
<p>The network sees the same position from both sides, 768 yes or no questions each: is there a white knight on f3, is there a black pawn on e6? These lead to 128 units per side and from there to one of eight outputs, chosen by the number of pieces left. A move changes only a few answers, so only those are recalculated. That is why one evaluation takes about 103 nanoseconds.</p>
<figure>${network}<figcaption>The network of Ruby Engine, thinned out for the drawing. For the position above the handcrafted part says +0.65. The network adds 0.19, which makes +0.84 before any search.</figcaption></figure>
<p>It was trained on 15 million positions from more than 200,000 games, played by three successive versions of Ruby Engine, and on 3 million side lines. No games, networks or evaluations of other engines went into it. In a match of 160 games it was worth 39 rating points, with a 95% interval from 4 to 76.</p>
<h3>When the answer is known</h3>
<p>Endings with a known result are evaluated by rule, and positions that look won but usually aren't, such as many with bishops of opposite colors, are scaled down. The closer the fifty-move rule comes, the more an advantage fades. If you add Syzygy tablebases through UCI, the engine uses them too.</p>
<p class="source">In the code: ${source('engine/evaluation.cpp', 'evaluation.cpp')}, ${source('neural/network.hpp', 'network.hpp')}, ${source('endgame/endgame.cpp', 'endgame.cpp')}</p></section>`

const memory = `<section id="memory"><h2>Memory and threads</h2>
<div class="pair"><div><h3>It doesn't think twice</h3><p>The same position often comes about in different ways. Ruby Engine writes down what it found out about each one: the best move, the value, the depth and how sure it is. Three such entries share 32 bytes, half a cache line, so a lookup rarely costs more than one trip to the memory.</p>
<p>The table has no locks. Each entry carries a check value computed from its own content. If two threads write at the same moment and mix up an entry, the check fails and the entry is ignored.</p></div>
<div><h3>Several threads, one tree</h3><p>All threads search the same position on their own and share nothing but that table. They drift apart by themselves, and whatever one finds, the others can use. On the two cores of the test laptop, two threads were worth 117 rating points over one and four threads another 39, although that last number is within the margin of error.</p>
<p>Together they look at 0.99, 1.72 and 2.61 million positions per second with one, two and four threads.</p></div></div>
<p>In a game with a clock the engine also decides how long to think. It takes more time if the evaluation drops, if the best move keeps changing or if the king is in check, and less if one move is all there is. It even learns how much time the interface loses between two moves. In the Ruby app you set the time per position yourself.</p>
<p class="source">In the code: ${source('engine/transposition_table.hpp', 'transposition_table.hpp')}, ${source('engine/time_manager.cpp', 'time_manager.cpp')}</p></section>`

const shades = ['s1', 's2', 's3']
const picks = Object.entries(ratings).map(([rating, moves]) => {
  let shade = 0
  const sorted = [...moves].sort((a, b) => (b[0] === sacrifice) - (a[0] === sacrifice) || b[1] - a[1])
  return `<div><b>${rating}</b><p>${each(sorted, ([san, n]) => `<span class="${san === sacrifice ? 'hit' : shades[shade++ % 3]}" style="flex-grow:${n}" title="${san}, ${n} of 100"><i>${n > 7 ? `${san} <small>${n}</small>` : ''}</i></span>`)}</p></div>`
})
const strength = `<section id="strength"><h2>Playing weaker, on purpose</h2>
<p>A rating in Ruby Engine is not a delay and not a random bad move here and there. At a lower rating the engine knows less and judges less exactly. Two numbers do that. It looks at fewer positions, and it misjudges each of its four best moves by a random amount before it takes the one that looks best.</p>
${table(['Rating', 'Positions per move', 'Typical misjudgment'], levels.map(([rating, nodes, error]) => [rating, count(nodes), `${(error / 100).toFixed(2)} pawns`]), 'levels')}
<p>The steps in between were found in matches against Stockfish 19 at the same rating. A rating is a target on that scale. It is not a FIDE rating, and how the engine does against people at each level hasn't been measured.</p>
<figure class="picks"><h3>The same sacrifice at eleven ratings</h3>${picks.join('')}<figcaption>What Ruby Engine played in the position above, in 100 tries at each rating. The numbers count the tries.</figcaption></figure>
<p>At 1000 to 1600 the engine plays the sacrifice quite often, but for the wrong reason. It sees next to nothing, and the move is one of four that look about equal. From 1800 to 2600 it sees enough to notice that a bishop is gone, and leaves it. From 2800 on it sees the end of the line and plays it every single time.</p>
<p class="source">In the code: ${source('engine/strength.cpp', 'strength.cpp')}, ${source('engine/judgement.cpp', 'judgement.cpp')}</p></section>`

const plus = value => `${value > 0 ? '+' : value < 0 ? '\u2212' : ''}${Math.abs(value)}`
const forest = (title, rows, [low, high], ticks, caption = '') => {
  const at = value => `${((value - low) / (high - low) * 100).toFixed(2)}%`
  const row = ([name, games, elo, from, to]) => `<li><span>${name}${games ? ` <small>${games} games</small>` : ''}</span><i style="--from:${at(from)};--to:${at(to)};--at:${at(elo)}"${from > 0 || to < 0 ? ' class="sure"' : ''}></i><em>${plus(elo)}</em><small>${plus(from)} to ${plus(to)}</small></li>`
  return `<figure class="forest" style="--zero:${at(0)}"><h3>${title}</h3><ul><li class="axis" aria-hidden="true"><span></span><i>${each(ticks, tick => `<b style="--at:${at(tick)}">${plus(tick)}</b>`)}</i><em>Points</em><small>95% interval</small></li>${each(rows, row)}</ul>${caption ? `<figcaption>${caption}</figcaption>` : ''}</figure>`
}
const shade = value => value ? ` class="${value > 0 ? 'more-of' : 'less-of'}" style="--by:${Math.abs(value)}%"` : ''
const character = `<section id="styles"><h2>A style is a change of judgment</h2>
<p>Many programs give an engine a style by letting it choose among the finished moves. Ruby Engine goes further. Eight of the eleven parts of a style raise or lower terms of the evaluation in favor of the engine's own side. So the whole search follows the style, and lines that suit it are looked at more deeply.</p>
<p>The other three work differently. Originality prefers moves that don't suggest themselves, practical pressure prefers those that leave the opponent few good answers, both by 0.3 pawns at most. Adaptability lets the position shift all the others. The evaluation you see on the screen leaves the style out, so it stays honest.</p>
<div class="scroll" tabindex="0" role="region" aria-label="The profiles of the twelve styles" data-hint><table class="profiles"><thead><tr><td></td>${each(parts, part => `<th scope="col"><span>${part}</span></th>`)}</tr></thead>
<tbody>${each(styles.slice(1), style => `<tr><th scope="row">${style.name}</th>${each(style.profile, value => `<td${shade(value)}>${value ? (value < 0 ? '\u2212' : '') + Math.abs(value) : ''}</td>`)}</tr>`)}</tbody></table></div><p class="hint small">Scroll sideways to see all eleven parts.</p>
<p>A style has its price. At full strength it costs rating points, because the plain evaluation is the best one the engine knows. At a rating the engine looks at a few more positions to make up for it, so that 1800 stays 1800.</p>
${forest('What a style costs at full strength', styles.slice(1).map(style => [style.name, 0, ...style.elo]), [-125, 25], [-100, -50, 0], 'Rating points against the plain engine, 400 games each, 4,000 positions per move. Red bars don\'t touch zero.')}
<p class="source">In the code: ${source('engine/personality.hpp', 'personality.hpp')}, ${source('engine/personality.cpp', 'personality.cpp')}</p></section>`

const human = `<section id="human"><h2>Habits, mistakes and short sight</h2>
<p>Three more systems change how the engine behaves, and they are strictly separate.</p>
<p><strong>Prolonged Humanization</strong> gives it habits for whole games. Its form drifts, it knows openings better than what follows, it spends more effort on hard positions and overlooks something now and then. At a rating these habits change how it plays and not how well. With the setting Strong, matches of 200 to 400 games at 1500, 2100, 2400 and 2700 ended within 20 points of the engine without habits.</p>
<p><strong>Instant Humanization</strong> ${next} makes mistakes on purpose, and it does make the engine weaker. Chance decides before each search whether this move is due. If so, the engine searches 10 to 40 moves properly and plays one that costs what it should. At a rating it always finds its usual move first and keeps it if that one is worse anyway. Otherwise a small mistake would replace a big one, and a weak engine would get stronger by erring.</p>
<p><strong>Tactical vision</strong> limits how many moves ahead the engine notices captures, checks and sacrifices, while quiet play is searched as deeply as ever. That is a harsh limit, as the matches show.</p>
${forest('What short sight costs', vision, [-1000, 100], [-900, -600, -300, 0], 'Rating points against the plain engine, 15,000 positions per move. The scale is seven times as wide as in the chart above.')}
<p>Everything random in the engine follows from a seed and the position. With the same seed it makes the same mistake again. <a href="features.html#human">What you can set in the app</a> is on the features page.</p>
<p class="source">In the code: ${source('engine/situation.cpp', 'situation.cpp')}</p></section>`

const book = `<section id="book"><h2>Openings</h2>
<p>Ruby's opening book was written for this project and compiled from a text file with 106 lines of theory. It is in the Polyglot format, so you can swap in any other book of that kind. In the app the book is off at first. If you turn on <a href="features.html#character">Vary the opening</a>, it brings variety without giving away more than 0.6 pawns.</p></section>`

const measured = `<section id="measurements"><h2>Match results</h2>
<p class="big">About 3060 on Stockfish's rating scale, with a 95% interval from 3015 to 3115.</p>
<p>That is Ruby Engine at full strength with 250,000 positions per move, about a quarter of a second, against Stockfish 19 limited to 3000 and 2900. It scored 57% in 50 games against the first and 76% in 40 against the second. The scale is <code>UCI_Elo</code>, which Stockfish's authors tied to the CCRL computer rating list. At full strength Stockfish is clearly stronger than Ruby Engine.</p>
${each(matches, ([title, rows]) => forest(title, rows, [-140, 350], [-100, 0, 100, 200, 300]))}
<p class="small">Red bars don't touch zero, so there the difference is more than chance. Most of the jump at 1950 comes from Stockfish, whose levels rise in steps of about 100 points.</p>
<h3>What these numbers don't show</h3>
<ul class="plain-list"><li>Matches between versions of the same engine tend to exaggerate differences.</li><li>Longer searches than a quarter of a second haven't been rated.</li><li>How styles and habits do against people hasn't been measured.</li><li>Tablebases were checked with up to four pieces. Larger ones are untested.</li><li>The engine was built and run on Windows only. The code for Linux and macOS is there, but untested.</li></ul>
<p><a class="more" href="${site.file('ruby_engine/README.md#measurements')}">All matches, conditions and tools</a></p></section>`

const others = `<section id="others"><h2>Where Stockfish and Maia come in</h2>
<p>Nothing on this page is about Stockfish or Maia-3. Both come with the app as programs of their own, and you can choose them in place of Ruby Engine. The app talks to all three over the same protocol, but it treats them differently.</p>
${table(['', 'Ruby Engine', 'Stockfish 19 and Maia-3'], [
  ['Who wrote it', 'This project', 'Others. Stockfish and the Maia-3 models are used unchanged.'],
  ['Styles, habits, mistakes', 'Inside the engine. The app only passes the settings on.', 'The engines know nothing of them. The app sets their strength for each position and makes the final choice among their moves.'],
  ['What is shown', 'What the engine decided', 'What Ruby picked from the engine\'s own list. It is always a legal move the engine has weighed.'],
], 'relation stack')}
<p><a class="more" href="index.html#engines">Compare the three engines</a></p></section>`

const use = `<section id="use"><h2>Use it without the app</h2>
<p>Ruby Engine is a complete UCI engine. You can add <code>engines\\ruby.exe</code> from the Ruby folder to any chess program that takes UCI engines. Every setting on this page is a UCI option there, from <code>UCI_Elo</code> to <code>Playing Style</code>. For the console it understands <code>bench</code>, <code>eval</code> and <code>go perft</code> as extras.</p>
<p>It is a library as well. This asks it for a move from C++:</p>
<div class="code"><pre><code>${sample.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')}</code></pre></div>
<p><a class="more" href="${site.file('ruby_engine/README.md')}">Options, building and testing</a></p></section>`

const list = [['ledger', 'One search'], ['board', 'Board and moves'], ['search', 'Search'], ['order', 'Move ordering'], ['evaluation', 'Evaluation'], ['memory', 'Memory and threads'], ['strength', 'Strength'], ['styles', 'Styles'], ['human', 'Habits and mistakes'], ['book', 'Openings'], ['measurements', 'Measurements'], ['others', 'Stockfish and Maia'], ['use', 'Without the app']]

export const page = {
  title: 'How Ruby Engine thinks',
  description: 'Ruby\'s own chess engine explained from its source code: bitboards, search, pruning, evaluation, neural network, strength levels and playstyles, with real output and match results.',
  body: `${head}${ledger}<div class="reading wide">${contents(list)}<div class="column">${[bits, search, ordering, evaluation, memory, strength, character, human, book, measured, others, use].join('\n')}</div></div>`,
}
