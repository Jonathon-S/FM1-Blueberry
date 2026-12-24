import CoreMIDI
// SPDX-License-Identifier: GPL-3.0-only
import Foundation
import IOKit

// Blueberry 0.1.6 identifies as "FM1", which M-Flasher 0.5.1's "FM-1"
// name filter misses. Send only the documented download-mode request.
private func midiName(_ object: MIDIObjectRef, _ key: CFString) -> String {
  var name: Unmanaged<CFString>?
  guard MIDIObjectGetStringProperty(object, key, &name) == noErr, let value = name else {
    return ""
  }
  return value.takeRetainedValue() as String
}
func matchesFM1(_ name: String) -> Bool {
  let words = name.uppercased().split(whereSeparator: { $0.isWhitespace }).joined(separator: " ")
  let base = words.replacingOccurrences(
    of: #" (MIDI|PORT)( [0-9]+)?$"#, with: "", options: .regularExpression)
  return ["FM1", "FM-1", "M-VAVE FM1", "M-VAVE FM-1", "MELODEE FM-1", "FM1 BLUEBERRY", "BLUEBERRY"]
    .contains(base)
}
private func runningUnits() -> [MIDIEndpointRef] {
  var devices = [MIDIDeviceRef: MIDIEndpointRef]()
  for i in 0..<MIDIGetNumberOfDestinations() {
    let port = MIDIGetDestination(i)
    var entity = MIDIEntityRef()
    var device = MIDIDeviceRef()
    guard MIDIEndpointGetEntity(port, &entity) == noErr, entity != 0,
      MIDIEntityGetDevice(entity, &device) == noErr, device != 0, devices[device] == nil
    else { continue }
    var offline: Int32 = 0
    MIDIObjectGetIntegerProperty(device, kMIDIPropertyOffline, &offline)
    guard offline == 0 else { continue }
    let aliases = [
      midiName(device, kMIDIPropertyName), midiName(device, kMIDIPropertyModel),
      midiName(port, kMIDIPropertyName), midiName(port, kMIDIPropertyDisplayName),
    ]
    if aliases.contains(where: matchesFM1) { devices[device] = port }
  }
  return Array(devices.values)
}
// Passive discovery only. The reader rechecks the devices before requesting read mode.
enum Connection {
  case disconnected, connected, loader, multiple, transferring, returned, unconfirmed

  var canExport: Bool { self == .connected || self == .loader || self == .returned }

  mutating func detect(live: Int, loaders: Int) {
    guard self != .transferring else { return }
    if live + loaders > 1 {
      self = .multiple
    } else if live == 1 {
      self = self == .returned || self == .unconfirmed ? .returned : .connected
    } else if loaders == 1 {
      if self != .unconfirmed { self = .loader }
    } else if self != .unconfirmed {
      self = .disconnected
    }
  }

  var title: String {
    switch self {
    case .disconnected: return "Connect FM-1"
    case .connected: return "FM-1 connected"
    case .loader: return "USB read mode"
    case .multiple: return "Multiple devices connected"
    case .transferring: return "Transferring projects"
    case .returned: return "FM-1 back online"
    case .unconfirmed: return "Backup saved"
    }
  }
  var detail: String {
    switch self {
    case .disconnected: return "Use a USB data cable."
    case .connected: return "Stop playback and save before exporting."
    case .loader: return "Check that only your FM-1 is connected."
    case .multiple: return "Connect just one FM-1."
    case .transferring: return "Keep the FM-1 connected and powered on."
    case .returned: return "Safe to disconnect or turn off the FM-1."
    case .unconfirmed: return "If still in USB mode, turn the FM-1 off and on."
    }
  }
}

private func loaderCount() -> Int {
  guard let match = IOServiceMatching("IOUSBHostDevice") else { return 0 }
  let query = match as NSMutableDictionary
  query["idVendor"] = 0x4C4A
  query["idProduct"] = 0x8057
  var iterator: io_iterator_t = 0
  guard IOServiceGetMatchingServices(kIOMainPortDefault, match, &iterator) == KERN_SUCCESS
  else { return 0 }
  defer { IOObjectRelease(iterator) }
  var count = 0
  while true {
    let service = IOIteratorNext(iterator)
    if service == 0 { return count }
    IOObjectRelease(service)
    count += 1
  }
}

@MainActor func monitorUSB(_ update: (Int, Int) -> Void) async {
  var client = MIDIClientRef()
  _ = MIDIClientCreateWithBlock("Blueberry status" as CFString, &client, { _ in })
  defer { if client != 0 { MIDIClientDispose(client) } }
  while !Task.isCancelled {
    update(runningUnits().count, loaderCount())
    try? await Task.sleep(for: .seconds(1))
  }
}

let downloadRequest: [UInt8] = [0xf0, 0x22, 0x24, 0x35, 0x7d, 0xf7]
private func requestDownload(_ device: MIDIEndpointRef) throws {
  var client = MIDIClientRef()
  var port = MIDIPortRef()
  guard MIDIClientCreateWithBlock("Blueberry Projects" as CFString, &client, { _ in }) == noErr
  else { throw Issue("MIDI is unavailable.") }
  defer { MIDIClientDispose(client) }
  guard MIDIOutputPortCreate(client, "FM1" as CFString, &port) == noErr else {
    throw Issue("Couldn’t open the FM-1 MIDI port.")
  }
  defer { MIDIPortDispose(port) }
  var list = MIDIPacketList()
  let bytes = downloadRequest
  withUnsafeMutablePointer(to: &list) { p in
    let first = MIDIPacketListInit(p)
    _ = MIDIPacketListAdd(p, MemoryLayout<MIDIPacketList>.size, first, 0, bytes.count, bytes)
  }
  guard MIDISend(port, device, &list) == noErr else {
    throw Issue("Couldn’t request download mode.")
  }
  Thread.sleep(forTimeInterval: 0.6)
}
struct USBBackup {
  let file: URL
  let online: Bool
}
struct USBReader {
  static func bundled(in tools: URL) throws -> USBReader {
    let executable = tools.appendingPathComponent("BlueberryUSB")
    guard fm.isExecutableFile(atPath: executable.path) else {
      throw Issue(
        "This copy of Blueberry Projects is missing its USB reader. Reopen the complete app.")
    }
    return USBReader(command: { try run(executable, $0) })
  }
  let command: ([String]) throws -> Data
  // Keep CoreMIDI active throughout hotplug polling. Tests inject their own
  // endpoints so they never enumerate hardware or send a MIDI packet.
  var targets: (() -> [MIDIEndpointRef])? = nil
  var request: (MIDIEndpointRef) throws -> Void = requestDownload
  var wait: () -> Void = { Thread.sleep(forTimeInterval: 1) }
  private func downloadDevices() throws -> [String] {
    let output = String(decoding: try command(["find"]), as: UTF8.self)
    return output.split(separator: "\n").compactMap { row in
      guard row.hasPrefix("usb:"), row.contains("WL82 UBOOT"),
        let path = row.split(separator: "\t").first
      else { return nil }
      return String(path)
    }
  }
  // USB removal alone is not a reboot. Require the FM-1's normal MIDI interface too.
  private func waitForReturn() -> Bool {
    for _ in 0..<15 {
      wait()
      if (try? downloadDevices())?.isEmpty == true && (targets?() ?? runningUnits()).count == 1 {
        return true
      }
    }
    return false
  }
  func read(to destination: URL, progress: Status, cancelled: () -> Bool) throws -> USBBackup {
    var monitor = MIDIClientRef()
    if targets == nil {
      _ = MIDIClientCreateWithBlock("Blueberry USB monitor" as CFString, &monitor, { _ in })
    }
    defer { if monitor != 0 { MIDIClientDispose(monitor) } }
    var sent = false
    for _ in 0..<60 {
      // Once the device has left MIDI mode, finish the read and restart
      // even if the user cancels subsequent audio rendering.
      if !sent && cancelled() { throw Issue("Stopped waiting for USB.") }
      let boots = try downloadDevices()
      let live = targets?() ?? runningUnits()
      guard boots.count <= 1 && live.count <= 1 && (sent || boots.count + live.count <= 1) else {
        throw Issue("Connect just one FM-1 and try again.")
      }
      if !sent && cancelled() { throw Issue("Stopped waiting for USB.") }
      if let unit = boots.first {
        progress("Allow USB access if prompted.", 0.04)
        let reply = try command(["backup", unit, destination.path, sent ? "midi" : "loader"])
        let restarting = String(decoding: reply, as: UTF8.self).split(separator: "\n").contains(
          "restart-requested")
        if restarting { progress("Waiting for the FM-1 to restart…", 0.05) }
        let online = restarting && waitForReturn()
        let files = try fm.contentsOfDirectory(at: destination, includingPropertiesForKeys: nil)
          .filter { $0.pathExtension == "bin" }
        guard files.count == 1,
          fm.fileExists(
            atPath: files[0].deletingPathExtension().appendingPathExtension("json").path)
        else {
          throw Issue("Incomplete backup. Leave 0.1.6 installed and try again.")
        }
        return USBBackup(file: files[0], online: online)
      }
      if !sent, let device = live.first {
        progress("Switching to USB read mode…", 0.02)
        try request(device)
        sent = true
      }
      wait()
    }
    throw Issue(
      "No FM-1 in read mode. Power-cycle it and reconnect with a USB data cable.")
  }
}
