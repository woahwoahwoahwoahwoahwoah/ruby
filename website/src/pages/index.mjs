import { journey } from '../components/journey.mjs'
import { signed } from '../components/arrows.mjs'
import { board } from '../components/board.mjs'
import { count, data, download, each, github, logo, next, shot, table } from '../components/parts.mjs'
import { french, parts, styles } from '../data/styles.mjs'
import { release, site } from '../site.mjs'

const { perft, nodes } = data('tree')
const { depths } = data('search')
const answers = data('answers')

const hero = `<section class="hero"><div class="wide hero-top">
<div>${logo(58)}<h1>From pixels<br>to the best move</h1></div>
<div class="hero-side"><p>Ruby finds the chessboard on your screen, reads the position and hands it to Ruby Engine, a chess engine written for it from scratch in C++20. Below is every step, on one position and with the engine's real output.</p>
<p class="actions">${download()}${github()}</p>
<p class="small">Version <span data-release="version">${release.version}</span> for Windows 10 and 11. Free and open source.</p></div>
</div>${journey}</section>`

const callouts = [
  [22, 'The recommendation', 'The move, the line the engine expects and its verdict in pawns. A plus means White is better.'],
  [44, 'How far it looked', 'Every line was searched 25 half-moves deep, sharp ones up to 32. Ruby Engine went through 5.5 million positions in six seconds.'],
  [73, 'What a picture can\'t show', 'Who is to move and which side is at the bottom. Ruby works both out, and you can correct it.'],
  [91, 'On the real board', 'The same arrows can appear on the board you are looking at, in whatever program it is.'],
]

const about = `<section class="about wide" id="about">
<div class="about-text"><h2>A chess engine has no eyes</h2>
<p class="lead">On its own, an engine gets a position as text and answers with a move as text. Everything around that is left to other software, and usually to you. Ruby is that surrounding part, and it brings its own engine along.</p></div>
<div class="about-more"><p>Ruby is a Windows app. It looks for a chessboard in the picture on your display, works out which piece stands where, follows the game from move to move and shows what an engine would play. You see the moves in its window and, if you like, as arrows on the board itself.</p>
<p>The board can belong to a website, a program, a video or a PDF, as long as it is flat and digital. You never type in a position, and there is nothing to connect or to install in your browser. Ruby reads the pixels, and it works offline.</p>
<p>That makes it useful wherever you look at chess: going through your own games, following a lecture, checking a diagram in a book or solving a puzzle and wondering why your move fails.</p></div>
<figure class="annotated">${shot('advisor', 'The Advisor page of Ruby. On the left the mirrored board with three numbered arrows, on the right the moves Bxh7+, h4 and Ng5 with their lines and evaluations', { sizes: '(min-width: 1100px) 960px, 94vw', part: [900, 520] })}
<ol>${each(callouts, ([top, title, text]) => `<li style="--top:${top}%"><h3>${title}</h3><p>${text}</p></li>`)}</ol></figure>
</section>`

const lanes = [
  ['Capture', 'Follows the boards Ruby knows, with every new picture of the screen'],
  ['Board search', 'Looks over the whole display for new boards, at reduced priority'],
  ['Recognition', 'Reads only the squares whose pixels changed'],
]

const wire = [
  ['>', 'uci'], ['<', 'id name Ruby 1.1'], ['<', 'uciok'], ['>', 'setoption name MultiPV value 3'],
  ['>', 'position fen rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1 moves e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 e4e5 f6d7 g1f3 f8b4 f1d3 e8g8'],
  ['>', 'go movetime 10000'], ['<', 'info depth 18 seldepth 25 multipv 1 score cp 434 nodes 1020136 pv d3h7 g8h8 f3g5'], ['<', 'bestmove d3h7'],
]

