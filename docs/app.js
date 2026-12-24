// SPDX-License-Identifier: GPL-3.0-only
const $ = id => document.getElementById(id)
const effects = ['reverb','delay','chorus'].map($)
let worker, files, transfer, catalog, busy = false

// The normal USB control pipe and the older MIDI transport are independent.
const hasUSB = typeof navigator.usb?.requestDevice === 'function'
const defaultHint = hasUSB ? $('hint').textContent :
  'Stop playback, save and allow MIDI access when prompted.'
const hasMidi = typeof navigator.requestMIDIAccess === 'function'
const browser = navigator.userAgentData
const recommended = browser && !browser.mobile &&
  browser.brands.some(({brand}) => brand === 'Google Chrome' || brand === 'Microsoft Edge')
$('browserNotice').hidden = (hasUSB || hasMidi) && recommended
$('connect').hidden = $('hint').hidden = !hasUSB && !hasMidi
$('midi').hidden = !hasUSB || !hasMidi
$('hint').textContent = defaultHint
if (!hasUSB) $('version').textContent = hasMidi ? 'Blueberry 0.1.9+ for MIDI' : ''

function message(text = '', error = false) {
  $('status').textContent = text
  $('status').hidden = !text
  $('status').classList.toggle('error', error)
}
function resetDownload() {
  if ($('save').href) URL.revokeObjectURL($('save').href)
  $('save').removeAttribute('href')
  $('save').hidden = true
  $('export').hidden = busy
  if (catalog) message()
}
function working(value) {
  busy = value
  for (const id of ['options','projects','choose','connect','midi']) $(id).disabled = value
  $('export').disabled = !catalog
  $('export').hidden = value
  $('stop').hidden = !value
  $('progress').hidden = !value
  $('progress').removeAttribute('value')
}
function fail(text) {
  working(false)
  message(text,true)
}
function load(list, viaMidi = false) {
  if (!list.length || busy) return
  worker?.terminate()
  const direct = list instanceof Uint8Array
  files = direct ? list : Array.from(list)
  catalog = null
  $('hint').textContent = defaultHint
  $('connect').textContent = 'Connect FM-1 via USB'
  resetDownload()
  $('selection').hidden = $('warning').hidden = true
  $('fileName').textContent = 'Open a .bin backup'
  $('detail').textContent = 'Include its .json file to verify the checksum.'
  working(true)
  message(direct ? 'Transfer complete. Checking projects…' : 'Checking backup…')
  worker = new Worker('./worker.js?v=019')
  worker.onerror = () => fail('Could not start the exporter. Reload and try again.')
  worker.onmessage = ({data}) => {
    if (data.type === 'error') return fail(data.message)
    if (data.type === 'ready') {
      catalog = data.catalog
      const projects = catalog.projects
      $('fileName').textContent = direct ? 'Open a .bin backup' : data.name
      $(direct ? 'hint' : 'detail').textContent = projects.length + (projects.length === 1 ? ' project' : ' projects') +
        (direct ? ' · Safe to disconnect' : data.verified ? ' · Checksum verified' : ' · No checksum file')
      $('projects').replaceChildren(new Option('All projects','all'))
      for (const p of projects) $('projects').add(new Option(p.name+' · '+p.bpm+' BPM',p.slot))
      $('selection').hidden = projects.length === 1
      if (catalog.failed || !catalog.directoryOK) {
        $('warning').textContent = direct ? 'Some entries failed verification. Make a full backup with the Mac app.' :
          'Some entries failed verification. Keep your original backup.'
        $('warning').hidden = false
      }
      working(false)
      if (direct && !(viaMidi && hasUSB)) $('connect').textContent = 'Read FM-1 again'
      message()
    } else if (data.type === 'progress') {
      $('progress').value = data.value
      message(data.label)
    } else if (data.type === 'done') {
      working(false)
      $('export').hidden = true
      $('save').href = URL.createObjectURL(data.blob)
      $('save').hidden = false
      message('Export ready · '+data.count+' WAV '+(data.count === 1 ? 'file' : 'files')+' · '+(data.blob.size/1048576).toFixed(1)+' MB')
    }
  }
  worker.postMessage(direct ? {storage:files} : {files})
}
$('choose').onclick = () => $('files').click()
$('files').onchange = event => { load(event.target.files); event.target.value = '' }
window.ondragover = event => { event.preventDefault(); $('choose').classList.add('drag') }
window.ondragleave = () => $('choose').classList.remove('drag')
window.ondrop = event => { event.preventDefault(); window.ondragleave(); load(event.dataTransfer.files) }
$('options').onchange = event => {
  $('mode').hidden = !$('stems').checked
  if (event.target === $('sends')) effects.forEach(el => {el.checked = $('sends').checked})
  const count = effects.filter(el => el.checked).length
  $('sends').checked = count === 3
  $('sends').indeterminate = count > 0 && count < 3
  resetDownload()
}
$('projects').onchange = resetDownload
$('stop').onclick = () => {
  if (transfer) return transfer.abort()
  worker.terminate()
  working(false)
  if (catalog) load(files)
  else message('Stopped.')
}
$('export').onclick = () => {
  if (busy || !catalog) return
  working(true)
  message('Saving projects…')
  const options = {stereo:$('mix').checked, stems:!$('stems').checked ? 'off' : $('dry').checked ? 'dry' : 'wet'}
  effects.forEach(el => {options[el.id] = el.checked})
  const selected = $('projects').value
  const slots = selected === 'all' ? catalog.projects.map(p => p.slot) : [Number(selected)]
  worker.postMessage({options,slots})
}

async function connect(read) {
  if (busy) return
  transfer = new AbortController()
  const previousHint = $('hint').textContent
  $('hint').textContent = 'Keep the FM-1 connected until the transfer finishes.'
  $('save').hidden = true
  working(true)
  message(read === readUSB ? 'Select FM1 and click Connect.' : 'Connecting to the FM-1…')
  try {
    const data = await read(transfer.signal, value => {
      $('progress').value = value
      message('Reading projects · '+Math.round(value * 100)+'%')
    })
    transfer.signal.throwIfAborted()
    working(false)
    load(data, read === readFM1)
  } catch (error) {
    const stopped = transfer.signal.aborted
    working(false)
    $('hint').textContent = previousHint
    if ($('save').href) {
      $('save').hidden = false
      $('export').hidden = true
    }
    message(stopped ? 'Stopped.' : error.message, !stopped)
  } finally {
    transfer = null
  }
}
$('connect').onclick = () => connect(hasUSB ? readUSB : readFM1)
$('midi').onclick = () => connect(readFM1)
