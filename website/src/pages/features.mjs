import { board } from '../components/board.mjs'
import { contents, each, next, picture, shot, table } from '../components/parts.mjs'
import { site } from '../site.mjs'

const feature = (name, ...texts) => `<article class="feature"><h3>${name}</h3><div>${each(texts, text => text.startsWith('<div') ? text : `<p>${text}</p>`)}</div></article>`
const part = (id, title, intro, body) => `<section id="${id}"><h2>${title}</h2><p class="intro">${intro}</p>${body}</section>`

const head = `<header class="page-head wide"><h1>Everything Ruby can do</h1>
<div><p class="lead">What each part is for, how it works and when you would want it. In the order in which a position travels through the app.</p>
${next ? '<p data-upcoming>Most of this is in version 1.1.0. What carries the mark <span class="next">Next version</span> comes with the version after it.</p>' : ''}</div></header>`

const seeing = part('seeing', 'Seeing the board', 'Ruby has no list of supported sites. It looks at the picture on your display and finds the chessboard in it.', `
${feature('Search the whole display', 'You don\'t mark an area. Ruby looks over the entire screen for boards of any color in any place, again about once a second. The smallest board in the tests was 240 pixels wide.', 'If you want to look somewhere else right away, <b>Rescan</b> starts the next search at once.')}
${feature('Several boards at once', 'Every board gets a number, and you pick the one you want advice for. That helps with a page full of diagrams or a broadcast with many games.')}
${feature('Stays on the board', 'A known board is followed on every screen update, also while its window moves. Only the area around it is copied, which keeps the load on the processor low.')}
${feature('Copes with bad pictures', 'Slightly turned or tilted boards, partly covered ones and hatched diagrams from printed books can be recognized as well. Photos of real boards can\'t.')}
${feature('Looks past itself', 'Ruby leaves its own window and arrows out of the picture it reads. You can put the window right over the board and it still sees the pieces.')}
<figure>${shot('pieces', 'The Pieces page with the board on the left and a list of all pieces and their confidence on the right', { part: [900, 760] })}<figcaption>The Pieces page. Here you see how sure Ruby is about every square.</figcaption></figure>
${feature('Piece recognition', 'The board is straightened and cut into 64 small gray tiles. A neural network gives each tile a probability for every piece. Doubtful squares are read again in several crops, identical artwork on other squares counts as evidence, and basic rules such as one king per side settle close calls.')}
${feature('Confidence you can set', 'Squares read with less confidence than you want get an amber outline, and the <b>Pieces</b> page lists them. <b>Accept a board from</b> does the same for whole boards. Raise it if Ruby sees boards that aren\'t there.')}
${feature('Waits for a calm picture', 'A new piece has to be seen twice in a row, and a position counts only once it has held still for a moment. So pieces you are dragging don\'t confuse it.')}
${feature('Detection page', 'Shows a live preview of the captured display, all boards found and how long each step takes. The first place to look when something isn\'t recognized.')}`)

const tint = squares => each(squares, i => `<rect x="${i % 8 * 100}" y="${(i >> 3) * 100}" width="100" height="100" fill="${(i + (i >> 3)) % 2 ? '#88394A' : '#AA5E6B'}"/>`)
const changed = [4, 5, 6, 7]
const deduction = `<figure class="deduction"><div>${board('rnbqk2r/pppn1ppp/4p3/3pP3/1b1P4/2NB1N2/PPP2PPP/R1BQK2R b KQkq - 4 6', { label: 'The position before Black castles', under: tint(changed) })}<p>The last reading</p></div>
<div>${board('rnbq1rk1/pppn1ppp/4p3/3pP3/1b1P4/2NB1N2/PPP2PPP/R1BQK2R w KQ - 5 7', { label: 'The position after Black has castled', under: tint(changed) })}<p>The new reading</p></div>
<dl><div><dt>Different</dt><dd>4 squares, e8 to h8</dd></div><div><dt>Legal move that explains it</dt><dd class="found">O-O</dd></div><div><dt>To move</dt><dd>White</dd></div><div><dt>Castling still possible</dt><dd>White on both sides, Black not anymore</dd></div><div><dt>Move number</dt><dd>7</dd></div></dl></figure>`