const together = `<section class="together"><div class="wide">
<div class="together-head"><h2>Three threads and a second program</h2>
<p>Ruby has to keep up with a moving screen while an engine uses every bit of processor it can get. So the work is split. Three threads watch the screen independently of each other, and a slow search for new boards never holds up a board Ruby already follows.</p></div>
<div class="machine">
<div class="process"><h3>Ruby.exe</h3><ol class="lanes">${each(lanes, ([name, text]) => `<li><b>${name}</b><span>${text}</span></li>`)}</ol>
<ol class="chain"><li><b>Game tracking</b><span>Explains each reading with legal moves from the last one. That gives the side to move, castling rights and en passant.</span></li>
<li><b>Advisor</b><span>Decides when to ask, how strong to play this position, and what to draw</span></li></ol></div>
<div class="pipe"><svg viewBox="0 0 156 60" aria-hidden="true"><path d="M3 30L36 14L30 25H126L120 14L153 30L120 46L126 35H30L36 46Z"/></svg><b>UCI</b><span>text over a pipe</span></div>
<div class="process engine-process"><h3>Engine, a process of its own</h3><ul><li class="chosen"><b>Ruby Engine</b><span>The default</span></li><li><b>Stockfish 19</b></li><li><b>Maia-3</b></li></ul><p>One at a time</p></div></div>
<div class="wire"><div><h3>What goes through the pipe</h3><p>UCI is the protocol nearly every chess engine speaks. This is the conversation about the position above, shortened.</p>
<p>Because the engine is a separate program, it can crash without taking Ruby down. Ruby starts it again, and only after more than three failures within a minute does it give up and ask you.</p></div>
<ol>${each(wire, ([way, text]) => `<li class="${way === '>' ? 'sent' : 'got'}"><span>${way === '>' ? 'Ruby' : 'Engine'}</span><code>${text}</code></li>`)}</ol></div>
</div></section>`

const width = 640, height = 380, x = depth => 124 + (depth - 1) * 29.6, y = n => height - 40 - Math.log10(n) * 34
const path = list => list.map(([d, n], i) => `${i ? 'L' : 'M'}${x(d).toFixed(1)} ${y(n).toFixed(1)}`).join('')
const all = perft.map((n, i) => [i + 1, n])
const growth = `<svg class="growth" viewBox="0 0 ${width} ${height}" role="img" aria-label="A chart on a logarithmic scale. All possible lines grow from 34 to 1.2 billion within six half-moves. The positions Ruby Engine looks at grow to 211,472 at depth 18">
${each([0, 3, 6, 9], p => `<path class="rule" d="M108 ${y(10 ** p)}H${width}"/><text class="tick" x="98" y="${y(10 ** p) + 5}" text-anchor="end">${['1', '1 thousand', '1 million', '1 billion'][p / 3]}</text>`)}
${each([1, 6, 12, 18], d => `<text class="tick" x="${x(d)}" y="${height - 14}" text-anchor="middle">${d}</text>`)}
<path class="all" d="${path(all)}"/><path class="own" d="${path(nodes)}"/>
<circle class="all-end" cx="${x(6)}" cy="${y(perft[5])}" r="5"/><circle class="own-end" cx="${x(18)}" cy="${y(nodes.at(-1)[1])}" r="5"/>
<text class="name" x="${x(6) + 14}" y="${y(perft[5]) + 5}">Every possible line</text><text class="name own-name" x="${x(18)}" y="${y(nodes.at(-1)[1]) - 16}" text-anchor="end">Ruby Engine</text></svg>`

const engine = `<section class="own-engine wide">
<div class="own-text"><h2>Ruby Engine is its own engine</h2>
<p>It is not a wrapper around Stockfish. Board, move generation, search, evaluation, neural network and opening book were written for this project, in about 9,000 lines of C++20 without a single dependency. Neither the network nor the book uses games, networks or evaluations of other engines.</p>
<p>The search tries moves and replies to a growing depth and throws away what can't matter. Its evaluation combines handcrafted chess knowledge with a small neural network that learned from more than 200,000 games the engine played against itself.</p>
<p>At full strength it was measured at about 3060 on Stockfish's own rating scale, with a 95% interval from 3015 to 3115. That took 90 games with 250,000 positions per move. The scale is tied to a computer rating list and has nothing to do with FIDE ratings.</p>
<p><a class="more" href="engine.html">Read how Ruby Engine thinks</a></p></div>
<figure><p class="claim"><b>${count(perft[5])}</b> lines are possible within six half-moves. Ruby Engine needs <b>${count(nodes.at(-1)[1])}</b> positions to look eighteen half-moves ahead.</p>${growth}
<figcaption>Half-moves ahead, from the position at the top of this page. One line, one thread, recorded with the current version.</figcaption></figure>
</section>`

