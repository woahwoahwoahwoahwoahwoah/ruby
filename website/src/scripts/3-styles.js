const styleData = document.getElementById('style-data')
if (styleData) {
  const { parts, styles } = JSON.parse(styleData.textContent)
  const find = name => document.querySelector(`[data-style-${name}]`)
  const bars = [...find('bars').children]
  const answer = document.querySelector('.character-board .answer')
  document.querySelector('.picker').addEventListener('change', event => {
    const style = styles[event.target.value]
    find('name').textContent = style.name
    find('note').textContent = style.note
    answer.innerHTML = arrows([{ move: style.move, label: signed(style.score) }])
    parts.forEach((part, i) => {
      const value = style.profile[i], bar = bars[i].children[1]
      bars[i].className = value ? '' : 'none'
      bar.style.setProperty('--from', `${50 + Math.min(value, 0) / 2}%`)
      bar.style.setProperty('--long', `${Math.abs(value) / 2}%`)
      bars[i].children[2].textContent = (value > 0 ? '+' : value < 0 ? '\u2212' : '') + Math.abs(value)
    })
  })
}