const game = part('game', 'Following the game', 'A picture only shows where the pieces are. Ruby finds out everything else by asking which legal move leads from one picture to the next.', `
${deduction}
${feature('When it comes in late', 'If a game is already going, Ruby looks for the two tinted squares most sites use to mark the last move. If that isn\'t enough it asks you, and the next move played answers the question too.')}
${feature('When you jump around', 'Up to three moves can be played between two looks. Moves can be taken back, and you can return to one of the last four games without Ruby losing track. Which side is at the bottom follows from the position, or you fix it in the settings.')}
${feature('When something can\'t be right', 'A position that can\'t occur in a game isn\'t sent to the engine. Ruby says "Position unclear" and names the squares that were hard to read, instead of analyzing the wrong thing.')}`)

const marks = [[8, 'M3', 'Black mates in three', '\u2212'], [33, '1.20', 'Black is a little more than a pawn ahead', '\u2212'], [50, '0.00', 'Even', ''], [61, '0.50', 'White has half a pawn more', '+'], [92, 'M3', 'White mates in three', '']]
const ruler = `<figure class="ruler"><ol>${each(marks, ([at, value, text, sign]) => `<li style="--at:${at}%"><b>${sign}${value}</b><span>${text}</span></li>`)}</ol><figcaption>All evaluations are given from White's point of view, whoever is to move.</figcaption></figure>`

const advice = part('advice', 'Recommendations', 'One to five moves side by side, each with its evaluation and the line the engine expects. The second and third best move often tell you more than the best one, because they show whether a position has one solution or many.', `
${ruler}
${feature('With Maia-3', 'Percentages take the place of evaluations. <b>34%</b> means that about a third of the people at this rating would play the move. Below the moves you see how games between such players tend to end.')}
${feature('The search at work', 'Depth, time, number of positions and speed are updated while the engine calculates. After that it rests until the position changes.')}
${feature('A word about unusual choices', 'If the recommended move isn\'t simply the engine\'s first choice, the page says why, for example "Easier to understand than Qe2" or "From the opening book".')}
${feature('Copy as FEN', 'One click copies the full position, with side to move and castling rights, ready for any other chess program.')}`)

const explanations = part('explanations', `Move explanations ${next}`, 'An engine says which move it likes, but not why. Ruby looks for the reason itself, with fixed rules and without a language model.', `
<figure>${shot('advisor-explained', 'The Advisor page with explanations. Below Bxh7+ it says that the move sacrifices the bishop on h7 to win the queen and a pawn for a knight', { part: [880, 660] })}<figcaption>The detailed version. It names the main line, Black's best reply and how much weaker the next best move is.</figcaption></figure>
${feature('Facts first', 'Ruby plays the move and the expected continuation on a board of its own. It counts the material after every step, exchanges included, and works out what was threatened before the move and what is threatened now.')}
${feature('About fifty rules', 'They cover forks, pins and prevented threats as well as open files, outposts and pawn breaks. A reason counts only if all its conditions hold, and it is dropped if the engine\'s own line contradicts it.')}
${feature('When there is no explanation', 'If nothing can be established, the move gets no explanation. In the test games that was about one move in three. It doesn\'t mean that the move is bad.')}
${feature('Three levels of detail', table(['Detail', 'What Ruby says about 4.Ng5 in the Two Knights Defense'], [
  ['Brief', 'Threatens a fork with Nxf7.'],
  ['Standard', 'Threatens Nxf7, which would fork the queen and the rook. It also protects the pawn on e4, which the knight on f6 was attacking.'],
  ['Detailed', 'The same, followed by "Black\'s best reply is d5, which prevents a fork with Nxf7."'],
]), 'Explanations never influence the engine or the choice of the moves. They run in the background with the lowest priority.')}`)

