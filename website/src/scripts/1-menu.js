const menu = document.querySelector('.menu')
const tabs = document.querySelector('.tabs')
const showMenu = open => {
  menu.setAttribute('aria-expanded', open)
  tabs.classList.toggle('open', open)
}
menu.addEventListener('click', () => showMenu(menu.getAttribute('aria-expanded') !== 'true'))
addEventListener('keydown', event => {
  if (event.key !== 'Escape' || menu.getAttribute('aria-expanded') !== 'true') return
  showMenu(false)
  menu.focus()
})
document.addEventListener('click', event => {
  if (!event.target.closest('.bar')) showMenu(false)
  else if (event.target.closest('.tabs a')) showMenu(false)
})
