// Which firmware the installer has. The pages workflow puts it in fw/ (fw/tools/webflash.sh): GitHub's own downloads
// can't be fetched from another site.
const release = document.querySelector('#release')

try {
  const r = await fetch('fw/version.json', { cache: 'no-cache' })
  if (!r.ok) {
    throw new Error(r.status)
  }
  const { version, url } = await r.json()
  const a = document.createElement('a')
  a.href = url
  a.textContent = version
  release.append('Version ', a)
} catch (_) {
  document.querySelector('#install').hidden = true
  release.textContent = "The firmware didn't load. Reload the page to try again."
}
