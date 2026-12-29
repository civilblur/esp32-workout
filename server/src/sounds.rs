//! The rest alarm sounds as WAV files (GLOSSARY "Rest alarm", "Rest alarm on Home Assistant"): the Speaker rest
//! alarm plays them on Home Assistant's media player. Drawn from `protocol/rest-alarm-sounds.json`, the same notes the
//! web app plays with Web Audio (`server/web/src/app/pages/settings/sounds.ts`), and rung the same way: the sound
//! again and again, `ring_gap_s` after it ends, the last one cut at the ring's end.

use axum::body::Bytes;
use serde::Deserialize;
use std::collections::{BTreeMap, VecDeque};
use std::f64::consts::PI;
use std::sync::OnceLock;

/// The notes, shared with the web app.
pub const SOUNDS_JSON: &str = include_str!("../../protocol/rest-alarm-sounds.json");
/// 44.1 kHz, 16-bit, mono: what every media player plays.
pub const SAMPLE_RATE: u32 = 44_100;
/// The longest ring a file holds, in seconds (Alarm stops after's longest choice).
pub const MAX_RING_S: u32 = 30;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Wave {
    Sine,
    Triangle,
    Square,
}

/// One oscillator: when it starts and how long it sounds, in seconds; `fade` dies away, else it holds and stops.
#[derive(Debug, Clone, Deserialize)]
pub struct Tone {
    pub wave: Wave,
    pub hz: f64,
    pub at: f64,
    pub lasts: f64,
    pub gain: f64,
    #[serde(default)]
    pub fade: bool,
}

#[derive(Debug, Deserialize)]
pub struct Sounds {
    pub ring_gap_s: f64,
    pub faint: f64,
    pub sounds: BTreeMap<String, Vec<Tone>>,
}

pub fn sounds() -> &'static Sounds {
    static SOUNDS: OnceLock<Sounds> = OnceLock::new();
    SOUNDS
        .get_or_init(|| serde_json::from_str(SOUNDS_JSON).expect("protocol/rest-alarm-sounds.json"))
}

impl Sounds {
    /// How long one sound lasts, in seconds.
    fn length_of(tones: &[Tone]) -> f64 {
        tones.iter().map(|t| t.at + t.lasts).fold(0.0, f64::max)
    }

    /// A ringing sound starts again this many seconds after it last started (sounds.ts `ringPeriodS`).
    pub fn ring_period_s(&self, tones: &[Tone]) -> f64 {
        ((Self::length_of(tones) + self.ring_gap_s) * 1000.0).round() / 1000.0
    }
}

/// A band-limited wave at `phase` cycles (Web Audio's oscillators are band-limited too): the harmonics under half the
/// sample rate, scaled so the peak is 1.
struct Oscillator {
    wave: Wave,
    harmonics: u32,
    scale: f64,
}

impl Oscillator {
    fn new(wave: Wave, hz: f64) -> Oscillator {
        let harmonics = ((f64::from(SAMPLE_RATE) / 2.0) / hz).floor().max(1.0) as u32;
        let mut oscillator = Oscillator {
            wave,
            harmonics,
            scale: 1.0,
        };
        let peak = (0..2048)
            .map(|i| oscillator.raw(f64::from(i) / 2048.0).abs())
            .fold(0.0, f64::max);
        if peak > 0.0 {
            oscillator.scale = 1.0 / peak;
        }
        oscillator
    }

    fn raw(&self, phase: f64) -> f64 {
        let x = 2.0 * PI * phase;
        match self.wave {
            Wave::Sine => x.sin(),
            Wave::Square => (1..=self.harmonics)
                .step_by(2)
                .map(|n| (f64::from(n) * x).sin() / f64::from(n))
                .sum(),
            Wave::Triangle => (1..=self.harmonics)
                .step_by(2)
                .enumerate()
                .map(|(k, n)| {
                    let sign = if k % 2 == 0 { 1.0 } else { -1.0 };
                    sign * (f64::from(n) * x).sin() / f64::from(n * n)
                })
                .sum(),
        }
    }

    fn at(&self, phase: f64) -> f64 {
        self.raw(phase) * self.scale
    }
}

/// The sounds there are, as `protocol/rest-alarm-sounds.json` names them (`off` has no notes).
pub const SOUND_NAMES: [&str; 4] = ["chime", "pulse", "bell", "triple_beep"];

/// `name` as one of `SOUND_NAMES` (so a key or a URL never holds the request's own text); `None` for another.
pub fn sound_name(name: &str) -> Option<&'static str> {
    SOUND_NAMES.into_iter().find(|known| *known == name)
}

