// SPDX-License-Identifier: GPL-3.0-only
// Use synthetic fixtures only. Serve ../docs locally, with no private files under it.
const {chromium} = require('playwright')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const crypto = require('node:crypto')
async function test() {
  const browser = await chromium.launch({executablePath:process.env.CHROME, headless:true})
  try {
    const page = await browser.newPage({viewport:{width:960,height:830}})
    page.setDefaultTimeout(60000)
    page.on('pageerror', e => {throw e})
    page.on('request', r => {assert.equal(r.method(),'GET')})
    page.on('console', log=>{ if (log.type()==='error') console.log(log.text()) })
    const url = process.env.TEST_URL || 'http://127.0.0.1:8774/'
    for (const [brand, mobile, midi, notice] of [
      ['Microsoft Edge',false,true,false], ['Google Chrome',true,true,true],
      ['Chromium',false,true,true], [null,false,true,true], [null,false,false,true]
    ]) {
      const other = await browser.newPage({viewport:{width:375,height:800}})
      await other.addInitScript(({brand,mobile,midi}) => {
        Object.defineProperty(navigator, 'userAgentData', {value:brand ? {brands:[{brand}],mobile} : undefined})
        Object.defineProperty(navigator,'usb',{value:undefined})
        if (!midi) Object.defineProperty(navigator,'requestMIDIAccess',{value:undefined})
      }, {brand,mobile,midi})
      await other.goto(url)
      assert.equal(await other.isVisible('#browserNotice'),notice)
      assert.equal(await other.isVisible('#connect'),midi)
      assert(await other.isEnabled('#choose'))
      if (!midi) {
        assert.match(await other.innerText('#browserNotice'), /Chrome or Edge/)
        await other.setInputFiles('#files','build/test35-PUYA.bin')
        await other.waitForSelector('#export:enabled')
        assert(await other.isVisible('#browserNotice') && await other.isHidden('#connect'))
        assert(await other.evaluate(()=>document.documentElement.scrollWidth===innerWidth))
      }
      await other.close()
    }
    await page.addInitScript(() => {
      Object.defineProperty(navigator,'usb',{value:{requestDevice(){throw Error('Unexpected USB request')}}})
    })
    await page.goto(url)
    assert(await page.isHidden('#browserNotice') && await page.isVisible('#connect'))
    await page.screenshot({path:'build/desktop.png'})
    assert(await page.isDisabled('#export'))
    const upload = file => page.setInputFiles('#files', file)
    async function waitFor(selector) {
      await page.waitForSelector(selector+', #status.error')
      if (await page.isVisible('#status.error')) throw Error(await page.innerText('#status'))
    }
    await upload({name:'wrong.bin',mimeType:'application/octet-stream',buffer:Buffer.alloc(15)})
    await page.waitForSelector('#status.error')
    assert(await page.isDisabled('#export'))
    const fixture = 'build/test35-PUYA.bin'
    const pair = (sha256) => ({name:'backup.json', mimeType:'application/json',buffer:Buffer.from(JSON.stringify({sha256}))})
    const backup = {name:'backup.bin',mimeType:'application/octet-stream',buffer:fs.readFileSync(fixture)}
    await upload([backup,pair('wrong')])
    await page.waitForSelector('#status.error')
    assert.match(await page.innerText('#status'),/checksum/)
    const hash = crypto.createHash('sha256').update(backup.buffer).digest('hex')
    async function save(name) {
      await page.click('#export')
      await waitFor('#save')
      const download=page.waitForEvent('download')
      await page.click('#save')
      await (await download).saveAs('build/'+name+'.zip')
      console.log(name,await page.innerText('#status'))
    }
    await require('./browser-usb.cjs')(page, waitFor, save)
    await page.reload()
    await require('./browser-midi.cjs')(page, waitFor, save)
    await upload([backup,pair(hash)])
    await waitFor('#export:enabled')
    assert.match(await page.innerText('#detail'),/verified/)
    await page.setViewportSize({width:375,height:800})
    assert(await page.evaluate(()=>document.documentElement.scrollWidth===innerWidth))
    await page.screenshot({path:'build/mobile.png',fullPage:true})
    await save('web35')
    await page.selectOption('#projects','1')
    await page.click('#mix')
    await page.click('#stems')
    await save('webData')
    await upload('build/disabled.bin')
    await waitFor('#export:enabled')
    await page.click('#stems')
    await page.click('#dry')
    await page.click('#sends')
    await page.click('#mix')
    await save('webDry')
    await page.click('#sends')
    await page.click('#wet')
    await upload('build/test36-PUYA.bin')
    await waitFor('#export:enabled')
    await save('web36')
  } finally { await browser.close() }
}
test().catch(e => {console.error(e);process.exitCode=1})
