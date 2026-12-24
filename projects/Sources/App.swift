import AppKit
// SPDX-License-Identifier: GPL-3.0-only
import SwiftUI

private let berry = Color(red: 0.75, green: 0.66, blue: 1)
private let mint = Color(red: 0.45, green: 0.86, blue: 0.73)
private let dim = Color(white: 0.71)
private let graphite = Color(red: 0.081, green: 0.082, blue: 0.106)

@main struct BlueberryProjects: App {
  var body: some Scene {
    Window("Blueberry Projects", id: "main") {
      Dashboard().preferredColorScheme(.dark)
    }.windowResizability(.contentSize)
  }
}

final class Library: ObservableObject {
  @Published var connection = Connection.disconnected
  @Published var backupName: String?
  @Published var status = ""
  @Published var fraction = 0.0
  @Published var session: URL?
  @Published var running = false
  @Published var failed = false
  @Published var stopping = false
  private var work: Progress?
  func cancel() {
    work?.cancel()
    stopping = true
    status = "Stopping…"
  }
  func start(_ input: URL?, to target: URL, options: AudioOptions) {
    guard !running, input != nil || connection.canExport else { return }
    let token = Progress(totalUnitCount: 1)
    let helpers = Bundle.main.bundleURL.appendingPathComponent("Contents/Helpers")
    backupName = input?.lastPathComponent
    if input == nil { connection = .transferring }
    stopping = false
    work = token
    running = true
    failed = false
    session = nil
    fraction = 0
    status = input == nil ? "Preparing transfer…" : "Opening backup…"
    let update: Status = { text, amount in
      DispatchQueue.main.async {
        if !token.isCancelled {
          self.status = text
          self.fraction = amount
        }
      }
    }
    DispatchQueue.global(qos: .userInitiated).async {
      do {
        let reader = input == nil ? try USBReader.bundled(in: helpers) : nil
        let session = try newSession(target)
        DispatchQueue.main.async { self.session = session }
        let cancelled = { token.isCancelled }
        let source: URL
        if let reader {
          let result = try reader.read(
            to: session.appendingPathComponent("Backup"), progress: update, cancelled: cancelled)
          source = result.file
          DispatchQueue.main.async {
            self.connection = result.online ? .returned : .unconfirmed
          }
        } else if let input {
          source = input
        } else {
          throw Issue("Missing project source.")
        }
        let summary = try Exporter(
          tools: helpers, session: session, tail: 6, progress: update, cancelled: cancelled,
          options: options
        ).export(source)
        DispatchQueue.main.async {
          self.running = false
          self.status = summary
          self.fraction = 1
          NSWorkspace.shared.open(session)
        }
      } catch {
        DispatchQueue.main.async {
          self.running = false
          self.failed = true
          if self.connection == .transferring { self.connection = .disconnected }
          self.status = error.localizedDescription
        }
      }
    }
  }
}

struct Dashboard: View {
  @StateObject private var model = Library()
  @AppStorage("destination") private var destination = FileManager.default
    .urls(for: .musicDirectory, in: .userDomainMask)[0].appendingPathComponent("Blueberry Projects")
    .path
  @AppStorage("stereo") private var stereo = true
  @AppStorage("stems") private var stems = StemMode.wet
  @AppStorage("lastMode") private var lastMode = StemMode.wet
  @AppStorage("reverb") private var reverb = false
  @AppStorage("delay") private var delay = false
  @AppStorage("chorus") private var chorus = false

  private var folder: URL { URL(fileURLWithPath: destination, isDirectory: true) }
  private var options: AudioOptions {
    AudioOptions(stereo: stereo, stems: stems, reverb: reverb, delay: delay, chorus: chorus)
  }

  private func choose(_ directory: Bool) {
    let panel = NSOpenPanel()
    panel.canChooseDirectories = directory
    panel.canChooseFiles = !directory
    panel.canCreateDirectories = directory
    panel.allowsMultipleSelection = false
    panel.prompt = directory ? "Choose folder" : "Export"
    if directory {
      panel.directoryURL = folder
    } else {
      panel.allowedContentTypes = [.init(filenameExtension: "bin") ?? .data]
    }
    if panel.runModal() == .OK, let url = panel.url {
      if directory {
        destination = url.path
      } else {
        model.start(url, to: folder, options: options)
      }
    }
  }

  private var device: some View {
    let state = model.connection
    let offline = model.running ? model.backupName : nil
    let detached = model.running && state == .disconnected && model.fraction >= 0.06
    let color =
      offline != nil || detached
      ? berry
      : state == .returned || state == .connected
        ? mint
        : (state == .multiple || state == .unconfirmed
          ? .orange : (state == .disconnected ? dim : berry))
    return HStack(spacing: 14) {
      if let path = Bundle.main.url(forResource: "blueberry", withExtension: "png"),
        let icon = NSImage(contentsOf: path)
      {
        Image(nsImage: icon).resizable().interpolation(.none)
          .frame(width: 48, height: 48).clipShape(RoundedRectangle(cornerRadius: 10))
          .accessibilityHidden(true)
      }
      VStack(alignment: .leading, spacing: 4) {
        HStack(spacing: 8) {
          Text(offline != nil ? "Saved backup" : detached ? "Transfer complete" : state.title).font(
            .system(size: 19, weight: .semibold))
          Circle().fill(color).frame(width: 8, height: 8)
        }
        Text(offline ?? (detached ? "FM-1 disconnected." : state.detail))
          .lineLimit(1).truncationMode(.middle)
          .foregroundStyle(state == .returned && offline == nil ? mint : dim)
      }
    }
  }

