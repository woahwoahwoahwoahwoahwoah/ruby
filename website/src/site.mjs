const repository = 'https://github.com/woahwoahwoahwoahwoahwoah/ruby'

export const site = {
  address: 'https://woahwoahwoahwoahwoahwoah.github.io/ruby/',
  repository,
  releases: `${repository}/releases`,
  issues: `${repository}/issues`,
  file: path => `${repository}/blob/main/${path}`,
}

export const release = {
  version: '1.1.0',
  date: '2026-12-25',
  bytes: 546749298,
  sha256: '06b7944571e053a019ec79cc3745ee866f83060afeb750f66d2b19a0f75843c3',
  page: `${repository}/releases/tag/1.1.0`,
  download: `${repository}/releases/download/1.1.0/Ruby-1.1.0-windows-x64.zip`,
}

export const upcoming = true
