//! Controller pointer motion is kept independent of Win32 for deterministic tests.
//! A virtual mouse is a source of real page input. Never accumulate neutral-stick noise.
const START: f32 = 0.34;
const STOP: f32 = 0.28;
#[derive(Default)]
struct Gate { active: bool }
impl Gate {
    fn amount(&mut self, magnitude: f32) -> f32 {
        let threshold = if self.active { STOP } else { START };
        if !magnitude.is_finite() || magnitude <= threshold {
            self.active = false;
            return 0.0;
        }
        self.active = true;
        let a = ((magnitude - STOP) / (1.0 - STOP)).clamp(0.0, 1.0);
        a * (0.2 + 0.8 * a)
    }
}
#[derive(Default, Debug, PartialEq, Eq)]
pub(crate) struct Motion {
    pub x: i32,
    pub y: i32,
    pub scroll: i32,
    pub active: bool,
}
#[derive(Default)]
pub(crate) struct PointerInput {
    left: Gate,
    right: Gate,
    x: f32,
    y: f32,
    wheel: f32,
    speed: f32,
}
impl PointerInput {
    pub fn reset(&mut self) { *self = Self::default(); }
    pub fn step(&mut self, x: f32, y: f32, scroll: f32, hat: i32, dt: f32, scale: f32) -> Motion {
        let radius = x.hypot(y);
        let amount = self.left.amount(radius);
        let (sx, sy) = if amount > 0.0 { (x / radius * amount, y / radius * amount) } else { (0.0, 0.0) };
        let (hx, hy) = match hat { 19 => (0.0, 1.0), 20 => (0.0, -1.0), 21 => (-1.0, 0.0), 22 => (1.0, 0.0), _ => (0.0, 0.0) };
        self.speed = if hat == 0 { 0.0 } else { (self.speed + dt * 1.6).min(0.9) };
        let (dx, dy) = (sx + hx * self.speed, sy + hy * self.speed);
        let scroll_axis = self.right.amount(scroll.abs()).copysign(scroll);
        // Discard sub-pixel leftovers as soon as an axis returns to rest. They
        // must not build up across separate twitches, sessions or focus changes.
        let far = 1500.0 * dt * scale;
        self.x = if dx == 0.0 { 0.0 } else { self.x + dx * far };
        self.y = if dy == 0.0 { 0.0 } else { self.y - dy * far };
        self.wheel = if scroll_axis == 0.0 { 0.0 } else { self.wheel + scroll_axis * dt * 2400.0 };
        let (mx,my) = (self.x.trunc() as i32, self.y.trunc() as i32);
        self.x -= mx as f32;
        self.y -= my as f32;
        let wheel = if self.wheel.abs() >= 20.0 { self.wheel as i32 } else { 0 };
        self.wheel -= wheel as f32;
        Motion { x: mx, y: my, scroll: wheel, active: dx != 0.0 || dy != 0.0 || scroll_axis != 0.0 }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn idle_stick_drift_does_not_accumulate_mouse_input() {
        let mut p = PointerInput::default();
        for i in 0..20_000 {
            let noise = 0.18 + (i % 11) as f32 * 0.009;
            // Both left axes are noisy, and the scroll stick drifts as well.
            assert_eq!(p.step(noise, 0.14, -noise, 0, 0.008, 2.0), Motion::default());
        }
    }
    #[test]
    fn movement_and_scroll_are_responsive_and_release_clears_residue() {
        let mut p = PointerInput::default();
        let m = p.step(0.8, 0.0, -0.9, 0, 0.05, 1.0);
        assert!(m.x > 0 && m.scroll < 0 && m.active);
        for _ in 0..1000 { assert_eq!(p.step(0.19, 0.14, 0.22, 0, 0.008, 1.0), Motion::default()); }
        assert_eq!((p.x,p.y,p.wheel),(0.0,0.0,0.0));
        let m = p.step(0.0, 0.0, 0.0, 22, 0.05, 1.0);
        assert!(m.x > 0 && m.active);
        p.reset();
        assert_eq!(p.step(0.0, 0.0, 0.0, 0, 0.05, 1.0), Motion::default());
    }
    #[test]
    fn hysteresis_stops_idle_wobbles_without_cutting_off_intentional_motion() {
        let mut p = PointerInput::default();
        assert!(!p.step(0.32,0.0,0.32,0,0.008,1.0).active);
        assert!(p.step(0.45,0.0,0.45,0,0.008,1.0).active);
        assert!(p.step(0.31,0.0,0.31,0,0.008,1.0).active);
        assert!(!p.step(0.27,0.0,0.27,0,0.008,1.0).active);
        assert!(!p.step(0.32,0.0,0.32,0,0.008,1.0).active);
    }
}
