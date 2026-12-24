//! Lightweight frame-time diagnostics for the engine runtime.

use std::collections::VecDeque;

/// Rolling frame-time sampler.
#[derive(Clone, Debug)]
pub struct FrameProfiler {
    samples: VecDeque<f32>,
    capacity: usize,
}

impl FrameProfiler {
    /// Keep the last `capacity` frame times, in seconds.
    pub fn new(capacity: usize) -> Self {
        Self {
            samples: VecDeque::new(),
            capacity: capacity.max(1),
        }
    }

    /// Record one frame duration.
    pub fn record(&mut self, dt_seconds: f32) {
        if !dt_seconds.is_finite() || dt_seconds < 0.0 {
            return;
        }
        if self.samples.len() == self.capacity {
            self.samples.pop_front();
        }
        self.samples.push_back(dt_seconds);
    }

    /// Average frames per second over the recorded window.
    pub fn average_fps(&self) -> f32 {
        if self.samples.is_empty() {
            return 0.0;
        }
        let total: f32 = self.samples.iter().sum();
        if total <= 0.0 {
            0.0
        } else {
            self.samples.len() as f32 / total
        }
    }

    /// Slowest recorded frame in milliseconds.
    pub fn worst_frame_ms(&self) -> f32 {
        self.samples.iter().copied().fold(0.0, f32::max) * 1000.0
    }
}

impl Default for FrameProfiler {
    fn default() -> Self {
        Self::new(120)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn profiler_reports_average_fps() {
        let mut profiler = FrameProfiler::new(4);
        for _ in 0..4 {
            profiler.record(1.0 / 60.0);
        }
        assert!((profiler.average_fps() - 60.0).abs() < 0.1);
        assert!(profiler.worst_frame_ms() > 16.0);
    }
}
