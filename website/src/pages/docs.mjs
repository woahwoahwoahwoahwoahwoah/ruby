import { contents, download, each, github, next, shot, table } from '../components/parts.mjs'
import { example, settings, troubles } from '../data/settings.mjs'
import { release, site } from '../site.mjs'

const code = text => `<div class="code"><pre><code>${text.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')}</code></pre></div>`
const fold = (title, body, open = false) => `<details${open ? ' open' : ''}><summary>${title}</summary><div class="fold">${body}</div></details>`

const head = `<header class="page-head wide"><h1>Documentation</h1>
<div><p class="lead">Everything from the download to the last setting. If you are new here, the first four sections are all you need to get going.</p><p class="actions">${download()}${github('Source code')}</p></div></header>`

const requirements = `<section id="requirements"><h2>What you need</h2>
${table(['Part', 'What Ruby needs'], [
  ['Operating system', 'Windows 10 version 2004 or later, or Windows 11, 64-bit. Ruby is developed and tested on Windows 11.'],
  ['Processor', '64-bit Intel or AMD. Ruby Engine needs AVX2 and BMI2, which Intel Core processors have since 2013 and AMD processors since Ryzen.'],
  ['Memory', 'Tested with 8 GB. Ruby takes about 90 MB after the start, and the engine you choose comes on top.'],
  ['Disk space', 'About 700 MB. The three Maia-3 models account for 430 MB of it.'],
  ['Graphics', 'No special graphics card. Maia-3 can use one that supports DirectX 12.'],
])}
<p>Nothing else has to be installed. Qt, OpenCV, the Visual C++ libraries and all three engines are part of the download.</p>
<p class="note">The N editions of Windows come without media components that Ruby needs. Add the free Media Feature Pack under Optional features in the Windows settings.</p></section>`

const install = `<section id="install"><h2>Install Ruby</h2>
<ol class="numbered"><li>Download <a href="${release.download}" data-release="download"><span data-release="file">Ruby-${release.version}-windows-x64.zip</span></a>. It is <span data-release="size">547 MB</span>.</li>
<li>Right-click it, choose <b>Extract All</b> and pick a folder you can write to, for example <code>Documents\\Ruby</code>. Don't start Ruby from inside the ZIP file.</li>
<li>Open the folder and start <code>Ruby.exe</code>.</li></ol>
<p>There is no installer, and Ruby needs no administrator rights. You can move the folder, rename it or carry it on a USB drive, as long as its contents stay together:</p>
${table(['In the folder', 'What it is'], [['<code>Ruby.exe</code>', 'The app'], ['<code>engines</code>', 'Ruby Engine, Stockfish 19, Maia-3 and its models'], ['<code>runtime</code>', 'Qt, OpenCV and the other libraries the app needs'], ['<code>licenses</code>', 'Licenses, notices and the source code that belongs to the engines']])}
<h3>If Windows warns you</h3>
<p>Ruby isn't digitally signed, so Windows SmartScreen may show a warning at the first start. If you downloaded it from the <a href="${site.releases}">Releases page</a>, choose <b>More info</b> and then <b>Run anyway</b>. To make sure the file is the right one, compare its checksum with the one in the <a href="index.html#download">download section</a>:</p>
${code('Get-FileHash .\\Ruby-1.1.0-windows-x64.zip')}
<h3>If it doesn't start</h3>
${table(['What you see', 'What to do'], [
  ['"The application has failed to start because its side-by-side configuration is incorrect"', 'The runtime folder is missing. Extract the whole ZIP file and leave Ruby.exe next to it.'],
  ['The first recommendation takes unusually long', 'Windows checks new programs when they start for the first time, and Stockfish alone is larger than 100 MB. Later starts are quick.'],
  ['Nothing seems to happen', 'Ruby may already be running. A second start only opens the window of the first, so look for the ruby next to the clock.'],
])}</section>`

const first = `<section id="first-steps"><h2>First steps</h2>
<p>Ruby works without any configuration. With more than one monitor, open <b>Settings</b> and choose the one with the chessboard under <b>Screen capture</b>.</p>
<h3>Start the detection</h3>
<p>Open a chessboard on your screen, for example a puzzle or a game you want to look at. Choose <b>Start detection</b> on the Overview page or press <kbd>F5</kbd>. As soon as a board is found, Ruby mirrors it in the window.</p>
<h3>Check what Ruby sees</h3>
<p>The mirrored board should match the one on your screen. <b>Board match</b> tells how well the grid fits, <b>Piece confidence</b> is the average over all pieces. Squares with an amber outline were read with less confidence than you want, and the Pieces page lists them. If there is more than one board, choose yours by its number.</p>
<figure>${shot('overview', 'The Overview page. The mirrored board on the left, board match 97% and piece confidence 99% on the right', { part: [900, 740] })}</figure></section>`