const overlay = part('overlay', 'On the board itself', 'The overlay draws on your screen, over whatever program shows the board. It never takes a click.', `
<div class="side"><figure>${picture('overlay', 'A chessboard on the desktop with corner marks, outlined pieces and three numbered arrows', 600, 600)}</figure><div>
${feature('Arrows', 'The recommended moves, numbered and with their evaluation. The best one is drawn in the brightest red. On small boards the arrows carry only their number.')}
${feature('Marks', 'Ruby can outline the board, show its number and how well it matches, and trace the pieces, White\'s in blue and Black\'s in amber. Turn them on to check what was recognized. You can hide the opponent\'s pieces and set the opacity.')}
${feature('Streamer Mode', 'Keeps the overlay out of screenshots, recordings and screen sharing, so viewers of a lesson or a stream get the plain board. Cameras, capture cards and mirrored displays still show it.')}</div></div>
<div class="side turned"><div>${feature(`Explanations beside the board ${next}`, 'The reasons for the moves can appear in a small panel below the board, or above or beside it if there is no room. You don\'t have to look back and forth between two windows.')}</div>
<figure>${picture('overlay-explained', 'A chessboard with three arrows and a panel below it that gives the reason for each move', 600, 716)}</figure></div>`)

const engines = part('engines', 'Three engines', 'One runs at a time. Each keeps its own settings, so you can switch back and forth without setting anything twice.', `
<figure class="wide-only">${shot('engine-top', 'The Engine page with cards for Ruby Engine, Stockfish 19 and Maia-3 and the settings for configurations and playing strength')}</figure>
${feature('Ruby Engine', 'The app\'s own engine and the default. Choose it if you want to shape how it plays. Styles, habits and mistakes are part of the engine itself. <a href="engine.html">How it thinks</a> has a page of its own.')}
${feature('Stockfish 19', 'The official program, unchanged. Choose it for the most reliable evaluation. It also has a <b>Skill level</b> from 0 to 20, which applies while the strength is at maximum. Ruby adds styles, habits and tactical vision from outside and leaves the search alone.')}
${feature('Maia-3', 'A neural network from the University of Toronto that learned from Lichess games. It doesn\'t look for the best move but for the one a player of a given rating would play. Good for finding out what to expect from an opponent.', table(['Model', 'Size', 'Character'], [['5M', '21 MB', 'The quickest'], ['23M', '92 MB', 'Recommended, and the default'], ['79M', '316 MB', 'Closest to people, and the slowest']]), 'You can also set the <b>opponent\'s rating</b>, because people play differently against stronger and weaker opponents, the <b>randomness</b>, a limit that <b>leaves out unlikely moves</b>, whether it sees the <b>last moves</b>, and whether it runs on the processor or a graphics card.')}
<figure>${shot('advisor-maia', 'The Advisor page with Maia-3 at 1500. Castling is given 47%, Bxh7+ 28% and Bd2 9%, together with the chances for White, a draw and Black', { part: [900, 520] })}<figcaption>Maia-3 at 1500 on the position from the <a href="index.html">start page</a>. Almost half of these players would castle and miss the win.</figcaption></figure>
${feature('If an engine fails', 'Engines are separate programs. If one crashes or stops answering, Ruby starts it again. Only after more than three failures within a minute does it give up and offer a <b>Try again</b> button.')}`)

