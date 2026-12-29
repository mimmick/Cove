//! Game controllers. Over a web page they move the Player cursor, and in Cove's own screens they act as arrows.
use super::window::in_front;
use gilrs::{Axis, Button, Event, EventType, GilrsBuilder};
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Press {
    /// 19 up, 20 down, 21 left, 22 right, as in the shared pages.
    Arrow(i32),
    Motion(i32, i32, i32),
    Down(Button),
    Up(Button),
    /// Every held button is let go: the window lost the person's attention or the controller went away.
    Gone,
}
/// Whether sticks move the mouse pointer.
pub static POINTER: AtomicBool = AtomicBool::new(false);

/// A stick direction that needs a clear push to start or change and holds through small wobbles.
fn direction(x: f32, y: f32, before: i32) -> i32 {
    let (ax, ay) = (x.abs(), y.abs());
    let held = match before { 21 => -x, 22 => x, 19 => y, 20 => -y, _ => 0.0 };
    let cross = if before >= 21 { ay } else { ax };
    if held >= 0.42 && (cross < 0.63 || cross < held + 0.18) {
        return before;
    }
    if ax.max(ay) < 0.63 {
        0
    } else if ax > ay {
        if x < 0.0 { 21 } else { 22 }
    } else if y > 0.0 {
        19
    } else {
        20
    }
}
fn curve(v: f32) -> f32 {
    let a = ((v.abs() - 0.18) / 0.82).clamp(0.0, 1.0);
    (a * (0.2 + 0.8 * a)).copysign(v)
}
/// Runs on a thread of its own until the app closes. The second value says whether it is a PlayStation controller.
pub fn start(app: &'static str, heard: impl Fn(Press, bool) + Send + 'static) {
    std::thread::spawn(move || {
        let mut all = match GilrsBuilder::new().build() {
            Ok(all) => all,
            Err(error) => {
                let _ = std::fs::write(super::data(app).join("controller.log"), format!("XInput initialization failed: {error}"));
                return;
            }
        };
        let trace = std::env::var_os("COVE_PAD_TRACE").is_some();
        let (mut arrow, mut since, mut steps) = (0, Instant::now(), 0u64);
        let (mut rest_x, mut rest_y, mut wheel, mut speed) = (0f32, 0f32, 0f32, 0f32);
        let mut sony = false;
        let mut used = None;
        let mut front = false;
        let mut last = Instant::now();
        // Input events wake the blocking wait immediately. Only continuous
        // pointer motion and held navigation need frequent timeout ticks.
        let mut moving = false;
        loop {
            let wait_ms = if moving { 8 } else if arrow != 0 { 16 } else { 250 };
            let event = all.next_event_blocking(Some(Duration::from_millis(wait_ms)));
            let was_moving = moving;
            moving = false;
            let now_front = in_front();
            if front && !now_front {
                heard(Press::Gone, sony);
                arrow = 0;
            }
            front = now_front;
            if let Some(Event { id, event, .. }) = event {
                if trace {
                    use std::io::Write;
                    let path = super::data(app).join("controller.log");
                    if path.metadata().map_or(0, |m| m.len()) > 131072 { let _ = std::fs::remove_file(&path); }
                    if let Ok(mut file) = std::fs::OpenOptions::new().create(true).append(true).open(path) {
                        let _ = writeln!(file, "{id:?} {event:?} foreground={front}");
                    }
                }
                used = Some(id);
                sony = all.gamepad(id).vendor_id() == Some(0x054c);
                match event {
                    _ if !front => {}
                    EventType::Disconnected => {
                        used = None;
                        heard(Press::Gone, sony);
                    }
                    EventType::ButtonPressed(b, _) if !matches!(b, Button::DPadUp | Button::DPadDown | Button::DPadLeft | Button::DPadRight) => heard(Press::Down(b), sony),
                    EventType::ButtonReleased(b, _) if !matches!(b, Button::DPadUp | Button::DPadDown | Button::DPadLeft | Button::DPadRight) => heard(Press::Up(b), sony),
                    _ => {}
                }
            }
            let passed = last.elapsed().as_secs_f32().min(0.05);
            last = Instant::now();
            let Some(pad) = used.and_then(|id| all.connected_gamepad(id)) else { continue };
            if !front {
                continue;
            }
            let on = |b| pad.is_pressed(b);
            let hat = if on(Button::DPadUp) { 19 } else if on(Button::DPadDown) { 20 } else if on(Button::DPadLeft) { 21 } else if on(Button::DPadRight) { 22 } else { 0 };
            let (x, y) = (pad.value(Axis::LeftStickX), pad.value(Axis::LeftStickY));
            if POINTER.load(Ordering::Relaxed) {
                arrow = 0;
                let (hx, hy) = match hat { 19 => (0.0, 1.0), 20 => (0.0, -1.0), 21 => (-1.0, 0.0), 22 => (1.0, 0.0), _ => (0.0, 0.0) };
                let passed = if was_moving { passed } else { passed.min(0.008) };
                // The D-pad starts slowly, so single taps can reach small links.
                speed = if hat == 0 { 0.0 } else { (speed + passed * 1.6).min(0.9) };
                let (dx, dy) = (curve(x) + hx * speed, curve(y) + hy * speed);
                let scroll_axis = curve(pad.value(Axis::RightStickY));
                moving = dx != 0.0 || dy != 0.0 || scroll_axis != 0.0;
                if !moving { continue; }
                let far = 1500.0 * passed * super::window::scale(super::window::main_window()) as f32;
                rest_x += dx * far;
                rest_y -= dy * far;
                let (mx,my) = (rest_x.trunc(),rest_y.trunc());
                rest_x -= mx;
                rest_y -= my;
                wheel += scroll_axis * passed * 2400.0;
                let scroll = if wheel.abs() >= 20.0 { wheel as i32 } else { 0 };
                wheel -= scroll as f32;
                if mx != 0.0 || my != 0.0 { heard(Press::Motion(mx as i32,my as i32,0), sony); }
                if scroll != 0 { heard(Press::Motion(0,0,scroll), sony); }
                continue;
            }
            let next = if hat != 0 { hat } else { direction(x, y, arrow) };
            if next != arrow {
                arrow = next;
                steps = 0;
                since = Instant::now();
                if arrow != 0 {
                    heard(Press::Arrow(arrow), sony);
                }
            } else if arrow != 0 {
                // The first repeat waits, then they come faster.
                let wait = if steps == 0 { 355 } else { (185 - 15 * steps.min(6)).max(105) };
                if since.elapsed() >= Duration::from_millis(wait) {
                    steps += 1;
                    since = Instant::now();
                    heard(Press::Arrow(arrow), sony);
                }
            }
        }
    });
}

#[cfg(test)]
mod tests {
    use super::direction;
    #[test]
    fn sticks() {
        assert_eq!((direction(0.0, 0.9, 0), direction(0.0, -0.9, 0), direction(-0.9, 0.1, 0), direction(0.5, 0.0, 0)), (19, 20, 21, 0));
        assert_eq!((direction(0.5, 0.2, 22), direction(0.3, 0.0, 22), direction(0.5, 0.9, 22)), (22, 0, 19));
    }
}
