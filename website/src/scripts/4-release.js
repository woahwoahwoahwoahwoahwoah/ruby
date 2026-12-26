const places = name => document.querySelectorAll(`[data-release="${name}"]`)
if (places('download').length || document.querySelector('.next')) {
  const known = document.body.dataset.version
  const fill = release => {
    const file = release.assets.find(asset => asset.name.endsWith('.zip'))
    if (!file) return
    places('version').forEach(place => place.textContent = release.tag_name)
    places('download').forEach(place => place.href = file.browser_download_url)
    places('file').forEach(place => place.textContent = file.name)
    places('size').forEach(place => place.textContent = `${Math.round(file.size / 1e6)} MB`)
    places('sha').forEach(place => place.textContent = file.digest?.replace('sha256:', '') ?? 'See the release page')
    places('date').forEach(place => {
      place.dateTime = release.published_at
      place.textContent = new Date(release.published_at).toLocaleDateString('en-US', { year: 'numeric', month: 'long', day: 'numeric' })
    })
    document.body.classList.toggle('released', release.tag_name.localeCompare(known, 'en', { numeric: true }) > 0)
  }
  fetch('https://api.github.com/repos/woahwoahwoahwoahwoahwoah/ruby/releases/latest')
    .then(answer => answer.ok ? answer.json() : Promise.reject(answer.status))
    .then(fill)
    .catch(() => {})
}