const strength = part('strength', 'Playing strength', 'The setting with the largest effect by far.', `
${feature('Target rating', 'Choose 1200, 1800, 2500, 3000 or maximum with one click, or set an exact rating. Ruby Engine goes from 1000 to 3000, Stockfish from 1000 to 3190 and Maia-3 from 600 to 2600.', 'The three scales are different, and none of them is a FIDE rating. Think of 1800 as "roughly this strong under test conditions".')}
<div class="side"><figure>${picture('floating', 'The window Floating Depth / Elo with four ranges of moves and a rating for each', 500, 620)}</figure><div>
${feature(`Floating Depth / Elo ${next}`, 'Changes the strength with the number of the move. The table in the picture plays the opening at 2400 and gets weaker step by step. You could also practice the opposite, an opponent who only wakes up in the endgame.', 'You enter <code>1-5</code>, <code>6</code> or <code>21+</code> and a depth or a rating. Where rows overlap the upper one counts, and moves no row covers keep your normal strength. The window and the Advisor page show what is really in force.', 'Maia-3 has no search depth. There the table sets how many half-moves it <b>looks ahead</b>, from 0 to 6. Even one makes it much stronger: at 1500 the smallest model scored 78% against itself.')}</div></div>
${feature('Tactical vision', 'Limits how many moves ahead captures, checks and sacrifices are noticed, from 1 to 8, while quiet play is searched as deeply as ever. An engine with short tactical vision plays sensible moves and still walks into a combination. That makes it a good partner for practicing tactics. Not available for Maia-3.')}
${feature('Time, depth, threads, memory', 'The limits of the calculation for Ruby Engine and Stockfish. Time per position goes from 1 to 60 seconds or without limit, depth up to 40 half-moves, memory from 16 to 1024 MB. More time finds deeper ideas, but every further step takes longer than the one before. Fewer threads leave more of the processor to other programs.')}`)

const character = part('character', 'Character', 'Two engines of the same strength can play very differently. These settings decide how.', `
${feature('Twelve playstyles', 'Balanced, Aggressive, Solid, Tactical, Positional, Defensive, Creative, Universal, Endgame specialist, Attacking, Counterattacking and Practical. When one move is clearly best, every style plays it, so you notice a style over a whole game more than in a single position. <a href="index.html#styles">Try them on a position</a>.')}
${feature('Personality in detail', 'Every style is a profile of eleven parts, from king attack and pawn structure to sacrifices and originality. You can change each part. Your changes stay with this style and this engine until you restore the profile.')}
<figure class="wide-only">${shot('engine', 'The Engine page with playing strength, the twelve playstyles, Prolonged Humanization and Instant Humanization')}</figure>
${feature('Personality variation', 'The engine comes back as a slightly different player after a match: a little bolder or calmer, fonder of the middlegame or of endgames. You choose how large the shifts are and how often they happen. It never changes during a match, and a <b>seed</b> brings the same personalities in the same order.')}
${feature('Varied openings', 'Without it an engine tends to play the same opening every time. Ruby Engine and Stockfish take moves from Ruby\'s own opening book, Maia-3 plays openings as often as people do. <b>Variety</b> decides whether it keeps to the main lines or uses everything it knows.')}
${feature('Explainable moves', 'Prefers developing, castling and taking back over quiet retreats and long forcing lines, as long as that costs no more than 0.2 to 0.4 pawns. For everyone who wants to understand what they are shown.')}
${feature('Prefer simple wins', 'Once a position is winning by at least 2.5 pawns, trades and safe moves come before complicated ones. The engine may see a faster win, but this one you can play yourself.')}
<h3 class="table-title">What these preferences may cost</h3>
${table(['Preference', 'What Ruby prefers', 'Largest cost'], [
  ['Playstyle', 'What the profile asks for', '0.30 pawns'],
  ['Explainable moves', 'Developing, castling and recapturing', '0.20 to 0.40 pawns'],
  ['Prefer simple wins', 'Trades and safe moves in winning positions', '0.40 to 1.50 pawns'],
  ['Vary the opening', 'A move from the opening book', '0.60 pawns'],
])}
<p class="small">In Ruby Engine the style works inside the search instead of through this limit.</p>`)

