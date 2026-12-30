use crate::device::DeviceInfo;
use crate::error::{Result, Rtx30Error};
use crate::regs;

use std::process::Command;

/// Enumerate NVIDIA GPUs visible to macOS (read-only, uses system_profiler).
pub fn enumerate_nvidia_displays() -> Result<Vec<DeviceInfo>> {
    let out = Command::new("/usr/sbin/system_profiler")
        .args(["SPDisplaysDataType"])
        .output()
        .map_err(|_| Rtx30Error::Internal)?;

    if !out.status.success() {
        return Err(Rtx30Error::Internal);
    }

    let text = String::from_utf8_lossy(&out.stdout);
    parse_system_profiler_displays(&text)
}

fn parse_system_profiler_displays(text: &str) -> Result<Vec<DeviceInfo>> {
    let mut devices = Vec::new();
    let mut current_name: Option<String> = None;
    let mut vendor_id: Option<u16> = None;
    let mut device_id: Option<u16> = None;
    let mut vram_mb: Option<u64> = None;

    let flush = |devices: &mut Vec<DeviceInfo>,
                 current_name: &mut Option<String>,
                 vendor_id: &mut Option<u16>,
                 device_id: &mut Option<u16>,
                 vram_mb: &mut Option<u64>| {
        if let (Some(name), Some(vid), Some(did)) = (current_name.clone(), *vendor_id, *device_id) {
            if vid == regs::NVIDIA_VENDOR_ID {
                devices.push(DeviceInfo {
                    vendor_id: vid,
                    device_id: did,
                    name,
                    vram_bytes: vram_mb.unwrap_or(0) * 1024 * 1024,
                });
            }
        }
        *current_name = None;
        *vendor_id = None;
        *device_id = None;
        *vram_mb = None;
    };

    for line in text.lines() {
        let line = line.trim();
        if line.is_empty() {
            continue;
        }

        if line.ends_with(':')
            && !line.starts_with("Chipset Model:")
            && !line.starts_with("Displays:")
            && !line.starts_with("Vendor:")
            && !line.starts_with("Device ID:")
            && !line.starts_with("Revision ID:")
            && !line.starts_with("VRAM")
            && !line.starts_with("Type:")
            && !line.starts_with("Bus:")
            && !line.starts_with("Metal")
            && !line.starts_with("Display Serial")
            && !line.starts_with("Resolution:")
            && !line.starts_with("UI Looks")
            && !line.starts_with("Framebuffer")
            && !line.starts_with("Main Display")
            && !line.starts_with("Mirror")
            && !line.starts_with("Online")
            && !line.starts_with("Rotation")
            && !line.starts_with("Graphics/Displays")
        {
            // New card/block name
            if current_name.is_some() {
                flush(&mut devices, &mut current_name, &mut vendor_id, &mut device_id, &mut vram_mb);
            }
            current_name = Some(line.trim_end_matches(':').to_string());
            continue;
        }

        if let Some(v) = line.strip_prefix("Chipset Model:") {
            let name = v.trim().to_string();
            if !name.is_empty() {
                current_name = Some(name);
            }
            continue;
        }
        if let Some(v) = line.strip_prefix("Vendor:") {
            vendor_id = parse_hex_field(v);
            continue;
        }
        if let Some(v) = line.strip_prefix("Device ID:") {
            device_id = parse_hex_field(v);
            continue;
        }
        if line.starts_with("VRAM") {
            // e.g. "VRAM (Total): 12 GB" or "VRAM (Dynamic, Max): ..."
            if let Some((_, rhs)) = line.split_once(':') {
                vram_mb = parse_vram_mb(rhs.trim());
            }
            continue;
        }
    }

    flush(&mut devices, &mut current_name, &mut vendor_id, &mut device_id, &mut vram_mb);

    if devices.is_empty() {
        return Err(Rtx30Error::NoDevice);
    }
    Ok(devices)
}

fn parse_hex_field(s: &str) -> Option<u16> {
    // "NVIDIA (0x10de)" or "0x2504"
    let s = s.trim();
    let start = s.find("0x").or_else(|| s.find("0X"))?;
    let hex = &s[start + 2..];
    let hex: String = hex.chars().take_while(|c| c.is_ascii_hexdigit()).collect();
    if hex.is_empty() {
        return None;
    }
    u16::from_str_radix(&hex, 16).ok()
}

fn parse_vram_mb(s: &str) -> Option<u64> {
    // "12 GB" / "8192 MB"
    let parts: Vec<&str> = s.split_whitespace().collect();
    if parts.len() < 2 {
        return None;
    }
    let n: u64 = parts[0].parse().ok()?;
    match parts[1].to_ascii_uppercase().as_str() {
        "GB" => Some(n * 1024),
        "MB" => Some(n),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_sample_output() {
        let sample = r#"
Graphics/Displays:

    NVIDIA GeForce RTX 3060:

      Chipset Model: NVIDIA GeForce RTX 3060
      Type: GPU
      Bus: PCIe
      VRAM (Total): 12 GB
      Vendor: NVIDIA (0x10de)
      Device ID: 0x2504
      Revision ID: 0x00a1
"#;
        let devs = parse_system_profiler_displays(sample).unwrap();
        assert_eq!(devs.len(), 1);
        assert_eq!(devs[0].vendor_id, 0x10de);
        assert_eq!(devs[0].device_id, 0x2504);
        assert_eq!(devs[0].vram_bytes, 12 * 1024 * 1024 * 1024);
    }
}
