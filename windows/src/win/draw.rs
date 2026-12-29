//! Small pictures with smooth, see-through edges, for windows that lie over a video. Colors are 0xAARRGGBB, as in the TV version.
use windows::core::HSTRING;
use windows::Win32::Foundation::{HWND, POINT, SIZE};
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::Graphics::GdiPlus::*;
use windows::Win32::UI::WindowsAndMessaging::{UpdateLayeredWindow, ULW_ALPHA};

/// Pixels that already hold their transparency (PixelFormat32bppPARGB).
const PIXELS: i32 = 0xE200B;

pub struct Canvas {
    dc: HDC,
    picture: HBITMAP,
    before: HGDIOBJ,
    image: *mut GpBitmap,
    g: *mut GpGraphics,
    size: SIZE,
}
impl Canvas {
    pub fn new(width: i32, height: i32) -> Option<Canvas> {
        static READY: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
        unsafe {
            if !*READY.get_or_init(|| {
                let mut token = 0;
                GdiplusStartup(&mut token, &GdiplusStartupInput { GdiplusVersion: 1, ..Default::default() }, std::ptr::null_mut()) == Ok
            }) { return None; }
            let (width, height) = (width.max(1), height.max(1));
            let head = BITMAPINFO { bmiHeader: BITMAPINFOHEADER { biSize: size_of::<BITMAPINFOHEADER>() as u32, biWidth: width, biHeight: -height, biPlanes: 1, biBitCount: 32, ..Default::default() }, ..Default::default() };
            let mut bits = std::ptr::null_mut();
            let picture = CreateDIBSection(None, &head, DIB_RGB_COLORS, &mut bits, None, 0).ok()?;
            let dc = CreateCompatibleDC(None);
            let before = SelectObject(dc, picture.into());
            let mut c = Canvas { dc, picture, before, image: std::ptr::null_mut(), g: std::ptr::null_mut(), size: SIZE { cx: width, cy: height } };
            if GdipCreateBitmapFromScan0(width, height, width * 4, PIXELS, Some(bits as *const u8), &mut c.image) != Ok
                || GdipGetImageGraphicsContext(c.image as *mut GpImage, &mut c.g) != Ok { return None; }
            GdipSetSmoothingMode(c.g, SmoothingModeAntiAlias);
            GdipSetPixelOffsetMode(c.g, PixelOffsetModeHalf);
            GdipSetTextRenderingHint(c.g, TextRenderingHintAntiAlias);
            Some(c)
        }
    }
    /// A rounded rectangle whose color runs from top to bottom, with a line just inside its edge.
    pub fn pane(&self, at: [f32; 4], radius: f32, colors: (u32, u32), edge: Option<(u32, f32)>) {
        let half = edge.map_or(0.0, |e| e.1 / 2.0);
        let (x, y, w, h) = (at[0] + half, at[1] + half, at[2] - half * 2.0, at[3] - half * 2.0);
        let d = (radius - half).max(0.5) * 2.0;
        unsafe {
            let (mut path, mut brush, mut pen) = (std::ptr::null_mut(), std::ptr::null_mut(), std::ptr::null_mut());
            GdipCreatePath(FillModeAlternate, &mut path);
            GdipAddPathArc(path, x, y, d, d, 180.0, 90.0);
            GdipAddPathArc(path, x + w - d, y, d, d, 270.0, 90.0);
            GdipAddPathArc(path, x + w - d, y + h - d, d, d, 0.0, 90.0);
            GdipAddPathArc(path, x, y + h - d, d, d, 90.0, 90.0);
            GdipClosePathFigure(path);
            GdipCreateLineBrushFromRect(&RectF { X: at[0], Y: at[1], Width: at[2], Height: at[3] }, colors.0, colors.1, LinearGradientModeVertical, WrapModeTileFlipXY, &mut brush);
            GdipFillPath(self.g, brush as *mut GpBrush, path);
            GdipDeleteBrush(brush as *mut GpBrush);
            if let Some((color, wide)) = edge {
                GdipCreatePen1(color, wide, UnitPixel, &mut pen);
                GdipDrawPath(self.g, pen, path);
                GdipDeletePen(pen);
            }
            GdipDeletePath(path);
        }
    }
    /// A line with round ends through a few points.
    pub fn line(&self, points: &[(f32, f32)], color: u32, wide: f32) {
        let points: Vec<PointF> = points.iter().map(|p| PointF { X: p.0, Y: p.1 }).collect();
        unsafe {
            let mut pen = std::ptr::null_mut();
            GdipCreatePen1(color, wide, UnitPixel, &mut pen);
            GdipSetPenLineCap197819(pen, LineCapRound, LineCapRound, DashCapRound);
            GdipSetPenLineJoin(pen, LineJoinRound);
            GdipDrawLines(self.g, pen, points.as_ptr(), points.len() as i32);
            GdipDeletePen(pen);
        }
    }
    /// Writes a line in the middle of its place, and says how wide it is. Without a color it only measures.
    pub fn text(&self, words: &str, bold: bool, size: f32, at: [f32; 4], color: Option<u32>) -> f32 {
        unsafe {
            let (mut family, mut font, mut format, mut brush) = (std::ptr::null_mut(), std::ptr::null_mut(), std::ptr::null_mut(), std::ptr::null_mut());
            let name = |n: &str, f: &mut *mut GpFontFamily| GdipCreateFontFamilyFromName(&HSTRING::from(n), std::ptr::null_mut(), f) == Ok;
            if !name(if bold { "Segoe UI Semibold" } else { "Segoe UI" }, &mut family) && !name("Segoe UI", &mut family) && !name("Arial", &mut family) { return 0.0; }
            GdipCreateFont(family, size, 0, UnitPixel, &mut font);
            let mut shared = std::ptr::null_mut();
            GdipStringFormatGetGenericTypographic(&mut shared);
            GdipCloneStringFormat(shared, &mut format);
            GdipSetStringFormatAlign(format, StringAlignmentCenter);
            GdipSetStringFormatLineAlign(format, StringAlignmentCenter);
            let (words, mut found, mut a, mut b) = (HSTRING::from(words), RectF::default(), 0, 0);
            GdipMeasureString(self.g, &words, words.len() as i32, font, &RectF { X: 0.0, Y: 0.0, Width: 4000.0, Height: 400.0 }, format, &mut found, &mut a, &mut b);
            if let Some(color) = color {
                GdipCreateSolidFill(color, &mut brush);
                // A little wider than measured, so rounding never wraps the line.
                GdipDrawString(self.g, &words, words.len() as i32, font, &RectF { X: at[0] - 4.0, Y: at[1], Width: at[2] + 8.0, Height: at[3] }, format, brush as *const GpBrush);
                GdipDeleteBrush(brush as *mut GpBrush);
            }
            GdipDeleteStringFormat(format);
            GdipDeleteFont(font);
            GdipDeleteFontFamily(family);
            found.Width
        }
    }
    /// Puts the picture on a layered window, with its corner at a place on the desktop.
    pub fn show(&self, window: HWND, x: i32, y: i32) {
        unsafe {
            GdipFlush(self.g, FlushIntentionSync);
            let blend = BLENDFUNCTION { BlendOp: AC_SRC_OVER as u8, BlendFlags: 0, SourceConstantAlpha: 255, AlphaFormat: AC_SRC_ALPHA as u8 };
            let _ = UpdateLayeredWindow(window, None, Some(&POINT { x, y }), Some(&self.size), Some(self.dc), Some(&POINT::default()), windows::Win32::Foundation::COLORREF(0), Some(&blend), ULW_ALPHA);
        }
    }
}
impl Drop for Canvas {
    fn drop(&mut self) {
        unsafe {
            if !self.g.is_null() { GdipDeleteGraphics(self.g); }
            if !self.image.is_null() { GdipDisposeImage(self.image as *mut GpImage); }
            SelectObject(self.dc, self.before);
            let _ = DeleteObject(self.picture.into());
            let _ = DeleteDC(self.dc);
        }
    }
}