const first = styles[4]
const bar = (name, value) => `<li${value ? '' : ' class="none"'}><span>${name}</span><i style="--from:${50 + Math.min(value, 0) / 2}%;--long:${Math.abs(value) / 2}%"></i><em>${value > 0 ? '+' : value < 0 ? '\u2212' : ''}${Math.abs(value)}</em></li>`
const character = `<section class="character" id="styles"><div class="wide character-inner">
<div class="character-text"><h2>Twelve ways to meet the French</h2>
<p>After three moves of the French Defense, White has three classical plans. Keep the tension with Bg5, trade on d5 or push past with e5. Which one Ruby Engine takes depends on its playstyle, because a style changes how it judges positions during the whole search and not just the final pick.</p>
<p class="small">These are its real picks at depth 14. A profile weighs eleven parts of the judgment up or down, and you can change every one of them.</p></div>
<fieldset class="picker"><legend class="hidden">Playstyle</legend>${each(styles, (style, i) => `<label><input type="radio" name="style" value="${i}"${style === first ? ' checked' : ''}><span>${style.name}</span><b>${style.pick.san}</b></label>`)}</fieldset>
<div class="character-board">${board(french, { label: 'The French Defense after three moves, with the move of the chosen style', moves: [{ move: first.pick.move, label: signed(first.score) }] })}</div>
<div class="profile" aria-live="polite"><h3 data-style-name>${first.name}</h3><p data-style-note>${first.note}</p><ul data-style-bars>${each(parts, (part, i) => bar(part, first.profile[i]))}</ul></div>
</div><script type="application/json" id="style-data">${JSON.stringify({ parts, styles: styles.map(({ name, note, profile, pick, score }) => ({ name, note, profile, move: pick.move, score })) })}</script></section>`

const deep = depths[17]
const listed = lines => `<ol class="verdicts">${each(lines, ({ san, score }) => `<li><b>${san[0]}</b><span>${san.slice(1, 6).join(' ')}</span><em>${signed(score)}</em></li>`)}</ol>`
const shares = Object.entries(answers.maia).map(([rating, moves]) => { const share = name => moves.find(([san]) => san === name)?.[1] ?? 0; return { rating, take: share('Bxh7+'), castle: share('O-O') } })
const maia = `<div class="shares"><p class="shares-key"><i class="take"></i>Bxh7+<i class="castle"></i>O-O</p>${each(shares, ({ rating, take, castle }) => `<div><b>${rating}</b><span class="take" style="--w:${take}%"><em>${Math.round(take)}%</em></span><span class="castle" style="--w:${castle}%"><em>${Math.round(castle)}%</em></span></div>`)}</div>`

const three = `<section class="three wide" id="engines"><h2>One position, three answers</h2>
<p class="lead">Ruby Engine is the default. If you want a different kind of answer, the app can run Stockfish 19 or Maia-3 in its place. All three got the same position as above.</p>
<div class="three-answers">
<article class="is-ruby"><h3>Ruby Engine</h3><p>Finds the sacrifice, and shows what else it thought about. Depth 18, four lines.</p>${listed(deep.lines)}</article>
<article><h3>Stockfish 19</h3><p>Agrees on the move at the same depth. Three lines.</p>${listed(answers.stockfish)}<p class="small">Evaluations of two engines are not on the same scale. +7.31 is not a better answer than +4.34.</p></article>
<article><h3>Maia-3</h3><p>Doesn't say what is best, but what people do. The higher their rating, the more of them give up the bishop. Model 23M, with the moves so far.</p>${maia}</article>
</div>
${table(['', 'Ruby Engine', 'Stockfish 19', 'Maia-3'], [
  ['Made by', 'This project', 'The Stockfish developers', 'CSSLab, University of Toronto'],
  ['How it thinks', 'Searches ahead, with its own evaluation and network', 'Searches ahead', 'Predicts the moves people play, from one look at the position'],
  ['What it is for', 'An opponent or adviser with a character you shape', 'The most reliable evaluation', 'Seeing a position like a player of a given rating'],
  ['Strength in Ruby', '1000 to 3000 or maximum, measured against Stockfish\'s levels', '1000 to 3190 or maximum. Its own scale starts at 1320, and Ruby extends it downwards.', '600 to 2600 on the Lichess blitz scale'],
  ['Playstyles', 'Part of the evaluation, so they shape the whole search', 'Ruby chooses among nearly equal moves', 'Ruby chooses among nearly equal moves'],
  ['Only here', 'Styles, habits and mistakes inside the engine', 'Skill level from 0 to 20', 'Three model sizes, the opponent\'s rating, randomness, graphics card'],
  ['License', 'GPL-3.0', 'GPL-3.0, used unchanged', 'AGPL-3.0, models used unchanged'],
], 'compare stack')}
<p class="choose">Take <b>Ruby Engine</b> if you want to decide how it plays. Take <b>Stockfish</b> if you just want to know what is best. Take <b>Maia-3</b> if you want to know what your next opponent will probably do. Each engine keeps its own settings.</p>
</section>`

