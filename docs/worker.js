// SPDX-License-Identifier: GPL-3.0-only
importScripts('engine.js', 'archive.js')

let source
const hex = async bytes => Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', bytes)),
  byte => byte.toString(16).padStart(2,'0')).join('')
const clean = value => value.replace(/[\\/:*?"<>|\x00-\x1f]/g, '-').replace(/^[.\s]+|[.\s]+$/g, '') || 'Untitled'
const number = n => String(n).padStart(2,'0')
const json = x => utf8.encode(JSON.stringify(x,null,2)+'\n')

async function scan(files) {
  source = null
  const bins = files.filter(f => /\.bin$/i.test(f.name))
  const metadata = files.filter(f => /\.json$/i.test(f.name))
  if (bins.length !== 1 || bins[0].size !== 1048576 || files.length !== 1 + metadata.length || metadata.length > 1)
    throw Error('Choose one 1 MiB .bin backup and, optionally, its matching .json file.')
  const file = bins[0]
  const flash = new Uint8Array(await file.arrayBuffer())
  const hash = await hex(flash)
  let sidecar
  if (metadata.length) {
    if (metadata[0].size > 1048576) throw Error('Check the backup JSON file.')
    sidecar = new Uint8Array(await metadata[0].arrayBuffer())
    let expected
    try { expected = JSON.parse(decoder.decode(sidecar)).sha256 } catch {}
    if (hash !== String(expected).toLowerCase()) throw Error('The backup does not match its JSON checksum.')
  }
  await identify(flash,file.name,hash,sidecar)
}

async function scanUSB(storage) {
  source = null
  if (!(storage instanceof Uint8Array) || storage.length !== 60*4096) throw Error('Incomplete USB transfer.')
  // The renderer expects flash offsets. This sparse view is never a recovery image.
  const flash = new Uint8Array(1048576).fill(255)
  flash.set(storage.subarray(0,57*4096),0xc2000)
  flash.set(storage.subarray(57*4096),0xfc000)
  await identify(flash,'FM-1')
}

async function identify(flash,label,hash,sidecar) {
  for (const version of [35,36]) {
    const mod = await engine(version)
    const catalog = run(mod,flash)
    if (catalog.projects.length) {
      if (source) throw Error('Mixed Blueberry save formats. Check the original backup.')
      source = {flash,mod,catalog,hash,sidecar,name:clean(label.replace(/\.bin$/i,''))}
    }
  }
  if (!source) throw Error('No readable Blueberry projects found.')
  postMessage({type:'ready',catalog:source.catalog, name:label, verified:!!sidecar})
}

function outputs(p, section, options) {
  const list = []
  if (options.stereo) list.push([0,'Stereo mix.wav'])
  if (options.stems !== 'off') {
    const info = section || p
    const tracks = section ? section.tracksWithNotes :
      [...new Set(p.sections.filter(s=>s.enabled).flatMap(s=>s.tracksWithNotes))].sort((a,b)=>a-b)
    for (const t of tracks) {
      const label = [number(t),clean(info.instruments[t-1]),clean(info.tracks[t-1])].join(' - ')
      list.push([t + (options.stems === 'dry' ? 8 : 0), 'Stems/'+label+'.wav'])
    }
  }
  for (const [i,fx] of ['Reverb','Delay','Chorus'].entries())
    if (options[fx.toLowerCase()]) list.push([17+i,'Send FX/'+fx+'.wav'])
  return list
}

async function exportProjects({options,slots}) {
  const {catalog,mod,flash,hash,sidecar,name} = source
  const zip = new Zip()
  if (hash) {
    await zip.add('Backup/'+name+'.bin',flash)
    if (sidecar) await zip.add('Backup/'+name+'.json',sidecar)
    await zip.add('Backup/SHA256.txt',utf8.encode(hash+'  '+name+'.bin\n'))
  }
  await zip.add('Library.json',json(catalog))
  if (catalog.failed || !catalog.directoryOK)
    await zip.add('Review.txt',utf8.encode('Some entries failed verification. Keep a full backup of the FM-1.'))
  const jobs = []
  for (const p of catalog.projects.filter(p => slots.includes(p.slot))) {
    const base = number(p.slot)+'  '+clean(p.name)+'/'
    const raw = run(mod,flash,p.slot)(p.bytes)
    if (crc32(raw) !== p.crc) throw Error('Project checksum failed.')
    await zip.add(base+clean(p.name)+'.blueberry',raw)
    const manifest = {format:catalog.format, project:p, sha256:await hex(raw), tailSeconds:6, options, audio:[]}
    for (const s of [null,...p.sections.filter(s=>s.events)]) {
      const label = s ? 'Section '+s.section+(s.enabled ? '' : ' (disabled)') : ''
      const group = {label}
      for (const [mode,path] of outputs(p,s,options)) {
        jobs.push({base,manifest,group,mode,path,section:s ? s.section.charCodeAt(0)-64 : 0})
      }
    }
    jobs.push({base,manifest})
  }
  let count = 0
  for (const [i,job] of jobs.entries()) {
    const {base,manifest,group,mode,path,section} = job
    if (!group) {
      await zip.add(base+'Project.json',json(manifest))
      continue
    }
    const p = manifest.project
    const name = group.label ? 'Sections/'+group.label+'/'+path : path
    const label = [p.name,group.label,path.split('/').pop().slice(0,-4)].filter(Boolean).join(' · ')
    postMessage({type:'progress',label,value:i/jobs.length})
    const {data,frames,peak} = run(mod,flash,p.slot,mode,section)
    if (group.frames && frames !== group.frames) throw Error('Track durations differ in '+p.name)
    group.frames = frames
    if (mode && !peak) continue
    await zip.add(base+name,data)
    manifest.audio.push({name,frames,peak})
    count++
  }
  postMessage({type:'done',blob:zip.finish(),count})
}

onmessage = async ({data}) => {
  try {
    if (data.storage) await scanUSB(data.storage)
    else if (data.files) await scan(data.files)
    else await exportProjects(data)
  } catch (err) {
    postMessage({type:'error',message:err.message || 'Cannot read this backup.'})
  }
}
