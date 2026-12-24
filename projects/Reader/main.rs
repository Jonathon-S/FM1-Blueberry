// SPDX-License-Identifier: GPL-3.0-only
//! Headless backup entry point. Never link the flasher CLI or GUI.
#![allow(dead_code)]
#[path = "../build/reader-source/src/boards.rs"]
mod boards;
#[path = "../build/reader-source/src/formats.rs"]
mod formats;
#[path = "../build/reader-source/src/jl.rs"]
mod jl;
#[path = "../build/reader-source/src/ops.rs"]
mod ops;
#[path = "../build/reader-source/src/scsi.rs"]
mod scsi;

use jl::{Connection, Flash};
use ops::{Error, Session};
use std::path::Path;

fn backup<F: Flash>(device: F, dir: &Path) -> Result<Session<F>, Error> {
    let mut session = Session::open(device, dir.to_path_buf(), &mut |_| {}, &mut |_, _| {})?;
    let path = session.save_backup(Some(dir))?;
    if std::fs::read(path).map_err(|e| Error::Io(e.to_string()))? != session.flash {
        return Err(Error::Io(
            "The saved backup did not match the device.".into(),
        ));
    }
    Ok(session)
}

fn check_device(units: &[(String, String)], expected: &str) -> Result<(), Error> {
    match units {
        [(path, _)] if path == expected => Ok(()),
        _ => Err(Error::Refused(
            "The USB device changed. Connect one FM-1 and try again.".into(),
        )),
    }
}

fn command(args: &[String]) -> Result<(), Error> {
    match args {
        [action] if action == "find" => {
            for (path, name) in scsi::find_devices() {
                println!("{path}\t{name}");
            }
            Ok(())
        }
        [action, path, dir, origin]
            if action == "backup"
                && path.starts_with("usb:")
                && matches!(origin.as_str(), "midi" | "loader") =>
        {
            check_device(&scsi::find_devices(), path)?;
            let mut device = Connection::start(path, scsi::Device::open(path)?, &mut |_| {})?;
            device.from_fm1_midi = origin == "midi";
            let mut session = backup(device, Path::new(dir))?;
            if jl::fm1_identity(&session.analysis)
                && session.analysis.app_status == formats::AppStatus::Ok
                && session.dev.boot_after_backup().is_ok()
            {
                println!("restart-requested");
            } else {
                println!("manual-restart");
            }
            Ok(())
        }
        _ => Err(Error::Refused("Expected find or backup.".into())),
    }
}

fn main() {
    let args: Vec<_> = std::env::args().skip(1).collect();
    if args == [scsi::macos::USB_HELPER] {
        std::process::exit(scsi::macos::usb_helper());
    }
    if let Err(error) = command(&args) {
        eprintln!("{error}");
        std::process::exit(1);
    }
}

#[cfg(test)]
mod tests;
