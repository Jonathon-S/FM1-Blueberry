import CryptoKit
// SPDX-License-Identifier: GPL-3.0-only
import Foundation

struct Issue: LocalizedError {
  let message: String
  init(_ message: String) { self.message = message }
  var errorDescription: String? { message }
}
struct Project: Codable {
  struct Section: Codable {
    let section: String, enabled: Bool, events: Int
    let tracks: [String], instruments: [String], bars: [Int], mutedTracks: [Int],
      tracksWithNotes: [Int]
    var folderName: String { "Sections/Section " + section + (enabled ? "" : " (disabled)") }
  }
  var populated: [Section] { sections.filter { $0.events > 0 } }
  var activeTracks: [Int] { Set(sections.filter(\.enabled).flatMap(\.tracksWithNotes)).sorted() }
  let slot, id, bytes, crc, bpm, bars, events: Int
  let name: String, tracks: [String], instruments: [String], sections: [Section]
  var label: String { String(format: "%02d", slot) + "  " + clean(name) }
}
struct Catalog: Codable {
  let format, failed: Int
  let directoryOK: Bool
  let projects: [Project]
}
enum StemMode: String, Codable { case wet, dry, off }
struct AudioOptions: Codable {
  var stereo = true
  var stems: StemMode = .wet
  var reverb = false, delay = false, chorus = false