  private var exportOptions: some View {
    let tracks = Binding(
      get: { stems != .off },
      set: { on in
        if stems != .off { lastMode = stems }
        stems = on ? lastMode : .off
      })
    return VStack(alignment: .leading, spacing: 14) {
      HStack {
        Text("Export").font(.system(size: 16, weight: .semibold))
        Spacer()
        Text("Project files always included").foregroundStyle(dim).font(.callout)
      }
      Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 0) {
        GridRow {
          Toggle("Stereo mix", isOn: $stereo).frame(width: 140, alignment: .leading)
          Text("As saved").foregroundStyle(dim)
        }.frame(height: 44)
        Divider()
        GridRow {
          Toggle("Track stems", isOn: tracks)
          if stems != .off {
            Picker("Stem effects", selection: $stems) {
              Text("With FX").tag(StemMode.wet)
              Text("Dry").tag(StemMode.dry)
            }.labelsHidden().pickerStyle(.segmented)
          } else {
            Color.clear.gridCellUnsizedAxes(.horizontal)
          }
        }.frame(height: 44)
        Divider()
        GridRow {
          Toggle("FX sends", sources: [$reverb, $delay, $chorus], isOn: \.self).help(
            "Select or clear all sends")
          HStack(spacing: 0) {
            Toggle("Reverb", isOn: $reverb)
            Spacer()
            Toggle("Delay", isOn: $delay)
            Spacer()
            Toggle("Chorus", isOn: $chorus)
          }
        }.frame(height: 44)
      }.toggleStyle(.checkbox).padding(.horizontal, 16).padding(.vertical, 4)
        .background(.white.opacity(0.055), in: RoundedRectangle(cornerRadius: 12))
      Button {
        choose(true)
      } label: {
        HStack(spacing: 8) {
          Text("Destination").frame(width: 148, alignment: .leading)
          Image(systemName: "folder").foregroundStyle(berry)
          Text((destination as NSString).abbreviatingWithTildeInPath)
            .lineLimit(1).truncationMode(.middle)
          Spacer(minLength: 0)
          Image(systemName: "chevron.right").font(.caption).foregroundStyle(dim)
        }.padding(.horizontal, 16).frame(height: 44)
          .background(.white.opacity(0.055), in: RoundedRectangle(cornerRadius: 10))
          .contentShape(Rectangle())
      }.buttonStyle(.plain).help("Change destination\n" + destination)
    }.disabled(model.running)
  }

  private var actions: some View {
    let enabled = model.running ? !model.stopping : model.connection.canExport
    return VStack(alignment: .leading, spacing: 14) {
      if !model.status.isEmpty {
        VStack(alignment: .leading, spacing: 6) {
          HStack {
            Text(
              model.running
                ? (model.fraction >= 0.12 && !model.stopping ? "Processing audio" : model.status)
                : (model.failed ? "Export stopped" : "Export complete")
            ).fontWeight(.semibold)
              .foregroundStyle(model.failed ? Color.orange : .white)
            Spacer()
            if model.running && model.fraction >= 0.06 {
              Text(model.fraction, format: .percent.precision(.fractionLength(0))).monospacedDigit()
            } else if !model.running, let session = model.session {
              Button("Show in Finder") { NSWorkspace.shared.open(session) }.buttonStyle(.plain)
                .foregroundStyle(berry)
            }
          }
          if !model.running || (model.fraction >= 0.12 && !model.stopping) {
            Text(model.status).foregroundStyle(dim).fixedSize(horizontal: false, vertical: true)
              .textSelection(.enabled)
          }
          if model.running {
            ProgressView(value: model.fraction < 0.06 ? nil : model.fraction)
              .progressViewStyle(.linear).tint(berry)
          }
        }
      }
      HStack {
        Button("Open backup…") { choose(false) }.buttonStyle(.plain).foregroundStyle(berry)
          .disabled(model.running)
        Spacer()
        Button {
          if model.running {
            model.cancel()
          } else {
            model.start(nil, to: folder, options: options)
          }
        } label: {
          Text(model.running ? "Stop" : "Export projects")
            .fontWeight(.semibold).frame(width: 168, height: 36)
            .foregroundStyle(model.running || !enabled ? Color.white : graphite)
            .background(
              model.running || !enabled ? Color(white: 0.26) : berry,
              in: RoundedRectangle(cornerRadius: 9))
        }.buttonStyle(.plain).disabled(!enabled)

      }
    }
  }

  var body: some View {
    VStack(alignment: .leading, spacing: 20) {
      device
      Divider()
      exportOptions
      actions
    }.padding(24).frame(width: 508).background(graphite).tint(berry)
      .task {
        await monitorUSB { live, loaders in
          var next = model.connection
          next.detect(live: live, loaders: loaders)
          if next != model.connection { model.connection = next }
        }
      }
  }
}
