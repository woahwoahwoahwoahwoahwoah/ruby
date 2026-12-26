const squares = document.querySelector('.squares')
if (squares) {
  const men = JSON.parse(document.getElementById('men').textContent)
  const lit = document.querySelector('.bitboard .attacks')
  const cells = [...document.querySelector('.bits').children]
  const tell = (name, text) => document.querySelector(`[data-bit="${name}"]`).textContent = text
  squares.addEventListener('click', event => {
    const button = event.target.closest('button')
    if (!button) return
    const from = Number(button.dataset.square), found = attacksOf(men, from)
    squares.querySelector('[aria-pressed=true]').setAttribute('aria-pressed', false)
    button.setAttribute('aria-pressed', true)
    lit.innerHTML = found.map(square => `<rect x="${square % 8 * 100}" y="${(square >> 3) * 100}" width="100" height="100"/>`).join('')
      + `<rect class="from" x="${from % 8 * 100 + 3}" y="${(from >> 3) * 100 + 3}" width="94" height="94"/>`
    cells.forEach((cell, i) => {
      cell.className = found.includes(i) ? 'set' : ''
      cell.textContent = found.includes(i) ? 1 : 0
    })
    tell('piece', nameOf(men, from))
    tell('count', found.length === 1 ? '1 square' : `${found.length} squares`)
    tell('hex', numberOf(found))
  })
}
