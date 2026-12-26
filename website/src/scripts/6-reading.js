const contents = document.querySelector('.contents')
if (contents) {
  const toggle = contents.querySelector('.contents-toggle')
  const open = state => toggle.setAttribute('aria-expanded', state)
  toggle.addEventListener('click', () => open(toggle.getAttribute('aria-expanded') !== 'true'))
  contents.addEventListener('click', event => event.target.closest('a') && open(false))
  document.addEventListener('click', event => event.target.closest('.contents') || open(false))
  contents.addEventListener('keydown', event => {
    if (event.key !== 'Escape') return
    open(false)
    toggle.focus()
  })

  const links = [...contents.querySelectorAll('a')]
  const parts = links.map(link => document.getElementById(link.hash.slice(1)))
  const mark = () => {
    const line = innerHeight * .32
    const bottom = innerHeight + scrollY >= document.documentElement.scrollHeight - 4
    const now = bottom ? parts.length - 1 : parts.findLastIndex(part => part.getBoundingClientRect().top <= line)
    links.forEach((link, i) => i === now ? link.setAttribute('aria-current', 'true') : link.removeAttribute('aria-current'))
  }
  let waiting = false
  addEventListener('scroll', () => {
    if (waiting) return
    waiting = true
    requestAnimationFrame(() => { waiting = false; mark() })
  }, { passive: true })
  mark()
}

for (const code of document.querySelectorAll('.code')) {
  const button = document.createElement('button')
  button.type = 'button'
  button.textContent = 'Copy'
  button.addEventListener('click', async () => {
    try {
      await navigator.clipboard.writeText(code.querySelector('pre').innerText.trim())
      button.textContent = 'Copied'
    } catch {
      button.textContent = 'Press Ctrl+C'
      getSelection().selectAllChildren(code.querySelector('pre'))
    }
    setTimeout(() => button.textContent = 'Copy', 2000)
  })
  code.append(button)
}
