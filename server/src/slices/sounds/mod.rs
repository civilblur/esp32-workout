//! The rest alarm sounds as WAV files (GLOSSARY "Rest alarm", "Rest alarm on Home Assistant"): the Speaker rest
//! alarm plays them on Home Assistant's media player. Drawn from `protocol/rest-alarm-sounds.json`, the same notes the
//! web app plays with Web Audio (`server/web/src/app/pages/settings/sounds.ts`), and rung the same way: the sound
//! again and again, `ring_gap_s` after it ends.
//!
//! Nothing is drawn per request (`GET /api/v1/sounds` needs no login): `prepare` draws each sound once, ringing for
//! `MAX_RING_S`, at the server's start (about 2.6 MB each), and a file of N seconds is the start of that one with its
//! own 44-byte header, cut at the end of the last whole ring that fits in N s (no ring is chopped; when none fits,
//! the first ring whole).

use axum::body::Bytes;
use serde::Deserialize;
use std::collections::BTreeMap;
use std::f64::consts::PI;
use std::sync::OnceLock;

/// The notes, shared with the web app.
pub const SOUNDS_JSON: &str = include_str!("../../../../protocol/rest-alarm-sounds.json");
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

/// The sound `name` ringing for `ring_s` seconds as 16-bit little-endian samples; `None` for a name with no notes.
fn draw(name: &str, ring_s: u32) -> Option<Vec<u8>> {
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
    let mut data = Vec::with_capacity(mix.len() * 2);
    for v in mix {
        let sample = (v.clamp(-1.0, 1.0) * f32::from(i16::MAX)).round() as i16;
        data.extend_from_slice(&sample.to_le_bytes());
    }
    Some(data)
}

/// One sound drawn for `MAX_RING_S`: its samples and where each whole ring ends (in samples).
struct Drawn {
    data: Bytes,
    ring_ends: Vec<usize>,
}

/// The sounds there are, as `protocol/rest-alarm-sounds.json` names them (`off` has no notes).
pub const SOUND_NAMES: [&str; 4] = ["chime", "pulse", "bell", "triple_beep"];

/// `name` as one of `SOUND_NAMES` (so a URL never holds the request's own text); `None` for another.
pub fn sound_name(name: &str) -> Option<&'static str> {
    SOUND_NAMES.into_iter().find(|known| *known == name)
}

fn drawn() -> &'static [Drawn; 4] {
    static DRAWN: OnceLock<[Drawn; 4]> = OnceLock::new();
    DRAWN.get_or_init(|| {
        SOUND_NAMES.map(|name| {
            let all = sounds();
            let tones = &all.sounds[name];
            let (period, length) = (all.ring_period_s(tones), Sounds::length_of(tones));
            let data = draw(name, MAX_RING_S).expect("every sound has notes");
            let total = data.len() / 2;
            let rate = f64::from(SAMPLE_RATE);
            let ring_ends = (0..)
                .map(|k| ((f64::from(k) * period + length) * rate).ceil() as usize)
                .take_while(|end| *end <= total)
                .collect();
            Drawn {
                data: Bytes::from(data),
                ring_ends,
            }
        })
    })
}

/// Draws every sound now (the server's start), so no request ever does.
pub fn prepare() {
    drawn();
}

/// How many samples the file of `sound` for `ring_s` seconds holds: up to the end of the last whole ring within
/// `ring_s` (the first ring when none fits).
pub fn served_samples(sound: &'static str, ring_s: u32) -> usize {
    let at = SOUND_NAMES.iter().position(|n| *n == sound).unwrap_or(0);
    let limit = (ring_s.min(MAX_RING_S) * SAMPLE_RATE) as usize;
    let ends = &drawn()[at].ring_ends;
    ends.iter()
        .rev()
        .find(|end| **end <= limit)
        .or(ends.first())
        .copied()
        .unwrap_or(0)
}

/// The file of `sound` for `ring_s` seconds: its RIFF WAVE header and its samples, a slice of the drawn ones (no copy).
pub fn sound_file(sound: &'static str, ring_s: u32) -> (Bytes, Bytes) {
    let at = SOUND_NAMES.iter().position(|n| *n == sound).unwrap_or(0);
    let samples = served_samples(sound, ring_s);
    let data = drawn()[at].data.slice(..samples * 2);
    (Bytes::from(wav_header(data.len() as u32).to_vec()), data)
}