/// The sound `name` ringing for `ring_s` seconds, mixed (f32: half a f64 mix's memory, 5 MB for 30 s); `None` for a
/// name with no notes (`off`, unknown).
fn mix(name: &str, ring_s: u32) -> Option<Vec<f32>> {
    let all = sounds();
    let tones = all.sounds.get(name).filter(|tones| !tones.is_empty())?;
    let rate = f64::from(SAMPLE_RATE);
    let end = f64::from(ring_s);
    let period = all.ring_period_s(tones);
    let mut mix = vec![0.0f32; (ring_s * SAMPLE_RATE) as usize];
    let oscillators: Vec<Oscillator> = tones
        .iter()
        .map(|t| Oscillator::new(t.wave, t.hz))
        .collect();
    let mut k = 0u32;
    while f64::from(k) * period < end {
        for (tone, oscillator) in tones.iter().zip(&oscillators) {
            let from = f64::from(k) * period + tone.at;
            if from >= end {
                continue;
            }
            let to = (from + tone.lasts).min(end);
            let first = (from * rate).ceil() as usize;
            let last = ((to * rate).ceil() as usize).min(mix.len());
            for (i, sample) in mix.iter_mut().enumerate().take(last).skip(first) {
                let t = i as f64 / rate;
                // Web Audio's exponential ramp from the gain at `from` to `faint` at `to`; else it holds.
                let gain = if tone.fade {
                    tone.gain * (all.faint / tone.gain).powf((t - from) / (to - from))
                } else {
                    tone.gain
                };
                *sample += (gain * oscillator.at(tone.hz * (t - from))) as f32;
            }
        }
        k += 1;
    }
    Some(mix)
}

/// The sound `name` ringing for `ring_s` seconds as a RIFF WAVE file: mono, 16-bit, `SAMPLE_RATE`, each sample
/// written straight from the mix. `None` for a name with no notes.
pub fn render_wav(name: &str, ring_s: u32) -> Option<Vec<u8>> {
    let mix = mix(name, ring_s)?;
    let data_len = (mix.len() * 2) as u32;
    let mut out = Vec::with_capacity(44 + mix.len() * 2);
    out.extend_from_slice(b"RIFF");
    out.extend_from_slice(&(36 + data_len).to_le_bytes());
    out.extend_from_slice(b"WAVEfmt ");
    out.extend_from_slice(&16u32.to_le_bytes());
    out.extend_from_slice(&1u16.to_le_bytes()); // PCM
    out.extend_from_slice(&1u16.to_le_bytes()); // mono
    out.extend_from_slice(&SAMPLE_RATE.to_le_bytes());
    out.extend_from_slice(&(SAMPLE_RATE * 2).to_le_bytes());
    out.extend_from_slice(&2u16.to_le_bytes());
    out.extend_from_slice(&16u16.to_le_bytes());
    out.extend_from_slice(b"data");
    out.extend_from_slice(&data_len.to_le_bytes());
    for v in mix {
        let sample = (v.clamp(-1.0, 1.0) * f32::from(i16::MAX)).round() as i16;
        out.extend_from_slice(&sample.to_le_bytes());
    }
    Some(out)
}

/// How many files are drawn at once, whoever asks (`GET /api/v1/sounds` needs no login): another request gets 503
/// `busy` instead of a thread and 5 MB more.
pub const MAX_RENDERS: usize = 2;
pub static RENDERS: tokio::sync::Semaphore = tokio::sync::Semaphore::const_new(MAX_RENDERS);

/// The finished files kept, the most recently used first: a player asking again, or a flood of one URL, is answered
/// from here (at most `CACHED_FILES` × 2.6 MB).
pub const CACHED_FILES: usize = 8;

