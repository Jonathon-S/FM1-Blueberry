// SPDX-License-Identifier: GPL-3.0-only
// A fresh instance per pass resets the transport, buses and delay lines.
const decoder = new TextDecoder()
const modules = new Map()
async function engine(format) {
  if (!modules.has(format)) {
    const response = await fetch('./blueberry' + format + '.wasm')
    if (!response.ok) throw Error('Could not load the Blueberry renderer. Reload and try again.')
    modules.set(format, await WebAssembly.compile(await response.arrayBuffer()))
  }
  return modules.get(format)
}

function run(module, flash, slot = -1, mode = -1, section = 0) {
  let out = '', error = ''
  // No filesystem, USB or network imports. Only stdout and stderr are writable.
  const unsupported = () => 8
  const wasi = {
    fd_close: unsupported, fd_fdstat_get: unsupported, fd_prestat_get: unsupported,
    fd_prestat_dir_name: unsupported, fd_seek: unsupported, poll_oneoff: unsupported,
    proc_exit() { throw Error(error.trim() || 'Invalid Blueberry project.') },
    fd_write(fd, ptr, count, written) {
      if (fd !== 1 && fd !== 2) return 8
      const memory = api.memory.buffer
      const vec = new Uint32Array(memory, ptr, count * 2)
      let size = 0
      for (let i = 0; i < vec.length; i += 2) {
        const text = decoder.decode(new Uint8Array(memory, vec[i], vec[i + 1]))
        if (fd === 1) out += text
        else error += text
        size += vec[i + 1]
      }
      new DataView(memory).setUint32(written, size, true)
      return 0
    }
  }
  const api = new WebAssembly.Instance(module, {wasi_snapshot_preview1: wasi}).exports
  api._initialize()
  new Uint8Array(api.memory.buffer, api.input_buffer(), 1048576).set(flash)
  const address = api.process_project(slot, mode, section)
  if (slot < 0) return JSON.parse(out)
  const bytes = length => new Uint8Array(api.memory.buffer, address, length)
  if (mode < 0) return bytes
  const [frames, peak] = out.trim().split(/\s+/).map(Number)
  if (!frames || !Number.isFinite(peak)) throw Error('Audio processing failed.')
  const data = bytes(44 + frames * 4)
  if (new DataView(data.buffer, address).getUint32(40, true) !== frames * 4)
    throw Error('Incomplete WAV file.')
  return {frames, peak, data}
}