/// A RIFF WAVE header for `data_len` bytes of mono 16-bit samples at `SAMPLE_RATE`.
pub fn wav_header(data_len: u32) -> [u8; 44] {
    let mut out = [0u8; 44];
    let fields: [&[u8]; 13] = [
        b"RIFF",
        &(36 + data_len).to_le_bytes(),
        b"WAVEfmt ",
        &16u32.to_le_bytes(),
        &1u16.to_le_bytes(), // PCM
        &1u16.to_le_bytes(), // mono
        &SAMPLE_RATE.to_le_bytes(),
        &(SAMPLE_RATE * 2).to_le_bytes(),
        &2u16.to_le_bytes(),
        &16u16.to_le_bytes(),
        b"data",
        &data_len.to_le_bytes(),
        &[],
    ];
    let mut at = 0;
    for field in fields {
        out[at..at + field.len()].copy_from_slice(field);
        at += field.len();
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The samples of the file of `name` for `ring_s` seconds.
    fn samples(name: &'static str, ring_s: u32) -> Vec<i16> {
        let (_, data) = sound_file(name, ring_s);
        data.chunks(2)
            .map(|b| i16::from_le_bytes([b[0], b[1]]))
            .collect()
    }

    fn tenths_with_sound(samples: &[i16]) -> Vec<bool> {
        samples
            .chunks(SAMPLE_RATE as usize / 10)
            .map(|c| c.iter().any(|s| s.unsigned_abs() > 300))
            .collect()
    }

    #[test]
    fn every_sound_the_web_offers_has_notes() {
        for name in SOUND_NAMES {
            assert!(
                samples(name, 5).iter().any(|s| s.unsigned_abs() > 1000),
                "{name} is heard"
            );
        }
        assert!(draw("off", 5).is_none());
        assert!(draw("gong", 5).is_none());
    }

    #[test]
    fn a_file_ends_at_its_last_whole_ring() {
        // Pulse: 0.45 s a ring, again every 1.25 s. In 2 s: rings end at 0.45 and 1.7 s.
        let all = sounds();
        assert_eq!(all.ring_period_s(&all.sounds["pulse"]), 1.25);
        assert_eq!(
            served_samples("pulse", 2),
            (1.7 * 44_100.0f64).ceil() as usize
        );
        let heard = tenths_with_sound(&samples("pulse", 2));
        // In tenths: beep, beep, quiet, beep, beep, …, quiet, then again at 1.25 s.
        assert!(
            heard[0] && heard[1] && !heard[2] && heard[3] && heard[4] && !heard[6] && !heard[11]
        );
        assert!(heard[13]);
        // Bell: 2 s a ring, every 2.8 s: 3 s holds one whole ring, 4.8 s two.
        assert_eq!(served_samples("bell", 3), 2 * 44_100);
        assert_eq!(
            served_samples("bell", 5),
            (4.8 * 44_100.0f64).ceil() as usize
        );
        // No whole ring in 1 s: the first ring whole.
        assert_eq!(served_samples("bell", 1), 2 * 44_100);
        // Chime: 1.2 s every 2 s: 10 s holds rings ending at 1.2, 3.2, 5.2, 7.2 and 9.2 s.
        assert_eq!(
            served_samples("chime", 10),
            (9.2 * 44_100.0f64).ceil() as usize
        );
    }

    #[test]
    fn the_loudest_sample_keeps_the_web_gain() {
        // Chime's sine starts at 0.3 of full scale (Web Audio's gain), never clipped.
        let peak = samples("chime", 1)
            .iter()
            .map(|s| s.unsigned_abs())
            .max()
            .unwrap();
        assert!((9_500..=10_000).contains(&peak), "{peak}");
        let beep = samples("triple_beep", 1)
            .iter()
            .map(|s| s.unsigned_abs())
            .max()
            .unwrap();
        assert!((4_500..=5_200).contains(&beep), "{beep}");
    }

    #[test]
    fn wav_header_says_mono_16_bit_44k() {
        let (header, data) = sound_file("chime", 1);
        let len = data.len() as u32;
        assert_eq!(&header[0..4], b"RIFF");
        assert_eq!(
            u32::from_le_bytes(header[4..8].try_into().unwrap()),
            36 + len
        );
        assert_eq!(&header[8..16], b"WAVEfmt ");
        assert_eq!(u16::from_le_bytes(header[22..24].try_into().unwrap()), 1);
        assert_eq!(
            u32::from_le_bytes(header[24..28].try_into().unwrap()),
            44_100
        );
        assert_eq!(&header[36..40], b"data");
        assert_eq!(u32::from_le_bytes(header[40..44].try_into().unwrap()), len);
        assert_eq!(header.len(), 44);
    }

    #[test]
    fn only_the_known_names_are_sounds() {
        assert_eq!(sound_name("bell"), Some("bell"));
        for other in ["off", "Bell", "bell ", "../bell", ""] {
            assert_eq!(sound_name(other), None, "{other:?}");
        }
    }
}