const overlaid = [{ move: 'd3h7', label: '+5.26' }, { move: 'h2h4', label: '+0.81' }, { move: 'f3g5', label: '+0.72' }]
const reasons = [['Bxh7+', 'Sacrifices the bishop on h7 to win the queen and a pawn for a knight.'], ['Ng5', 'Attacks the pawn on h7 more often than it is defended. But Bxh7 is clearly stronger.']]
const where = `<section class="where"><div class="where-text"><h2>The answer where you are looking</h2>
<p>Ruby draws its moves as arrows on the board on your screen, in whatever program that board is. Each arrow carries its rank and its evaluation. The overlay never takes a click, so everything you do goes straight through to the window below.</p>
<h3>And the reason for it ${next}</h3>
<p>If you like, a panel says in plain English what a move is for. About fifty fixed rules look for a purpose, from forks, pins and prevented threats to open files and outposts, and every reason is checked on the board and against the engine's own line.</p>
<ol class="reasons">${each(reasons, ([move, text], i) => `<li><i>${i ? 3 : 1}</i><b>${move}</b><span><em>Tactical</em> ${text}</span></li>`)}</ol>
<p>If none holds, Ruby says nothing. In test games that happened with one move in three, and that is better than a made-up one.</p>
<p><a class="more" href="features.html#overlay">More about the overlay</a></p></div>
<div class="where-board">${board(data('search').fen, { look: 'wood', label: 'A chessboard on the screen with three arrows drawn by Ruby', moves: overlaid })}</div></section>`

const star = next ? '<sup data-upcoming>*</sup>' : ''
const index = [
  ['seeing', 'Board detection', 'Any color, any place on the display, several boards at once'],
  ['seeing', 'Piece recognition', 'With a confidence for every square'],
  ['game', 'Game tracking', 'Side to move, castling, en passant, moves taken back'],
  ['advice', 'One to five moves', 'Side by side, with evaluation and expected line'],
  ['advice', 'Copy as FEN', 'For any other chess program'],
  ['explanations', `Move explanations${star}`, 'The reason for a move in plain English'],
  ['overlay', 'Arrows on the board', 'Drawn over the board you are looking at'],
  ['overlay', 'Marks and outlines', 'To check what Ruby has recognized'],
  ['overlay', 'Streamer Mode', 'Viewers get the plain board'],
  ['strength', 'Target rating', 'From beginner to maximum, for each engine'],
  ['strength', `Floating Depth / Elo${star}`, 'A strength of its own for each part of a game'],
  ['strength', 'Tactical vision', 'How many moves ahead tactics are noticed'],
  ['strength', 'Time, depth, threads, memory', 'The limits of the calculation'],
  ['character', 'Twelve playstyles', 'Each a profile of eleven parts'],
  ['character', 'Personality variation', 'A slightly different player after each match'],
  ['character', 'Varied openings', 'From a built-in opening book'],
  ['character', 'Explainable moves', 'Natural moves first, if they are as good'],
  ['character', 'Simple wins', 'Trades and safe moves once you are winning'],
  ['human', 'Prolonged Humanization', 'Ten habits over whole matches'],
  ['human', `Instant Humanization${star}`, 'Mistakes on purpose, as often and as big as you set'],
  ['human', `Fluid Humanization${star}`, 'Mistakes that follow the position'],
  ['timing', 'Countdowns', 'A few seconds before or beside each move'],
  ['files', 'Configurations', 'Save, load, export and import as JSON'],
  ['app', 'Tray, shortcuts, activity log', 'And everything else around the app'],
]
const everything = `<section class="everything"><div class="wide"><h2>Everything in Ruby</h2>
<ul>${each(index, ([to, name, text]) => `<li><a href="features.html#${to}"><b>${name}</b><span>${text}</span></a></li>`)}</ul>
${next ? '<p class="small" data-upcoming>* Comes with the version after 1.1.0.</p>' : ''}</div></section>`

