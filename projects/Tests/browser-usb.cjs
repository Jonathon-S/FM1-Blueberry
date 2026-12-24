// SPDX-License-Identifier: GPL-3.0-only
// Use captured emulator responses when provided, otherwise synthetic storage.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const {crc32} = require('node:zlib')
function fixture(n) {
  const capture = process.env['USB_FRAMES_'+n]
  const image = fs.readFileSync(capture ? capture+'.bin' : 'build/test'+n+'-PUYA.bin')
  fs.writeFileSync('build/control'+n+'.bin',image)
  if (capture) return fs.readFileSync(capture)
  const frames = Buffer.alloc(16+960*272)
  frames.write('BBP1')
  frames.writeUInt16LE(65535,8)
  for (let i=0;i<960;i++) {
    const start = 16+i*272, addr = 0xc2000+i*256+(i>=912?4096:0)
    const block = image.subarray(addr,addr+256)
    frames.write('BBP1',start)
    frames.writeUInt16LE(i,start+8)
    frames.writeUInt32LE(crc32(block),start+12)
    block.copy(frames,start+16)
  }
  return frames
}
module.exports = async function testUSB(page,waitFor,save) {
  await page.evaluate(() => {
    navigator.usb.requestDevice = async ({filters}) => {
      if (filters.length!==1 || filters[0].vendorId!==0x1209 || filters[0].productId!==1) throw Error('Filter')
      let infoCount=0, corrupted=false
      window.dev = {
        ...filters[0], productName:mode==='other'?'Other':'FM1', configuration:{}, reads:0,
        async open(){this.opened=true}, async close(){this.opened=false},
        async controlTransferIn({requestType,recipient,request,value,index},length) {
          const info=value===65535
          if (!this.opened || requestType!=='vendor' || recipient!=='device' || request!==187 ||
              index!==0x4242 || length!==(info?16:272) || (!info && value>=960)) throw Error('Invalid request')
          this.reads++
          if (mode==='old') return {status:'stall'}
          if (info) infoCount++
          const start = info ? 0 : 16+value*272
          const data = new DataView(framesUSB.slice(start,start+length).buffer)
          if (mode==='busy') data.setUint16(10,1,true)
          if (mode==='changed' && infoCount===2) data.setUint32(4,data.getUint32(4,true)+2,true)
          if (value===17) {
            if (mode==='stop' || mode==='silent') return new Promise(()=>{})
            if (mode==='disconnect') throw new DOMException('Lost device','NetworkError')
            if (mode==='short') return {status:'ok',data:new DataView(data.buffer,0,22)}
            if (mode==='corrupt' || !corrupted) {data.setUint8(16,data.getUint8(16)^1);corrupted=true}
          }
          return {status:'ok',data}
        }
      }
      return dev
    }
  })
  async function connect(mode) {
    await page.evaluate(mode=>window.mode=mode,mode)
    await page.click('#connect')
  }
  for (const n of [35,36]) {
    await page.evaluate(b=>{window.framesUSB=Uint8Array.from(atob(b),c=>c.charCodeAt(0))},fixture(n).toString('base64'))
    if (n===35) {
      for (const [mode,match] of [['other',/Select/],['old',/0\.1\.11/],['busy',/Stop playback/],
        ['silent',/timed out/],['disconnect',/interrupted/],['short',/verification/],['corrupt',/verification/],['changed',/save interrupted/]]) {
        await connect(mode)
        await page.waitForSelector('#status.error')
        assert.match(await page.innerText('#status'),match)
        assert(await page.isDisabled('#export') && await page.evaluate(()=>!dev.opened))
      }
      await connect('stop')
      await page.click('#stop')
      await page.waitForFunction(()=>document.getElementById('status').textContent==='Stopped.')
      assert(await page.isDisabled('#export') && await page.evaluate(()=>!dev.opened))
    }
    await connect('transfer')
    await waitFor('#export:enabled')
    assert.match(await page.innerText('#hint'),/Safe to disconnect/)
    assert(await page.evaluate(()=>!dev.opened && dev.reads===963))
    await save('control'+n)
  }
}