const human = part('human', 'Playing like a person', 'There are two kinds of humanization with separate switches. One changes how the engine plays over a whole match, the other makes mistakes on purpose.', `
${feature('Prolonged Humanization', `Gives an engine habits: better and worse phases, a rough comparison of moves, some positions known by heart, and something overlooked now and then. <b>Minimal</b>, <b>Subtle</b>, <b>Natural</b>, <b>Moderate</b> and <b>Strong</b> are sets of ten such habits, and you can mix your own.${next ? ' <span data-upcoming>Version 1.1.0 just calls it Humanization.</span>' : ''}`,
  table(['Habit', 'Effect'], [
    ['Move imperfection', 'How roughly moves are compared, so that the best one isn\'t always found'],
    ['Thinking time variation', 'More calculation for hard moves and less for easy ones'],
    ['Consistency', 'How steadily strength and style are kept up during a game'],
    ['Risk tolerance', 'Clear positions below 50, sharp ones above it'],
    ['Mistake frequency', 'On how many of a hundred moves something is overlooked, up to 25'],
    ['Blunder prevention', 'The most a move may cost'],
    ['Opening familiarity', 'How much surer openings are played than the rest'],
    ['Endgame precision', 'Whether endgames are played better or worse than the rest'],
    ['Tactical awareness', 'How well decisive moments are noticed'],
    ['Performance variation', 'How much better some kinds of positions are played than others'],
  ]), 'At a rating Ruby gives the engine a little more strength to make up for the habits, so 1800 stays about 1800. At maximum strength they do cost something.')}
<div class="side windows"><figure>${picture('instant', 'The window for Instant Humanization with a mistake chance of 25% and moderate severity', 500, 620)}</figure><figure>${picture('fluid', 'The same window in the mode Fluid, which says how likely a mistake is on this move and why', 500, 620)}</figure></div>
${feature(`Instant Humanization ${next}`, 'Mistakes on purpose, and they make the engine weaker. You set the <b>chance</b> for each move and the <b>severity</b>, from very subtle at 0.15 pawns to severe at 5. A <b>maximum loss</b> and four levels of <b>tactical protection</b> prevent moves that would be silly rather than human, such as leaving the queen hanging.', 'It is a direct way to practice punishing mistakes of a certain size.')}
${feature(`Fluid Humanization ${next}`, 'The alternative to setting everything by hand. For each position Fluid decides anew how likely and how big a mistake is. There are more in complicated positions, with a king under pressure or right after losing material, and fewer in the opening and where one move stands out. The Advisor page tells you what it makes of the current move and why.')}
${feature('A mistake never helps', 'Below full strength an engine errs by itself. Ruby always finds the usual move first, and a mistake on purpose never replaces one that is worse anyway. Otherwise small mistakes would make a weak engine stronger, which is exactly what happened in an early test.')}
<h3 class="table-title">What mistakes on purpose cost, in rating points</h3>
${table(['', 'Ruby Engine at 1800', 'Stockfish 19 at 1800', 'Maia-3 at 1500'], [
  ['Instant, 25%, Moderate', '241', '183', '215'], ['Fluid, Light', '89', '58', '64'], ['Fluid, Balanced', '101', '127', '124'], ['Fluid, Pronounced', '436', '338', '545'],
])}
<p class="small">From matches against the same engine without mistakes. Instant and Balanced had 120 games each, so the true number can easily be 70 points higher or lower. Light and Pronounced had 60 games each and are less certain still.</p>`)

const seconds = [0, 2, 4, 6, 8]
const lane = (name, bars) => `<li><b>${name}</b><div>${each(bars, ([from, to, kind, text]) => `<span class="${kind}" style="--from:${from / 8 * 100}%;--to:${to / 8 * 100}%">${text}</span>`)}</div></li>`
const clock = `<figure class="clock"><ol>${lane('Engine', [[0, 4, 'busy', 'calculates'], [4, 8, 'rest', 'rests']])}${lane('Delayed', [[0, 6, 'wait', 'countdown, moves hidden'], [6, 8, 'move', 'Bxh7+']])}${lane('Immediate', [[0.5, 6, 'move', 'Bxh7+ with a small countdown'], [6, 8, 'move', 'Bxh7+']])}</ol>
<p class="clock-axis" aria-hidden="true">${each(seconds, second => `<span style="--at:${second / 8 * 100}%">${second} s</span>`)}</p>
<figcaption>An example with a countdown of six seconds and an engine that needs four. The engine starts at zero in both cases and knows nothing of the countdown.</figcaption></figure>`

