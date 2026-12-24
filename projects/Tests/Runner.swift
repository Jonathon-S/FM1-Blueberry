import Foundation

@main struct Runner {
  static func main() throws {
    let args = CommandLine.arguments
    if args.count == 2 && args[1] == "--request" {
      FileHandle.standardOutput.write(Data(downloadRequest))
      return
    }
    let bin = URL(fileURLWithPath: args[1])
    let tools = URL(fileURLWithPath: args[0]).deletingLastPathComponent().appendingPathComponent(
      "Blueberry Projects.app/Contents/Helpers")
    let destination = URL(fileURLWithPath: args[2])
    let session = try newSession(destination)
    var job = Exporter(
      tools: tools, session: session, tail: 6, progress: { _, _ in }, cancelled: { false })
    switch ProcessInfo.processInfo.environment["TEST_AUDIO"] {
    case "dry": job.options = AudioOptions(stems: .dry, reverb: true, delay: true, chorus: true)
    case "data": job.options = AudioOptions(stereo: false, stems: .off)
    case "sends": job.options = AudioOptions(stereo: false, stems: .off, reverb: true)
    case "stems": job.options = AudioOptions(stereo: false, stems: .dry)
    case "reverb": job.options = AudioOptions(stems: .off, reverb: true)
    default: break
    }
    let progress: Status = { _, _ in }
    do {
      var source = bin
      if args.count > 3 {
        precondition(matchesFM1("FM1") && matchesFM1("FM-1 MIDI 1") && matchesFM1("FM1 Port 1"))
        precondition(matchesFM1("Melodee FM-1") && !matchesFM1("Melodee FM-10"))
        precondition(!matchesFM1("FM10") && !matchesFM1("SMK-37"))
        precondition(downloadRequest == [0xf0, 0x22, 0x24, 0x35, 0x7d, 0xf7])
        var state = Connection.disconnected
        precondition(!state.canExport)
        state.detect(live: 1, loaders: 0)
        precondition(state == .connected && state.canExport)
        state.detect(live: 1, loaders: 1)
        precondition(state == .multiple && !state.canExport)
        state.detect(live: 0, loaders: 1)
        precondition(state == .loader && state.canExport)
        state = .transferring
        for (live, loaders) in [(0, 0), (0, 1), (1, 0)] {
          state.detect(live: live, loaders: loaders)
          precondition(state == .transferring && !state.canExport)
        }
        state = .unconfirmed
        state.detect(live: 0, loaders: 1)
        precondition(state == .unconfirmed && !state.canExport)
        state.detect(live: 1, loaders: 0)
        precondition(state == .returned && state.canExport)
        state.detect(live: 0, loaders: 0)
        precondition(state == .disconnected && !state.canExport)
        let bundled = try USBReader.bundled(in: tools)
        do {
          _ = try bundled.command(["unsupported"])
          fatalError("Expected backup-only helper")
        } catch let issue as Issue {
          precondition(issue.message == "Expected find or backup.")
        }
        let ambiguous = USBReader(
          command: { args in
            precondition(args == ["find"])
            return Data()
          }, targets: { [123, 124] }, request: { _ in fatalError("ambiguous device") },
          wait: { fatalError() })
        do {
          _ = try ambiguous.read(to: session, progress: progress, cancelled: { false })
          fatalError("Accepted multiple FM-1s")
        } catch let failure as Issue {
          precondition(failure.message.contains("just one"))
        }
        let alreadyBooted = args.last == "booted"
        var sent = alreadyBooted
        var commands = [String]()
        var backedUp = false
        let reader = USBReader(
          command: { command in
            commands.append(command[0])
            if command == ["find"] {
              if backedUp { return Data() }
              return Data((sent ? "usb:3-9\tWL82 UBOOT1.00 (USB bus 3, device 9)" : "").utf8)
            }
            precondition(
              command == [
                "backup", "usb:3-9", session.appendingPathComponent("Backup").path,
                alreadyBooted ? "loader" : "midi",
              ])
            for ext in ["bin", "json"] {
              let file = bin.deletingPathExtension().appendingPathExtension(ext)
              try fm.copyItem(
                at: file,
                to: URL(fileURLWithPath: command[2]).appendingPathComponent(file.lastPathComponent))
            }
            backedUp = true
            return Data("restart-requested\n".utf8)
          }, targets: { backedUp ? [456] : (sent ? [] : [123]) },
          request: { endpoint in
            precondition(endpoint == 123)
            sent = true
          }, wait: {})
        let result = try reader.read(
          to: session.appendingPathComponent("Backup"), progress: progress, cancelled: { false })
        source = result.file
        precondition(result.online)
        precondition(
          commands
            == (alreadyBooted ? ["find", "backup", "find"] : ["find", "find", "backup", "find"]))
        // A lost MIDI connection must not discard a successfully saved pair.
        let offline = USBReader(
          command: { args in
            if args[0] == "backup" { return Data("restart-requested\n".utf8) }
            defer { backedUp = true }
            return Data((backedUp ? "" : "usb:3-9\tWL82 UBOOT1.00").utf8)
          }, targets: { [] }, request: { _ in fatalError() }, wait: {})
        backedUp = false
        let fallback = try offline.read(
          to: session.appendingPathComponent("Backup"), progress: progress, cancelled: { false })
        precondition(!fallback.online && fallback.file == source)
      }
      let report = try job.export(source)
      print(report)
    } catch {
      fputs(error.localizedDescription + "\n", stderr)
      exit(1)
    }
  }
}
