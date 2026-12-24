// SPDX-License-Identifier: GPL-3.0-only
// Blueberry 0.1.9 read-only SysEx. Never enter the USB storage loader.
function fm1Port(ports) {
  const devices = [...ports.values()].filter(port => port.state === 'connected' &&
    /^(?:(?:M-VAVE |MELODEE )?FM-?1(?: BLUEBERRY)?|BLUEBERRY)(?: (?:MIDI|PORT)(?: [0-9]+)?)?$/i
      .test(port.name?.trim().replace(/\s+/g,' ')))
  if (devices.length > 1) throw Error('Connect just one FM-1 and try again.')
  if (!devices.length) throw Error('FM-1 not found. Check the USB cable and leave the FM-1 in normal mode.')
  return devices[0]
}

function unpackBlock(data) {
  if (data.length !== 162 || data[161] !== 0xf7 || data[160] > 63) return
  const bytes = new Uint8Array(132)
  let bits = 0, count = 0, n = 0
  for (let i = 10; i < 161; i++) {
    if (data[i] > 127) return
    bits |= data[i] << count
    count += 7
    if (count >= 8) {
      bytes[n++] = bits
      bits >>>= 8
      count -= 8
    }
  }
  const body = bytes.subarray(0,128)
  if (crc32(body) === new DataView(bytes.buffer).getUint32(128,true)) return body
}

async function readFM1(signal, progress) {
  if (!navigator.requestMIDIAccess) throw Error('For USB, open this page in desktop Chrome or Edge.')
  let midi
  try { midi = await navigator.requestMIDIAccess({sysex:true}) }
  catch { throw Error('Allow MIDI access including SysEx in your browser, then try again.') }
  signal.throwIfAborted()
  const input = fm1Port(midi.inputs), output = fm1Port(midi.outputs)
  const session = 1 + crypto.getRandomValues(new Uint16Array(1))[0] % 16383
  const prefix = [0xf0,0x7d,66,66,1,session & 127,session >> 7]
  const blocks = 1920
  const storage = new Uint8Array(blocks * 128)
  try {
    await input.open()
    await output.open()
    signal.throwIfAborted()
    await new Promise((resolve,reject) => {
      let block = 0, attempts = 0, timer
      function finish(error) {
        clearTimeout(timer)
        input.onmidimessage = input.onstatechange = output.onstatechange = null
        signal.removeEventListener('abort', cancel)
        if (error) reject(error)
        else resolve()
      }
      const cancel = () => finish(signal.reason)
      signal.addEventListener('abort',cancel)
      function check() {
        if (input.state !== 'connected' || output.state !== 'connected')
          finish(Error('FM-1 disconnected. Reconnect and try again.'))
      }
      input.onstatechange = output.onstatechange = check
      function request() {
        clearTimeout(timer)
        if (++attempts > 3) return finish(Error(block ? 'Transfer interrupted. Please reconnect.' :
          'FM-1 detected, but no reply. Check that it’s in normal mode and reconnect the USB cable. If you’re using Blueberry 0.1.9 or later and it still times out, try the Mac app.'))
        timer = setTimeout(request, 900)
        try { output.send([...prefix,block & 127,block >> 7,0xf7]) }
        catch { finish(Error('Could not send to the FM-1. Check the USB connection.')) }
      }
      input.onmidimessage = ({data}) => {
        if (data.length < 11 || !prefix.every((v,i) => data[i] === (i === 4 ? 2 : v)) ||
            data[7] !== (block & 127) || data[8] !== (block >> 7)) return
        if (data[9]) return finish(Error([
          '', 'Stop playback and wait for the FM-1 to finish saving, then try again.',
          'Transfer expired or the saved data changed. Please try again.'
        ][data[9]] || 'The FM-1 could not read its project storage.'))
        const body = unpackBlock(data)
        if (!body) return request()
        storage.set(body,block*128)
        attempts = 0
        if (++block % 16 === 0 || block === 1) progress(block/blocks)
        if (block === blocks) finish()
        else request()
      }
      request()
    })
    return storage
  } finally {
    await Promise.allSettled([input.close(),output.close()])
  }
}