  struct Output {
    let mode, label, path: String
  }
  func outputs(_ project: Project, _ section: Project.Section?) -> [Output] {
    var list = stereo ? [Output(mode: "0", label: "Stereo mix", path: "Stereo mix.wav")] : []
    if stems != .off {
      let presets = section?.tracks ?? project.tracks
      let instruments = section?.instruments ?? project.instruments
      for t in section?.tracksWithNotes ?? project.activeTracks {
        let name = [String(format: "%02d", t), clean(instruments[t - 1]), clean(presets[t - 1])]
          .joined(separator: " - ")
        list.append(
          Output(
            mode: (stems == .dry ? "dry-" : "") + String(t), label: "Track \(t)",
            path: "Stems/" + name + ".wav"))
      }
    }
    for (selected, effect) in [(reverb, "Reverb"), (delay, "Delay"), (chorus, "Chorus")]
    where selected {
      list.append(
        Output(mode: effect.lowercased(), label: effect, path: "Send FX/" + effect + ".wav"))
    }
    return list
  }
}
struct Audio: Codable {
  let name: String, frames, peak: Int
}
struct Manifest: Codable {
  let format: Int, project: Project, sha256: String, tailSeconds: Int, options: AudioOptions,
    audio: [Audio]
}
func clean(_ text: String) -> String {
  let safe = text.components(
    separatedBy: CharacterSet(charactersIn: "/\\:*?\"<>|").union(.controlCharacters)
  )
  .joined(separator: "-").trimmingCharacters(
    in: .whitespacesAndNewlines.union(CharacterSet(charactersIn: ".")))
  return safe.isEmpty ? "Untitled" : safe
}
let fm = FileManager.default
func digest(_ data: Data) -> String {
  SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
}
func run(_ executable: URL, _ args: [String]) throws -> Data {
  let task = Process()
  let pipe = Pipe()
  task.executableURL = executable
  task.arguments = args
  task.standardOutput = pipe
  task.standardError = pipe
  try task.run()
  let data = pipe.fileHandleForReading.readDataToEndOfFile()
  task.waitUntilExit()
  guard task.terminationStatus == 0 else {
    let detail = String(decoding: data.suffix(450), as: UTF8.self).trimmingCharacters(
      in: .whitespacesAndNewlines)
    throw Issue(detail.isEmpty ? "Couldn’t finish reading this project." : detail)
  }
  return data
}
func saveJSON<T: Encodable>(_ item: T, _ url: URL) throws {
  let encoder = JSONEncoder()
  encoder.outputFormatting = [.prettyPrinted, .sortedKeys, .withoutEscapingSlashes]
  try encoder.encode(item).write(to: url, options: .atomic)
}
func folder(_ url: URL) throws {
  try fm.createDirectory(
    at: url, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
}
func newSession(_ parent: URL) throws -> URL {
  try fm.createDirectory(at: parent, withIntermediateDirectories: true)
  let stamp = DateFormatter()
  stamp.locale = Locale(identifier: "en_US_POSIX")
  stamp.dateFormat = "yyyy-MM-dd  HH.mm.ss"
  let base = stamp.string(from: Date())
  var url = parent.appendingPathComponent(base)
  var i = 1
  while fm.fileExists(atPath: url.path) {
    i += 1
    url = parent.appendingPathComponent(base + " (\(i))")
  }
  try folder(url)
  try folder(url.appendingPathComponent("Backup"))
  return url
}
typealias Status = (String, Double) -> Void
struct Exporter {
  let tools, session: URL
  let tail: Int
  let progress: Status
  let cancelled: () -> Bool
  var options = AudioOptions()
  // Save only audible stems and returns. A saved mix may intentionally be silent.
  func render(
    _ output: AudioOptions.Output, _ project: Project, _ section: Project.Section?,
    engine: URL, bin: URL, expected: Int?, reuse: [Audio]?
  ) throws -> Audio? {
    let dir = session.appendingPathComponent(project.label)
    let prefix = section.map { $0.folderName + "/" } ?? ""
    let name = prefix + output.path
    let out = dir.appendingPathComponent(name)
    if let reuse {
      guard let original = reuse.first(where: { $0.name == output.path }) else { return nil }
      try fm.createDirectory(at: out.deletingLastPathComponent(), withIntermediateDirectories: true)
      try fm.copyItem(at: dir.appendingPathComponent(original.name), to: out)
      return Audio(name: name, frames: original.frames, peak: original.peak)
    }
    let tmp = dir.appendingPathComponent(".render.wav.partial")
    defer { try? fm.removeItem(at: tmp) }
    var args = ["audio", bin.path, String(project.slot), tmp.path, output.mode, String(tail)]
    if let section { args.append(section.section) }
    let stat = try run(engine, args)
    let values = String(decoding: stat, as: UTF8.self).split(whereSeparator: { $0.isWhitespace })
      .compactMap { Int($0) }
    guard values.count == 2, values[0] > 0, (expected ?? values[0]) == values[0],
      (try fm.attributesOfItem(atPath: tmp.path)[.size] as? NSNumber)?.intValue == 44 + values[0]
        * 4
    else { throw Issue("Audio length verification failed.") }
    if output.mode != "0" && values[1] == 0 { return nil }
    try fm.createDirectory(at: out.deletingLastPathComponent(), withIntermediateDirectories: true)
    try fm.moveItem(at: tmp, to: out)
    return Audio(name: name, frames: values[0], peak: values[1])
  }
  func check() throws {
    if cancelled() { throw Issue("Stopped. Completed files are still in the archive.") }
  }
  func export(_ file: URL) throws -> String {
    progress("Checking backup", 0.06)
    let backup = session.appendingPathComponent("Backup")
    let bin = backup.appendingPathComponent(file.lastPathComponent)
    guard file.pathExtension.lowercased() == "bin",
      (try fm.attributesOfItem(atPath: file.path)[.size] as? NSNumber)?.intValue == 1_048_576
    else {
      throw Issue(
        "Choose a full 1 MB .bin backup. A firmware package contains no saved songs.")
    }
    let sidecar = file.deletingPathExtension().appendingPathExtension("json")
    let sourceHash = digest(try Data(contentsOf: file))
    let paired = fm.fileExists(atPath: sidecar.path)
    if paired {
      let info = try JSONSerialization.jsonObject(with: Data(contentsOf: sidecar)) as? [String: Any]
      guard (info?["sha256"] as? String)?.lowercased() == sourceHash else {
        throw Issue("Backup checksum mismatch. Keep your original files and read the FM-1 again.")
      }
    }
    if file.standardizedFileURL != bin.standardizedFileURL {
      try fm.copyItem(at: file, to: bin)
      if paired {
        try fm.copyItem(at: sidecar, to: backup.appendingPathComponent(sidecar.lastPathComponent))
      }
    }
    guard digest(try Data(contentsOf: bin)) == sourceHash else {
      throw Issue("The copy didn't match the original.")
    }
    try (sourceHash + "  " + bin.lastPathComponent + "\n").write(
      to: backup.appendingPathComponent("SHA256.txt"), atomically: true, encoding: .utf8)
    var match: Catalog?
    for version in [35, 36] {
      let data = try run(tools.appendingPathComponent("Blueberry\(version)"), ["scan", bin.path])
      let scan = try JSONDecoder().decode(Catalog.self, from: data)
      if !scan.projects.isEmpty {
        guard match == nil else {
          throw Issue("Mixed save formats. Keep this backup and check it before updating.")
        }
        match = scan
      }
    }
    guard let catalog = match else {
      throw Issue("No readable Blueberry songs found. The full backup has been kept.")
    }
    try saveJSON(catalog, session.appendingPathComponent("Library.json"))
    let engine = tools.appendingPathComponent("Blueberry\(catalog.format)")
    let projects = catalog.projects
    progress("Saving projects", 0.09)
    var hashes = [Int: String]()
    for p in projects {
      try check()
      let dir = session.appendingPathComponent(p.label)
      try folder(dir)
      let raw = dir.appendingPathComponent(clean(p.name) + ".blueberry")
      _ = try run(engine, ["extract", bin.path, String(p.slot), raw.path])
      let bytes = try Data(contentsOf: raw)
      guard bytes.count == p.bytes else { throw Issue("Incomplete project data") }
      let hash = digest(bytes)
      hashes[p.slot] = hash
      try saveJSON(
        Manifest(
          format: catalog.format, project: p, sha256: hash, tailSeconds: tail, options: options,
          audio: []),
        dir.appendingPathComponent("Project.json"))
    }
    let count = projects.count
    var warnings = [String]()
    if catalog.failed > 0 || !catalog.directoryOK {
      warnings.append(
        "Some directory or project data failed verification. Keep the original FM-1 unchanged.")
    }
    if !paired {
      warnings.append(
        "No matching backup JSON. Individual project checks passed for the exported files.")
    }
    let groups = projects.reduce(0) { $0 + 1 + $1.populated.count }
    var completed = 0
    var audioCount = 0
    for p in projects {
      let dir = session.appendingPathComponent(p.label)
      let single = p.sections.filter(\.enabled).count == 1
      var files = [Audio]()
      var arrangement = [Audio]()
      for section in [nil] + p.populated.map(Optional.some) {
        try check()
        let label = p.name + (section.map { " · Section " + $0.section } ?? "")
        let outputs = options.outputs(p, section)
        var group = [Audio]()
        do {
          // A single enabled section is exactly the saved arrangement.
          let reuse = single && section?.enabled == true && !arrangement.isEmpty
          for (index, output) in outputs.enumerated() {
            try check()
            let step = Double(completed) + Double(index) / Double(outputs.count)
            progress(label + " · " + output.label, 0.12 + 0.88 * step / Double(groups))
            if let audio = try render(
              output, p, section, engine: engine, bin: bin,
              expected: group.first?.frames, reuse: reuse ? arrangement : nil)
            {
              group.append(audio)
            }
          }
          if section == nil { arrangement = group }
        } catch {
          try check()
          warnings.append("\(label) — \(error.localizedDescription)")
        }
        completed += 1
        files += group
        audioCount += group.count
        try saveJSON(
          Manifest(
            format: catalog.format, project: p, sha256: hashes[p.slot]!, tailSeconds: tail,
            options: options, audio: files), dir.appendingPathComponent("Project.json"))
      }
    }
    if !warnings.isEmpty {
      let report = warnings.joined(separator: "\n")
      try report.write(
        to: session.appendingPathComponent("Review.txt"), atomically: true, encoding: .utf8)
      throw Issue("Exported \(count) project folders. " + warnings[0])
    }
    return
      "\(count) project\(count==1 ? "" : "s") · \(audioCount) WAV file\(audioCount == 1 ? "" : "s")"
  }
}
