// SPDX-License-Identifier: GPL-3.0-only
// Stored ZIP entries. Each Blob snapshots its own WAV before the next pass.
const utf8 = new TextEncoder()
const table = Uint32Array.from({length: 256}, (_, n) => {
  for (let i = 0; i < 8; i++) n = (n >>> 1) ^ ((n & 1) ? 0xedb88320 : 0)
  return n
})
function crc32(data) {
  let crc = -1
  for (let i = 0; i < data.length; i++) crc = (crc >>> 8) ^ table[(crc ^ data[i]) & 255]
  return (crc ^ -1) >>> 0
}

class Zip {
  parts = []
  index = []
  size = 0

  async add(path, data) {
    const name = utf8.encode(path)
    if (this.size + data.length > 1500 * 1024 * 1024)
      throw Error('Large export. Select fewer projects or use the Mac app.')
    const entry = new DataView(new ArrayBuffer(46))
    const now = new Date()
    entry.setUint32(0, 0x02014b50, true)
    entry.setUint16(4, 20, true)
    entry.setUint16(6, 20, true)
    entry.setUint16(8, 0x800, true)
    entry.setUint16(12, now.getHours() << 11 | now.getMinutes() << 5 | now.getSeconds() >> 1, true)
    entry.setUint16(14, (now.getFullYear()-1980) << 9 | (now.getMonth()+1) << 5 | now.getDate(), true)
    entry.setUint32(16, crc32(data), true)
    entry.setUint32(20, data.length, true)
    entry.setUint32(24, data.length, true)
    entry.setUint16(28, name.length, true)
    entry.setUint32(42, this.size, true)
    const header = new Uint8Array(30)
    header.set([0x50,0x4b,3,4])
    header.set(new Uint8Array(entry.buffer, 6, 26), 4)
    this.parts.push(header, name, new Blob([data]))
    this.index.push(entry, name)
    this.size += header.length + name.length + data.length
  }

  finish() {
    const end = new DataView(new ArrayBuffer(22))
    end.setUint32(0, 0x06054b50, true)
    end.setUint16(8, this.index.length/2, true)
    end.setUint16(10, this.index.length/2, true)
    end.setUint32(12, this.index.reduce((sum, b) => sum + b.byteLength, 0), true)
    end.setUint32(16, this.size, true)
    return new Blob([...this.parts, ...this.index, end], {type:'application/zip'})
  }
}
