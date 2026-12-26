const repository = 'https://github.com/woahwoahwoahwoahwoahwoah/ruby'

export const site = {
  address: 'https://woahwoahwoahwoahwoahwoah.github.io/ruby/',
  repository,
  releases: `${repository}/releases`,
  issues: `${repository}/issues`,
  file: path => `${repository}/blob/main/${path}`,
}

export const release = {
  version: '1.2.0',
  date: '2026-12-26',
  bytes: 547048014,
  sha256: 'c733e87c6d267a4e903d1b42e866010e493263c84e2ad9aa5f09845738bbb360',
  page: `${repository}/releases/tag/1.2.0`,
  download: `${repository}/releases/download/1.2.0/Ruby-1.2.0-windows-x64.zip`,
}

export const upcoming = false
