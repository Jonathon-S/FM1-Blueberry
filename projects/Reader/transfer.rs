// SPDX-License-Identifier: GPL-3.0-only
// Included in the pinned M-Flasher jl module. No address, code or flash
// operation is selectable by the user. Reset ported from M-Flasher 0.13.0,
// src/jl.rs (MIT, Julius Vitkauskas), commit 018e3de02f7395f576a5b49f183102e045d09535.
// The fixed pi32v2-isa reset.S routine is MIT-0. It clears the temporary
// download request in retained RAM and requests a normal software reset.
const NORMAL_BOOT: &[u8; 34] =
    include_bytes!(concat!(env!("CARGO_MANIFEST_DIR"), "/normal-boot.bin"));
const BERRY: u16 = 0xb51c;

pub fn fm1_identity(a: &crate::boards::Analysis) -> bool {
    !a.board.is_some_and(|b| b.key != "fm1")
        && (a.certain || a.model_name.as_deref() == Some("FM-1"))
}

impl<S: Scsi> Connection<S> {
    // Each LCD row is twenty 12x16 cells. Use only the middle ten cells
    // for movement. The host draws one step per tenth of the flash read.
    fn transfer_progress(&mut self, image: &[u8], previous: usize) {
        let size = crate::boards::FLASH_SIZE;
        let done = image.len();
        if previous < 32768 && done >= 32768 {
            let model = crate::boards::Analysis::new(image, Some(self.flash_id), self.chip_key);
            self.lcd_active = fm1_identity(&model)
                || (self.from_fm1_midi
                    && matches!(self.flash_id, 0x856014 | 0xb36014)
                    && !model.board.is_some_and(|b| b.key != "fm1"));
            if self.lcd_active {
                self.show(Show::On(1));
                self.show(Show::Text(6, "    DOWNLOADING", 0xffff));
            }
        }
        if !self.lcd_active {
            return;
        }
        let step = 10 * done / size;
        if previous >= 32768 && step == 10 * previous / size {
            return;
        }
        let line = if step == 10 {
            "     ----------".to_owned()
        } else {
            format!("     {}>{}", "-".repeat(step), ".".repeat(9 - step))
        };
        self.show(Show::Text(8, &line, BERRY));
        if done == size {
            self.show(Show::Text(6, "      CHECKING", 0xffff));
        }
    }

    pub fn boot_after_backup(&mut self) -> Result<(), ScsiError> {
        // Stay on the original connection. Refuse an unknown loader or slot.
        let slot = match self.identify() {
            Some((v, at)) if v == self.own && at == OWN_A.0 => OWN_B.0,
            Some((v, at)) if v == self.own && at == OWN_B.0 => OWN_A.0,
            _ => return Err(ScsiError::Failed("USB loader could not be verified".into())),
        };
        if self.lcd_active {
            self.show(Show::Text(6, "      COMPLETE", 0xffff));
        }
        let block = crc_cipher(NORMAL_BOOT, 0xffff_ffff);
        let count = self.dev.execute(
            &cdb(WRITE_MEMORY, &addr_len_crc(slot, &block)),
            Data::Out(&block),
        )?;
        if count != block.len() {
            return Err(ScsiError::Failed("Incomplete restart request".into()));
        }
        let mut args = slot.to_be_bytes().to_vec();
        args.extend(LOADER_ARG.to_be_bytes());
        // A reset may disconnect before the reply. Never retry it. The app
        // confirms both USB download-mode departure and MIDI reappearance.
        let _ = self
            .dev
            .execute(&cdb(JUMP, &args), Data::In(&mut [0u8; 16]));
        Ok(())
    }
}

