// SPDX-License-Identifier: GPL-3.0-only
use super::*;
use scsi::ScsiError;
use std::fs;

// Emulator NOR images pass through the same read/verification/sidecar writer
// as hardware. Fail on any attempt to modify flash.
struct Image {
    bytes: Vec<u8>,
    chip: u32,
    bad_crc: bool,
}

impl Flash for Image {
    fn path(&self) -> &str {
        "emulated"
    }
    fn chip_key(&self) -> u16 {
        boards::CHIP_KEY
    }
    fn flash_id(&self) -> u32 {
        self.chip
    }
    fn read(
        &mut self,
        addr: usize,
        n: usize,
        _: &mut dyn FnMut(usize),
    ) -> Result<Vec<u8>, ScsiError> {
        assert_eq!((addr, n), (0, boards::FLASH_SIZE));
        Ok(self.bytes.clone())
    }
    fn crc32(&mut self, addr: usize, n: usize) -> Result<Option<u32>, ScsiError> {
        Ok(Some(
            formats::crc32(&self.bytes[addr..addr + n]) ^ self.bad_crc as u32,
        ))
    }
    fn erase(&mut self, _: usize, _: usize) -> Result<(), ScsiError> {
        panic!("erase")
    }
    fn program(&mut self, _: usize, _: &[u8], _: &mut dyn FnMut(usize)) -> Result<(), ScsiError> {
        panic!("program")
    }
}

#[test]
fn read_016() {
    let temp = std::env::var("BLUEBERRY_TEST_ARCHIVE").unwrap();
    for (label, chip) in [("PUYA", 0x856014), ("UCUN", 0xb36014)] {
        let dir = Path::new(&temp).join(label);
        let bytes = fs::read(format!("../build/test35-{label}.bin")).unwrap();
        assert!(
            backup(
                Image {
                    bytes: bytes.clone(),
                    chip,
                    bad_crc: true
                },
                &dir
            )
            .is_err()
        );
        assert!(!dir.exists());
        backup(
            Image {
                bytes: bytes.clone(),
                chip,
                bad_crc: false,
            },
            &dir,
        )
        .unwrap();
        let pair: Vec<_> = fs::read_dir(&dir)
            .unwrap()
            .map(|file| file.unwrap().path())
            .collect();
        assert_eq!(pair.len(), 2);
        let bin = pair
            .iter()
            .find(|p| p.extension().unwrap() == "bin")
            .unwrap();
        assert_eq!(fs::read(bin).unwrap(), bytes);
        assert!(
            fs::read_to_string(bin.with_extension("json"))
                .unwrap()
                .contains("Blueberry Projects")
        );
    }
}

#[test]
fn reject_unsafe_requests() {
    let device = ("usb:1-4".to_string(), "WL82".to_string());
    assert!(check_device(&[], &device.0).is_err());
    assert!(check_device(std::slice::from_ref(&device), "usb:1-7").is_err());
    assert!(check_device(&[device.clone(), device.clone()], &device.0).is_err());
    for action in ["firmware", "restore", "bootloader", "erase", "program"] {
        assert!(command(&[action.into(), "usb:1-4".into(), "ignored".into()]).is_err());
    }
}
