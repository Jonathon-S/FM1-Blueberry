// SPDX-License-Identifier: GPL-3.0-only
const $ = id => document.getElementById(id)
const effects = ['reverb','delay','chorus'].map($)
let worker, files, catalog, busy = false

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
  for (const id of ['options','projects','choose']) $(id).disabled = value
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
function load(list) {
  if (!list.length || busy) return
  worker?.terminate()
  files = Array.from(list)
  catalog = null
  resetDownload()
  $('selection').hidden = $('warning').hidden = true
  $('fileName').textContent = 'Choose or drop a .bin file'
  $('detail').textContent = 'Include its .json file to verify the checksum.'
  working(true)
  message('Checking backup…')
  worker = new Worker('./worker.js')
  worker.onerror = () => fail('Could not start the exporter. Reload and try again.')
  worker.onmessage = ({data}) => {
    if (data.type === 'error') return fail(data.message)
    if (data.type === 'ready') {
      catalog = data.catalog
      const projects = catalog.projects
      $('fileName').textContent = data.name
      $('detail').textContent = projects.length + (projects.length === 1 ? ' project' : ' projects') +
        (data.verified ? ' · Checksum verified' : ' · No checksum file')
      $('projects').replaceChildren(new Option('All projects','all'))
      for (const p of projects) $('projects').add(new Option(p.name+' · '+p.bpm+' BPM',p.slot))
      $('selection').hidden = projects.length === 1
      if (catalog.failed || !catalog.directoryOK) {
        $('warning').textContent = 'Some entries failed verification. Keep your original backup.'
        $('warning').hidden = false
      }
      working(false)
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
  worker.postMessage({files})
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
