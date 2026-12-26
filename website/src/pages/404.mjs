import { board } from '../components/board.mjs'

export const page = {
  title: 'Page not found, Ruby',
  description: 'This page does not exist.',
  body: `<div class="lost wide"><div><h1>This square is empty</h1><p class="lead">There is no page at this address. Maybe it moved, or the link has a typo.</p><p class="actions"><a class="button" href="index.html">Go to the overview</a><a class="button plain" href="docs.html">Documentation</a></p></div>
${board('8/8/8/8/8/8/8/4K3 w - - 0 1', { label: 'A chessboard with a lonely white king' })}</div>`,
}
