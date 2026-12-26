import { cp, mkdir, readFile, readdir, rm, writeFile } from 'node:fs/promises'
import { fileURLToPath } from 'node:url'
import path from 'node:path'
import { layout } from './src/components/layout.mjs'
import { site } from './src/site.mjs'

const root = path.dirname(fileURLToPath(import.meta.url))
const from = (...parts) => path.join(root, 'src', ...parts)
const to = (...parts) => path.join(root, 'public', ...parts)
const pages = ['index', 'features', 'engine', 'docs', '404']

const joined = async (folder, names) => (await Promise.all(names.map(name => readFile(from(folder, name), 'utf8')))).join('\n')
const smaller = css => css.replace(/\s*\n\s*/g, '').replace(/\s*([{};,>])\s*/g, '$1').replace(/:\s+/g, ':').replace(/;}/g, '}')

await mkdir(to(), { recursive: true })
for (const name of await readdir(to())) await rm(to(name), { recursive: true, force: true })
await mkdir(to('assets'))

const styles = await joined('styles', ['tokens.css', 'base.css', 'parts.css', 'journey.css', 'overview.css', 'engine.css', 'reading.css'])
await writeFile(to('assets', 'site.css'), smaller(styles))

const shared = (await joined('components', ['arrows.mjs', 'bits.mjs'])).replace(/^export /gm, '')
const script = await joined('scripts', (await readdir(from('scripts'))).sort())
await writeFile(to('assets', 'site.js'), `(() => {\n'use strict'\n${shared}\n${script}\n})()\n`)

await cp(from('fonts'), to('assets', 'fonts'), { recursive: true })
await cp(from('images'), to('assets', 'images'), { recursive: true })
await cp(path.join(root, '..', 'assets', 'ruby.svg'), to('assets', 'ruby.svg'))
await cp(path.join(root, '..', 'assets', 'ruby.ico'), to('favicon.ico'))

for (const name of pages) {
  const { page } = await import(`./src/pages/${name}.mjs`)
  await writeFile(to(`${name}.html`), await layout({ ...page, name }))
}

const listed = pages.filter(name => name !== '404').map(name => `<url><loc>${site.address}${name === 'index' ? '' : `${name}.html`}</loc></url>`)
await writeFile(to('sitemap.xml'), `<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">${listed.join('')}</urlset>\n`)
await writeFile(to('.nojekyll'), '')
console.log(`${pages.length} pages in ${to()}`)
