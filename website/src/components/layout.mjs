import { release, site } from '../site.mjs'
import { pieces } from './board.mjs'
import { each, logo } from './parts.mjs'

const links = [['index', 'Overview'], ['features', 'Features'], ['engine', 'Engine'], ['docs', 'Documentation']]
const home = new URL(site.address).pathname
const quoted = text => text.replace(/&/g, '&amp;').replace(/"/g, '&quot;')

const header = name => `<header class="bar"><div class="bar-inner">
<a class="brand" href="index.html" aria-label="Ruby, overview">${logo(26)}<span>Ruby</span></a>
<button class="menu" type="button" aria-expanded="false" aria-controls="menu"><span class="menu-lines" aria-hidden="true"></span><span class="menu-word">Menu</span></button>
<nav class="tabs" id="menu" aria-label="Main">${each(links, ([to, text]) => `<a href="${to}.html"${to === name ? ' aria-current="page"' : ''}>${text}</a>`)}<a href="${site.repository}">GitHub</a></nav>
<a class="button bar-download" href="index.html#download">Download</a>
</div></header>`

const footer = `<footer class="foot"><div class="wide foot-inner">
<div class="foot-brand">${logo(44)}<p><strong>Ruby</strong> finds the chessboard on your screen, reads the position and shows what a chess engine would play.</p></div>
<nav aria-label="Footer"><a href="${site.repository}">GitHub</a><a href="docs.html">Documentation</a><a href="index.html#download">Download</a><a href="${site.issues}">Report a problem</a></nav>
<p class="foot-legal">© 2026 the author of Ruby. Free software under the <a href="${site.file('LICENSE')}">GNU General Public License 3.0</a>. Ruby is not affiliated with the Stockfish developers, the CSSLab in Toronto or any chess site.</p>
</div></footer>`

const facts = {
  '@context': 'https://schema.org', '@type': 'SoftwareApplication', name: 'Ruby', applicationCategory: 'GameApplication',
  operatingSystem: 'Windows 10, Windows 11', softwareVersion: release.version, datePublished: release.date, url: site.address,
  downloadUrl: release.download, codeRepository: site.repository, license: 'https://www.gnu.org/licenses/gpl-3.0.html',
  offers: { '@type': 'Offer', price: '0', priceCurrency: 'USD' }, screenshot: `${site.address}assets/images/advisor.webp`,
}

export async function layout({ name, title, description, body, kind = '' }) {
  const address = `${site.address}${name === 'index' ? '' : `${name}.html`}`
  return `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
${name === '404' ? `<script>if (location.pathname.startsWith('${home}')) document.write('<base href="${home}">')</script>` : ''}
<title>${title}</title>
<meta name="description" content="${quoted(description)}">
${name === '404' ? '<meta name="robots" content="noindex">' : `<link rel="canonical" href="${address}">`}
<meta property="og:type" content="website">
<meta property="og:title" content="${quoted(title)}">
<meta property="og:description" content="${quoted(description)}">
<meta property="og:url" content="${address}">
<meta property="og:image" content="${site.address}assets/images/preview.png">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="The Ruby logo and a chessboard on which Ruby shows the move Bxh7+">
<meta name="twitter:card" content="summary_large_image">
<meta name="theme-color" content="#121013">
<meta name="color-scheme" content="dark">
<link rel="icon" href="favicon.ico" sizes="32x32">
<link rel="icon" href="assets/ruby.svg" type="image/svg+xml">
<link rel="stylesheet" href="assets/site.css">
<script src="assets/site.js" defer></script>
<noscript><style>.menu, .contents-toggle { display: none } .tabs { position: static; flex-direction: row; flex-wrap: wrap; visibility: visible; opacity: 1; transform: none; background: none; border: 0 } .bar { height: auto } .contents ul { display: block; position: static }</style></noscript>
${name === 'index' ? `<script type="application/ld+json">${JSON.stringify(facts)}</script>` : ''}
</head>
<body class="${kind}" data-version="${release.version}">
<a class="skip" href="#main">Skip to the content</a>
${pieces}
${header(name)}
<main id="main">
${body}
</main>
${footer}
</body>
</html>
`
}
