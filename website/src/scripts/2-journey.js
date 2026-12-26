const depth = document.getElementById('depth')
if (depth) {
  const depths = JSON.parse(document.getElementById('search-data').textContent)
  const lines = document.querySelector('[data-lines]')
  const answer = document.querySelector('.answer-board .answer')
  const parts = Object.fromEntries(['depth', 'nodes', 'note'].map(name => [name, document.querySelector(`[data-${name}]`)]))
  const last = depths.length
  let shown = '', timer = 0

  const show = value => {
    const now = depths[value - 1]
    depth.value = value
    depth.style.setProperty('--at', `${(value - 1) / (last - 1) * 100}%`)
    depth.setAttribute('aria-valuetext', `Depth ${value}, ${now.lines[0][2][0]}`)
    parts.depth.textContent = value
    parts.nodes.textContent = `${now.nodes.toLocaleString('en-US')} positions`
    parts.note.textContent = now.note
    lines.innerHTML = now.lines.map(([, score, [san, ...line]]) => `<li><b>${san}</b><span>${line.join(' ')}</span><em>${signed(score)}</em></li>`).join('')
    const [move] = now.lines[0]
    answer.innerHTML = arrows([{ move, size: 1.6 }])
    if (move !== shown && shown && !matchMedia('(prefers-reduced-motion: reduce)').matches)
      answer.firstChild.animate([{ opacity: .1 }, { opacity: 1 }], { duration: 220, easing: 'ease-out' })
    shown = move
  }
  const stop = () => clearInterval(timer)
  depth.addEventListener('input', () => { stop(); show(Number(depth.value)) })
  depth.addEventListener('pointerdown', stop)

  const play = () => {
    parts.note.removeAttribute('aria-live')
    let value = 0
    timer = setInterval(() => {
      show(++value)
      if (value < last) return
      stop()
      parts.note.setAttribute('aria-live', 'polite')
    }, 330)
  }
  if (!matchMedia('(prefers-reduced-motion: reduce)').matches)
    new IntersectionObserver((seen, watcher) => {
      if (!seen.some(entry => entry.isIntersecting)) return
      watcher.disconnect()
      setTimeout(() => { if (Number(depth.value) === last && document.activeElement !== depth) play() }, 1700)
    }, { threshold: .6 }).observe(depth)
}