const advisor = `<section id="advisor"><h2>Use the advisor</h2>
<p>Open the <b>Advisor</b> page. The recommended move is at the top of the list with the expected continuation next to it.</p>
${table(['You see', 'It means'], [
  ['<code>+0.50</code>', 'White is better by about half a pawn.'], ['<code>-1.20</code>', 'Black is better by a little more than a pawn.'],
  ['<code>M3</code>', 'White mates in three moves. With a minus sign, Black does.'], ['<code>Book</code>', 'The move comes from the opening book and was not evaluated.'],
  ['<code>34%</code>', 'Maia-3 only: about a third of the people at this rating would play the move.'], ['Depth 29 of 38', 'The search looked 29 half-moves ahead everywhere and up to 38 in sharp lines.'],
])}
<p>Below the list you can correct which side is <b>at the bottom</b> and who is <b>to move</b>, choose how many <b>moves</b> are shown and copy the position with <b>Copy FEN</b>.</p>
<p>The engine calculates for the time you set, 10 seconds at first, and then rests until the position changes. Below full strength the move appears only at the end, because that is when it is picked.</p>
<h3>Show the moves on the board</h3>
<p><b>Show on the board</b> draws the moves as arrows on the board on your screen. <b>Overlay</b> on the Overview page adds the outline of the board and the marks around the pieces. The two switches work independently.</p>
<h3>Get a reason for each move ${next}</h3>
<p>Turn on <b>Explain the moves</b> on the Settings page. Don't confuse it with <b>Explainable moves</b> on the Engine page. That switch makes Ruby prefer moves that are easy to understand, while explanations leave the choice alone.</p></section>`

const engine = `<section id="engine"><h2>Choose an engine and its strength</h2>
<p>Open the <b>Engine</b> page and click one of the three cards. Below them are the settings of this engine, and only of this one. <b>Play like</b> sets the strength in one click, <b>Exact rating</b> is for anything in between. All further settings are off at first.</p>
<p>These combinations are a good start:</p>
${table(['If you want', 'Engine', 'Settings'], [
  ['The best move, no matter what', 'Stockfish 19', 'Maximum strength, everything else off'],
  ['Analysis with a character', 'Ruby Engine', 'Maximum strength and a playstyle'],
  ['A sparring partner who errs like people do', 'Maia-3', 'Your own rating or a little more, everything else off'],
  ['An opponent with a style at your level', 'Ruby Engine', 'A rating, a playstyle and Prolonged Humanization on Natural'],
  ['To practice punishing mistakes', 'Ruby Engine', `A rating and Instant Humanization ${next}`],
  ['To practice tactics', 'Ruby Engine', 'A rating above yours and a short tactical vision'],
  ['Moves you can understand', 'Any', 'Explainable moves and Prefer simple wins'],
])}
<p>A rating is a target on the engine's own scale and not a FIDE rating. If the engine turns out too strong or too weak for you, trust the result and not the number. What each setting does is explained on the <a href="features.html#engines">features page</a>.</p></section>`

const marked = ([name, preset, effect, late], late2) => [`${name}${late && !late2 ? ` ${next}` : ''}`, preset, effect]
const all = `<section id="settings"><h2>All settings</h2>
<p>Settings take effect at once and are saved automatically. <b>Restore defaults</b> on the Engine page resets one engine, the button on the Settings page resets everything. Saved configurations are never touched.</p>
<figure class="wide-only">${shot('settings', 'The Settings page with the groups General and Advisor')}</figure>
${each(settings, ([title, heads, rows, late], i) => fold(`${title}${late ? ` ${next}` : ''}`, table(heads, rows.map(row => marked(row, late)), 'stack'), i === 0))}</section>`

const configurations = `<section id="configuration-files"><h2>Configuration files</h2>
<p>Under <b>Configurations</b> on the Engine page you can store all settings of the current engine under a name, load them again and move them as JSON files from one computer to another. This one makes Ruby Engine play tactically at about 1800, with more sacrifices than the style has by itself, natural habits and a new personality every three matches:</p>
${code(example)}
<p><code>engine</code> is <code>ruby</code>, <code>stockfish-19</code> or <code>maia-3</code>. A <code>0</code> stands for maximum, automatic or no limit, depending on the setting. Settings that are left out get their default. Ruby checks every value when it loads a file and tells you what is wrong with it.</p>
${next ? '<p data-upcoming>Version 1.1.0 writes files of version 2. The next one writes version 3, which adds the new settings, and still reads the older files.</p>' : ''}</section>`

