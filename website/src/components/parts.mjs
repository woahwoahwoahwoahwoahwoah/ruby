import { readFileSync } from 'node:fs'
import { release, site, upcoming } from '../site.mjs'

export const data = name => JSON.parse(readFileSync(new URL(`../data/${name}.json`, import.meta.url), 'utf8'))
export const each = (list, draw) => list.map(draw).join('')
export const count = number => number.toLocaleString('en-US')

const small = readFileSync(new URL('../../../assets/ruby-small.svg', import.meta.url), 'utf8').trim()
let marks = 0
export function logo(size) {
  const own = `r${++marks}`
  return small.replace(/id="f/g, `id="${own}`).replace(/url\(#f/g, `url(#${own}`).replace('<svg', `<svg class="logo" width="${size}" height="${size}" aria-hidden="true"`)
}

export const next = upcoming ? '<span class="next" title="Not part of the current download yet">Next version</span>' : ''

export const download = (text = 'Download for Windows') => `<a class="button" data-release="download" href="${release.download}">${text}</a>`
export const github = (text = 'View on GitHub') => `<a class="button plain" href="${site.repository}">${text}</a>`

export const table = (heads, rows, kind = '') => `<div class="scroll"><table class="${kind}"><thead><tr>${each(heads, head => head ? `<th scope="col">${head}</th>` : '<td></td>')}</tr></thead>`
  + `<tbody>${each(rows, row => `<tr>${each(row, (cell, i) => i ? `<td data-head="${heads[i]}">${cell}</td>` : `<th scope="row">${cell}</th>`)}</tr>`)}</tbody></table></div>`

export function shot(name, alt, { sizes = '(min-width: 1100px) 900px, 94vw', part } = {}) {
  const full = `assets/images/${name}`
  const narrow = part ? `<source media="(max-width: 700px)" srcset="${full}-part.webp" width="${part[0]}" height="${part[1]}">` : ''
  return `<a class="shot" href="${full}.webp" title="Open at full size"><picture>${narrow}<img src="${full}-1080.webp" srcset="${full}-1080.webp 1080w, ${full}.webp 2160w" sizes="${sizes}" width="1080" height="676" alt="${alt}" loading="lazy" decoding="async"></picture></a>`
}
export const picture = (name, alt, width, height) => `<img src="assets/images/${name}.webp" width="${width}" height="${height}" alt="${alt}" loading="lazy" decoding="async">`

export const contents = groups => `<nav class="contents" aria-label="On this page"><button class="contents-toggle" type="button" aria-expanded="false">On this page</button><ul>`
  + each(groups, ([id, title]) => `<li><a href="#${id}">${title}</a></li>`) + '</ul></nav>'