const sheet = [
  ['Languages', 'C++20 for the app, the detection and the engines. QML for the interface.'],
  ['Interface', 'Qt 6.12 with Qt Quick'],
  ['Detection', 'OpenCV 4.12 for the geometry, ONNX Runtime 1.23 for the piece network, on the processor'],
  ['Screen capture', 'DXGI Desktop Duplication and the Magnification API of Windows'],
  ['Ruby Engine', 'A program of its own, one file with the neural network inside. No libraries beyond standard C++.'],
  ['Between app and engine', 'UCI over a pipe, one process per engine'],
  ['Platform', 'Windows 10 version 2004 or later and Windows 11, 64-bit'],
  ['Processor', 'AVX2 and BMI2 for Ruby Engine, so Intel Core from 2013 or AMD Ryzen'],
  ['Memory', 'About 90 MB for the app after the start. The engine you choose comes on top.'],
  ['Disk', 'About 700 MB, of which 430 MB are the three Maia-3 models'],
  ['Network', 'None. Ruby makes no connections of its own.'],
]
const measured = [
  ['0.99, 1.72, 2.61', 'million positions per second in Ruby Engine with one, two and four threads'],
  ['158 to 203', 'million positions per second from the move generator, counted with perft'],
  ['103 ns', 'for one evaluation by the neural network, 348 ns for the handcrafted one'],
  ['43 to 45', 'readings of a changing board per second while the app used about 9% of the processor'],
  ['36 to 96 ms', 'from a moved piece to its new reading, the medians of three runs'],
]
const hood = `<section class="hood wide"><h2>What Ruby is built from</h2>
<div class="hood-inner"><dl class="sheet">${each(sheet, ([name, text]) => `<div><dt>${name}</dt><dd>${text}</dd></div>`)}</dl>
<div class="bench"><h3>Measured on a small laptop</h3><p>Everything here ran on an Intel Core i3-7100U with two cores at 2.4 GHz.</p>
<ul>${each(measured, ([value, text]) => `<li><b>${value}</b><span>${text}</span></li>`)}</ul>
<p class="small">Conditions and all match results are in the <a href="${site.file('ruby_engine/README.md#measurements')}">engine's documentation</a> and in the <a href="${site.file('c/TESTING.md')}">test report of the detection</a>.</p></div></div>
</section>`

const limits = `<section class="limits"><div class="wide limits-inner"><h2>What Ruby doesn't do</h2>
<div><p>Ruby looks at the screen and draws on it. It doesn't click, type or play moves for you, and it has no function that could. It doesn't save pictures of your screen, needs no account and sends nothing anywhere.</p>
<p>Using an engine while you play against another person is cheating unless you both agreed to it, and chess sites and federations forbid it. Ruby is not responsible for any bans.</p></div></div></section>`

const steps = [
  ['Extract it', 'Right-click the ZIP file, choose Extract All and pick a folder you can write to. Don\'t start Ruby from inside the ZIP.'],
  ['Start Ruby.exe', 'There is no installer and Ruby needs no administrator rights. It isn\'t digitally signed, so Windows may ask once. Choose More info, then Run anyway.'],
  ['Press F5', 'Open any chessboard on your screen and start the detection. Ruby looks for new boards about once a second.'],
]
const get = `<section class="get" id="download"><div class="wide get-inner">
<div class="get-main"><h2>Download Ruby</h2><p class="lead">Version <span data-release="version">${release.version}</span>, released on <time datetime="${release.date}" data-release="date">December 25, 2026</time>. Free, open source and complete, with all three engines in one ZIP file.</p>
<p class="actions">${download('Download Ruby')}${github('Visit GitHub')}</p>
<dl class="get-facts"><div><dt>File</dt><dd data-release="file">Ruby-${release.version}-windows-x64.zip</dd></div><div><dt>Size</dt><dd data-release="size">547 MB</dd></div>
<div><dt>SHA-256</dt><dd class="hash" data-release="sha">${release.sha256}</dd></div><div><dt>More</dt><dd><a href="${site.releases}">All versions and release notes</a></dd></div></dl></div>
<div class="get-side"><h3>What you need</h3><p>Windows 10 version 2004 or later, or Windows 11, in 64-bit. About 700 MB of disk space. An Intel Core processor from 2013 or an AMD Ryzen for Ruby Engine. Stockfish 19 also runs on older ones. No graphics card and no internet connection.</p>
<h3>From download to first move</h3><ol>${each(steps, ([title, text]) => `<li><b>${title}.</b> ${text}</li>`)}</ol>
<p><a class="more" href="docs.html">Open the documentation</a></p></div>
</div></section>`

export const page = {
  title: 'Ruby, a chess engine that reads the board on your screen',
  description: 'Ruby finds the chessboard on your screen, reads the position and shows what its own C++ engine, Stockfish 19 or Maia-3 would play. Free and open source for Windows.',
  body: [hero, about, together, engine, character, three, where, everything, hood, limits, get].join('\n'),
  kind: 'home',
}