type Key = (&'static str, u32);
static CACHE: std::sync::Mutex<VecDeque<(Key, Bytes)>> = std::sync::Mutex::new(VecDeque::new());

/// A kept file, now the most recently used.
pub fn get_cached(sound: &'static str, ring_s: u32) -> Option<Bytes> {
    let mut cache = CACHE.lock().unwrap_or_else(|e| e.into_inner());
    let at = cache.iter().position(|(key, _)| *key == (sound, ring_s))?;
    let entry = cache.remove(at)?;
    let bytes = entry.1.clone();
    cache.push_front(entry);
    Some(bytes)
}

/// Keeps a file, dropping the least recently used past `CACHED_FILES`.
pub fn put_cached(sound: &'static str, ring_s: u32, bytes: Bytes) {
    let mut cache = CACHE.lock().unwrap_or_else(|e| e.into_inner());
    cache.retain(|(key, _)| *key != (sound, ring_s));
    cache.push_front(((sound, ring_s), bytes));
    cache.truncate(CACHED_FILES);
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The samples of `render_wav`'s file.
    fn render(name: &str, ring_s: u32) -> Option<Vec<i16>> {
        let wav = render_wav(name, ring_s)?;
        Some(
            wav[44..]
                .chunks(2)
                .map(|b| i16::from_le_bytes([b[0], b[1]]))
                .collect(),
        )
    }

    fn seconds_with_sound(samples: &[i16]) -> Vec<bool> {
        samples
            .chunks(SAMPLE_RATE as usize / 10)
            .map(|c| c.iter().any(|s| s.unsigned_abs() > 300))
            .collect()
    }

    #[test]
    fn every_sound_the_web_offers_has_notes() {
        for name in ["chime", "pulse", "bell", "triple_beep"] {
            let samples = render(name, 5).unwrap();
            assert_eq!(samples.len(), 5 * SAMPLE_RATE as usize, "{name}");
            assert!(
                samples.iter().any(|s| s.unsigned_abs() > 1000),
                "{name} is heard"
            );
        }
        assert!(render("off", 5).is_none());
        assert!(render("gong", 5).is_none());
    }

    #[test]
    fn pulse_rings_two_beeps_then_the_gap() {
        // Pulse: beeps at 0 and 0.3 s for 0.15 s; the sound is 0.45 s, so it starts again at 1.25 s.
        let all = sounds();
        assert_eq!(all.ring_period_s(&all.sounds["pulse"]), 1.25);
        let heard = seconds_with_sound(&render("pulse", 2).unwrap());
        // In tenths of a second: 0.0–0.1 beep, 0.1–0.2 the rest of it, 0.2 quiet, 0.3–0.4 beep, …, 1.25 again.
        assert!(
            heard[0] && heard[1] && !heard[2] && heard[3] && heard[4] && !heard[6] && !heard[11]
        );
        assert!(heard[13]);
    }

    #[test]
    fn the_ring_is_cut_at_its_end() {
        let samples = render("bell", 3).unwrap();
        assert_eq!(samples.len(), 3 * SAMPLE_RATE as usize);
        // Bell's 2 s sound starts again at 2.8 s and is cut 0.2 s later, mid-ring.
        let heard = seconds_with_sound(&samples);
        assert!(heard[28] && heard[29]);
    }

    #[test]
    fn the_loudest_sample_keeps_the_web_gain() {
        // Chime's sine starts at 0.3 of full scale (Web Audio's gain), never clipped.
        let peak = render("chime", 1)
            .unwrap()
            .iter()
            .map(|s| s.unsigned_abs())
            .max()
            .unwrap();
        assert!((9_500..=10_000).contains(&peak), "{peak}");
        let beep = render("triple_beep", 1)
            .unwrap()
            .iter()
            .map(|s| s.unsigned_abs())
            .max()
            .unwrap();
        assert!((4_500..=5_200).contains(&beep), "{beep}");
    }

    #[test]
    fn wav_header_says_mono_16_bit_44k() {
        let wav = render_wav("chime", 1).unwrap();
        let data = 44_100 * 2;
        assert_eq!(&wav[0..4], b"RIFF");
        assert_eq!(u32::from_le_bytes(wav[4..8].try_into().unwrap()), 36 + data);
        assert_eq!(&wav[8..16], b"WAVEfmt ");
        assert_eq!(u16::from_le_bytes(wav[22..24].try_into().unwrap()), 1);
        assert_eq!(u32::from_le_bytes(wav[24..28].try_into().unwrap()), 44_100);
        assert_eq!(&wav[36..40], b"data");
        assert_eq!(wav.len(), 44 + data as usize);
    }

    #[test]
    fn only_the_known_names_are_sounds() {
        assert_eq!(sound_name("bell"), Some("bell"));
        for other in ["off", "Bell", "bell ", "../bell", ""] {
            assert_eq!(sound_name(other), None, "{other:?}");
        }
        for name in SOUND_NAMES {
            assert!(render_wav(name, 1).is_some(), "{name}");
        }
    }

    #[test]
    fn the_cache_keeps_the_last_8_most_recently_used_first() {
        // Lengths no other test asks for: the cache is the process's.
        for s in 11..=19 {
            put_cached("pulse", s, Bytes::from(vec![s as u8]));
        }
        assert!(get_cached("pulse", 11).is_none(), "the oldest went");
        assert_eq!(get_cached("pulse", 12).unwrap()[0], 12);
        put_cached("pulse", 20, Bytes::from(vec![20]));
        assert!(get_cached("pulse", 12).is_some(), "used last: kept");
        assert!(
            get_cached("pulse", 13).is_none(),
            "the least recently used went"
        );
    }
}