const shortcuts = `<section id="shortcuts"><h2>Shortcuts</h2>
${table(['Keys', 'Action'], [
  ['<kbd>F5</kbd>', 'Start or stop the detection'], ['<kbd>Ctrl</kbd> + <kbd>1</kbd> to <kbd>7</kbd>', 'Overview, Advisor, Engine, Detection, Pieces, Activity, Settings'],
  ['<kbd>Ctrl</kbd> + <kbd>Tab</kbd>', 'Next page'], ['<kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>Tab</kbd>', 'Previous page'],
])}</section>`

const update = `<section id="update"><h2>Update, repair, remove</h2>
<p>Ruby doesn't update itself. To install a newer version, right-click its icon next to the clock, choose <b>Exit</b> and replace the old folder with the new one. Your settings and saved configurations are kept elsewhere and carry over. The same helps if files are missing or damaged.</p>
<p>To remove Ruby, exit it and delete the folder. If you also want to delete your settings and configurations, run this in PowerShell:</p>
${code('Remove-Item HKCU:\\Software\\Ruby\\Ruby, $env:APPDATA\\Ruby -Recurse')}</section>`

const build = `<section id="build"><h2>Build it yourself</h2>
<p>You need Visual Studio 2026 with the workload Desktop development with C++, CMake 4.2 or later, Qt 6.12.1 with the component MSVC 2022 64-bit, and Git. Plan for about 1 GB of downloads and 5 GB of disk space on top of the tools.</p>
${code(`git clone ${site.repository}.git\ncd ruby\npowershell -ExecutionPolicy Bypass -File c\\tools\\dependencies.ps1\ncmake -S . -B build\ncmake --build build --config Release\n.\\build\\Release\\Ruby.exe`)}
<p>The third line fetches OpenCV and ONNX Runtime. The first CMake run downloads Stockfish, the Maia-3 models and DirectML, about 730 MB. Every file is checked against a known checksum. If Qt isn't in <code>C:\\Qt\\6.12.1</code>, pass its folder with <code>-DCMAKE_PREFIX_PATH</code>.</p>
<p><a class="more" href="${site.repository}#building-from-source">Build options, tests and help with errors</a></p></section>`

const trouble = `<section id="troubleshooting"><h2>Troubleshooting</h2>
<p>Start with the headline on the Advisor page and the entries on the Activity page. They say what Ruby is waiting for or what went wrong.</p>
<figure>${shot('activity', 'The Activity page, a list of recommendations and moves with their time and the position as FEN', { part: [900, 760] })}<figcaption>The Activity page after a few moves. You can filter it, search it and copy it into a bug report.</figcaption></figure>
${each(troubles, ([title, rows]) => `<h3>${title}</h3>${table(['What you see', 'Why', 'What to do'], rows, 'troubles stack')}`)}</section>`

const questions = [
  ['Why is my board not detected?', 'It must be on the display chosen in the settings, mostly uncovered and at least about 240 pixels wide. It has to be a flat board with alternating light and dark squares. Photos of real boards and three-dimensional views aren\'t supported, and boards that span two displays may be missed.'],
  ['Why are some pieces read incorrectly?', 'Unusual piece designs, low contrast and very small boards are harder to read. Enlarge the board or choose a common piece set. If a new position is too uncertain, Ruby names the squares and gives no advice.'],
  ['Why does Ruby use so much of my processor?', 'A calculating engine uses all the threads it is given until its time is up. Reduce Processor threads or Time per position on the Engine page. A lower Update limit and Give other apps priority make the detection more modest.'],
  ['Do I need a graphics card or an internet connection?', 'Neither. All three engines run on the processor and Ruby works offline. A graphics card with its own memory can speed up Maia-3.'],
  ['Can Ruby play the moves for me?', 'No. It has no function that clicks, drags or types.'],
]
const faq = `<section id="questions"><h2>Questions</h2>${each(questions, ([question, answer]) => fold(question, `<p>${answer}</p>`))}
<h3>Still stuck?</h3><p>Open an <a href="${site.issues}">issue on GitHub</a> and say which version of Windows you use, what you did and what happened. The entries from the Activity page help a lot, and so does a picture of the board. Check that nothing private is visible in it.</p></section>`

const list = [['requirements', 'What you need'], ['install', 'Install Ruby'], ['first-steps', 'First steps'], ['advisor', 'Use the advisor'], ['engine', 'Engine and strength'], ['settings', 'All settings'], ['configuration-files', 'Configuration files'], ['shortcuts', 'Shortcuts'], ['update', 'Update and remove'], ['build', 'Build it yourself'], ['troubleshooting', 'Troubleshooting'], ['questions', 'Questions']]

export const page = {
  title: 'Ruby documentation',
  description: 'Install Ruby, start the board detection, use the advisor, choose an engine and its strength, look up every setting and solve common problems.',
  body: `${head}<div class="reading wide">${contents(list)}<div class="column">${[requirements, install, first, advisor, engine, all, configurations, shortcuts, update, build, trouble, faq].join('\n')}</div></div>`,
}
