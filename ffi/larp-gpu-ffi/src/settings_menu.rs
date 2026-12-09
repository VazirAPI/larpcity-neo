//! Borrowed C++ menu rows copied into the existing GPU overlay's center slot.
use larp_gpu::overlay::{self, Band, Panel, Row, Span, Tone};

#[repr(C)]
pub struct MenuRow {
    text: *const u8,
    len: usize,
    band: u8,
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn larp_rs_menu_show(rows: *const MenuRow, count: usize) {
    if rows.is_null() || count == 0 || count > 128 {
        return;
    }
    // The adapter guarantees valid borrowed buffers for the duration of this call.
    let rows = unsafe { std::slice::from_raw_parts(rows, count) };
    let rows = rows.iter().map(|row| {
        let text = if row.text.is_null() || row.len == 0 {
            String::new()
        } else {
            let bytes = unsafe { std::slice::from_raw_parts(row.text, row.len.min(4096)) };
            String::from_utf8_lossy(bytes).into_owned()
        };
        Row {
            band: match row.band { 1 => Band::Title, 2 => Band::Selected, 3 => Band::Rule, _ => Band::Plain },
            spans: vec![Span { column: 2, text, tone: if row.band == 1 { Tone::Heading } else { Tone::Text } }],
        }
    }).collect();
    overlay::show(Panel { columns: 80, rows });
}

#[unsafe(no_mangle)]
pub extern "C" fn larp_rs_menu_hide() {
    overlay::hide();
}
