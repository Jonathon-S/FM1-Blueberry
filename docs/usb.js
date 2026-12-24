// SPDX-License-Identifier: GPL-3.0-only
// Device-level vendor IN only. Leave configuration, audio and MIDI interfaces alone.
async function readUSB(signal, progress) {
  const filter = {vendorId:0x1209, productId:1}
  const device = await navigator.usb.requestDevice({filters:[filter]}).catch(error => {
    if (error.name === 'NotFoundError') throw Error('No device selected. Connect your FM-1 and choose FM1.')
    throw Error('Allow USB access in Chrome or Edge, then try again.')
  })
  signal.throwIfAborted()
  // This vendor/product pair is shared by other devices.
  if (device.vendorId !== filter.vendorId || device.productId !== filter.productId || !/^(?:Melodee )?FM-?1$/i.test(device.productName))
    throw Error('Select the device named FM1 in normal mode.')
  const pages = 960, info = 0xffff
  let epoch
  async function request(setup, size) {
    let timer, stop
    const interrupted = new Promise((_, reject) => {
      stop = () => reject(signal.reason)
      signal.addEventListener('abort', stop, {once:true})
      timer = setTimeout(() => reject(Error('USB timed out. Reconnect the FM-1 and try again.')), 4000)
    })
    try {
      return await Promise.race([device.controlTransferIn(setup,size), interrupted])
    } finally {
      clearTimeout(timer)
      signal.removeEventListener('abort', stop)
    }
  }
  async function read(page) {
    const size = page === info ? 16 : 272
    const setup = {requestType:'vendor',recipient:'device',request:0xbb,value:page,index:0x4242}
    for (let attempt = 0; attempt < 3; attempt++) {
      signal.throwIfAborted()
      const {status,data} = await request(setup,size)
      signal.throwIfAborted()
      if (status === 'stall' && epoch === undefined)
        throw Error('WebUSB requires Blueberry 0.1.11 or later.' +
          (hasMidi ? ' For 0.1.9 or 0.1.10, choose Use MIDI.' : ' For earlier firmware, use the Mac app.'))
      if (status !== 'ok' || !data || data.byteLength < 16) throw Error('USB read interrupted. Reconnect the FM-1.')
      if (data.getUint32(0,true) !== 0x31504242 || data.getUint16(8,true) !== page)
        throw Error('Unexpected USB reply. Check the FM-1 firmware.')
      const state = data.getUint16(10,true)
      if (state === 1) throw Error('Stop playback and wait for saving to finish, then try again.')
      if (state) throw Error('The FM-1 could not read project storage.')
      const current = data.getUint32(4,true)
      if (epoch === undefined) epoch = current
      if (current !== epoch || (current & 1)) throw Error('A save interrupted the transfer. Please try again.')
      if (data.byteLength !== size) continue
      if (page === info) return
      const payload = new Uint8Array(data.buffer,data.byteOffset+16,256)
      if (crc32(payload) === data.getUint32(12,true)) return payload
    }
    throw Error('USB data failed verification. Check the cable and try again.')
  }
  try {
    await device.open()
    if (!device.configuration) throw Error('Reconnect the FM-1 in normal mode.')
    await read(info)
    const storage = new Uint8Array(pages*256)
    for (let i=0; i<pages; i++) {
      storage.set(await read(i),i*256)
      if (i%8 === 0) progress((i+1)/pages)
    }
    await read(info)
    progress(1)
    return storage
  } catch (error) {
    if (error instanceof DOMException && !signal.aborted)
      throw Error('USB connection interrupted. Check the cable and close other USB tools.')
    throw error
  } finally {
    if (device.opened) await device.close()
  }
}