#[cfg(test)]
mod transfer_tests {
    use super::*;
    #[derive(Default)]
    struct Transport {
        slot: u32,
        commands: Vec<u16>,
        frames: Vec<String>,
        image: Vec<u8>,
    }
    impl Scsi for Transport {
        fn execute(&mut self, cmd: &[u8], data: Data) -> Result<usize, ScsiError> {
            let op = u16::from_be_bytes([cmd[0], cmd[1]]);
            self.commands.push(op);
            match (op, data) {
                (IDENTIFY, Data::In(buf)) => {
                    buf[..2].copy_from_slice(&cmd[..2]);
                    buf[2..9].copy_from_slice(b"MFLR1.2");
                    buf[10..14].copy_from_slice(&self.slot.to_be_bytes());
                    Ok(16)
                }
                (READ_FLASH, Data::In(buf)) => {
                    let addr = u32::from_be_bytes(cmd[2..6].try_into().unwrap()) as usize;
                    buf.copy_from_slice(&self.image[addr..addr + buf.len()]);
                    Ok(buf.len())
                }
                (DISPLAY_ON, Data::In(buf)) => {
                    assert_eq!(cmd[2], 1);
                    buf[..2].copy_from_slice(&cmd[..2]);
                    Ok(16)
                }
                (DISPLAY_TEXT, Data::Out(buf)) => {
                    assert!(buf.len() <= 20);
                    assert!(matches!(cmd[2], 6 | 8));
                    self.frames.push(String::from_utf8(buf.to_vec()).unwrap());
                    Ok(buf.len())
                }
                (WRITE_MEMORY, Data::Out(buf)) => {
                    let addr = if self.slot == OWN_A.0 {
                        OWN_B.0
                    } else {
                        OWN_A.0
                    };
                    assert_eq!(cmd, cdb(WRITE_MEMORY, &addr_len_crc(addr, buf)));
                    assert_eq!(crc_cipher(buf, 0xffffffff), NORMAL_BOOT);
                    Ok(buf.len())
                }
                (JUMP, Data::In(_)) => {
                    let addr = if self.slot == OWN_A.0 {
                        OWN_B.0
                    } else {
                        OWN_A.0
                    };
                    assert_eq!(&cmd[2..6], &addr.to_be_bytes());
                    Err(ScsiError::Failed("Disconnected at reboot".into()))
                }
                _ => panic!("Unexpected USB operation {op:04x}"),
            }
        }
    }
    fn mock(slot: u32) -> Connection<Transport> {
        Connection {
            dev: Transport {
                slot,
                image: vec![0xff; crate::boards::FLASH_SIZE],
                ..Default::default()
            },
            path: "mock".into(),
            from_fm1_midi: true,
            lcd_active: false,
            chip_key: crate::boards::CHIP_KEY,
            flash_id: 0x856014,
            io: 512,
            read_io: 16384,
            retried: 0,
            last_retry: String::new(),
            own: "1.2".into(),
            mhz: 96,
        }
    }
    #[test]
    fn transfer_animation_and_normal_boot() {
        for slot in [OWN_A.0, OWN_B.0] {
            let mut c = mock(slot);
            if let Some(path) = std::env::var_os("BLUEBERRY_VERIFY_OFFLINE_IMAGE") {
                c.from_fm1_midi = false;
                c.dev.image = std::fs::read(path).unwrap();
                let analysis =
                    crate::boards::Analysis::new(&c.dev.image, Some(c.flash_id), c.chip_key);
                assert!(fm1_identity(&analysis));
                assert_eq!(analysis.app_status, crate::formats::AppStatus::Ok);
            }
            let image = c.read(0, crate::boards::FLASH_SIZE, &mut |_| {}).unwrap();
            assert_eq!(image, c.dev.image);
            assert_eq!(c.dev.frames.len(), 13);
            assert_eq!(c.dev.frames[0].trim(), "DOWNLOADING");
            for (i, line) in c.dev.frames[1..12].iter().enumerate() {
                assert_eq!(line.matches('-').count(), i);
                assert_eq!(line.trim().len(), 10);
            }
            assert_eq!(c.dev.frames[12].trim(), "CHECKING");
            c.boot_after_backup().unwrap();
            assert_eq!(c.dev.frames[13].trim(), "COMPLETE");
            assert!(
                c.dev
                    .commands
                    .ends_with(&[IDENTIFY, DISPLAY_TEXT, WRITE_MEMORY, JUMP])
            );
            assert_eq!(c.dev.commands.iter().filter(|&&op| op == JUMP).count(), 1);
        }
    }
    #[test]
    fn unknown_board_and_slot() {
        let mut c = mock(0);
        c.from_fm1_midi = false;
        c.read(0, crate::boards::FLASH_SIZE, &mut |_| {}).unwrap();
        assert!(c.dev.frames.is_empty());
        assert!(c.boot_after_backup().is_err());
        assert!(
            c.dev
                .commands
                .iter()
                .all(|op| matches!(*op, READ_FLASH | IDENTIFY))
        );
    }
}