const timing = part('timing', 'Countdowns', 'If you like to think for yourself first, Ruby can wait a few seconds before it tells you the move. It is only for show and has no effect on calculation, depth or strength.', `
${clock}
${feature('A length that fits', 'In automatic mode each position gets its own time: longer where there is much to calculate, shorter where the move suggests itself. You can also pick a pace from Instant to Slow or set 1 to 60 seconds yourself. <b>Show now</b> skips the wait.')}`)

const excerpt = `{
  "engine": "ruby",
  "settings": {
    "rating": 1800,
    "style": "tactical",
    "profiles": {
      "tactical": { "sacrifices": 60 }
    },
    "humanization": "natural"
  }
}`
const files = part('files', 'Configurations', 'All settings of an engine can be saved under a name, loaded again and passed on as a file.', `
<div class="side config"><div><p>The files are plain JSON, so you can read them, edit them and keep them wherever you like. This excerpt makes Ruby Engine play tactically at about 1800, with more sacrifices than the style has by itself.</p>
<p>Ruby checks every value when it loads a file and tells you what is wrong with it. A configuration belongs to one engine and is refused by the others. If you remove a saved one, it goes to the recycle bin.</p>
<p><a class="more" href="docs.html#configuration-files">The whole format</a></p></div>
<div class="code"><pre><code>${excerpt}</code></pre></div></div>`)

const app = part('app', 'Around the app', 'The window, the shortcuts and what Ruby does with your data.', `
${feature('Seven pages', '<b>Overview</b> mirrors the board and sums up what Ruby sees. <b>Advisor</b>, <b>Engine</b>, <b>Detection</b> and <b>Pieces</b> are described above. <b>Activity</b> logs boards, positions, advice and problems, and you can filter, search and copy it. <b>Settings</b> has the rest.')}
<figure>${shot('overview', 'The Overview page with the mirrored board, bars for board match and piece confidence and the latest activity', { part: [900, 740] })}</figure>
${feature('Next to the clock', 'Closing the window leaves Ruby running in the notification area, if you want. Its icon there opens the window or ends the program.')}
${feature('Shortcuts', '<kbd>F5</kbd> starts and stops the detection, <kbd>Ctrl</kbd> + <kbd>1</kbd> to <kbd>7</kbd> opens a page, <kbd>Ctrl</kbd> + <kbd>Tab</kbd> goes to the next one.')}
${feature('Fits your screen', 'The pages adapt to the size of the window, and on wide displays Engine and Settings use two columns. Ruby can stay above other windows, start detecting by itself and do without animations.')}
${feature('Easy on the processor', 'A limit for screen updates, the time between two searches for new boards and <b>Give other apps priority</b> let you decide how much Ruby may use.')}
${feature('Private', 'Everything happens on your computer. Ruby makes no network connections of its own, needs no account and doesn\'t save pictures of your screen.')}
${feature('Plays nothing for you', 'Ruby has no function that clicks, drags or types. Using an engine while you play against another person is cheating unless you both agreed to it, and chess sites and federations forbid it.')}
<p><a class="more" href="${site.releases}">See what is new in each version</a></p>`)

const list = [['seeing', 'Seeing the board'], ['game', 'Following the game'], ['advice', 'Recommendations'], ['explanations', 'Explanations'], ['overlay', 'On the board'], ['engines', 'Three engines'], ['strength', 'Strength'], ['character', 'Character'], ['human', 'Like a person'], ['timing', 'Countdowns'], ['files', 'Configurations'], ['app', 'Around the app']]

export const page = {
  title: 'Everything Ruby can do',
  description: 'Every feature of Ruby explained: board detection, move recommendations, explanations, overlay, three engines, strength, playstyles, humanization, countdowns and configurations.',
  body: `${head}<div class="reading wide">${contents(list)}<div class="column features">${[seeing, game, advice, explanations, overlay, engines, strength, character, human, timing, files, app].join('\n')}</div></div>`,
}
