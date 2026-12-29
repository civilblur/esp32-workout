mod common;
use common::*;
use serde_json::{Value, json};
use workoutd::ids::{SEED_WRITER, seed_id};
use workoutd::protocol::MAX_HOW_BYTES;
use workoutd::slices::records::seed::{ensure_seeded, seed_records};
use workoutd::slices::records::store::*;
use workoutd::store::Store;

const EXERCISES: [(&str, &str); 15] = [
    ("front-squats", "3dc2b587efdd71d81810a42c910d4fd0"),
    ("bench-press", "5c016a58ce1d999617508ed35b900bf6"),
    ("bent-over-rows", "1371fd0d84a7c91a54f3972893e88e57"),
    ("calf-raises", "49e268f12242c80274f4e7106a45c33b"),
    ("biceps-curls", "f85a5714fb28f81b36e8d89512ce4fb2"),
    ("lateral-raises", "86fe1096c274e8ad1cdeb6abccac9a5e"),
    ("sit-ups", "2857d3625818dc8a9d0f65143fe96a03"),
    ("shrugs", "61d200e4085fe9c6063e6270c0f99a9f"),
    ("decline-fly", "31b6e9817a326156cdd5d508dbb82ff5"),
    ("russian-twists", "ce68dd0c262217333f28c5beb9fc3c3e"),
    ("deadlifts", "7f6db4d370618c2a31f406ace3ceb0b4"),
    ("shoulder-press", "e75c82f3c33f217157114e9adbcd6c45"),
    ("decline-press", "0cb82e176f1962bf8738af278916ae50"),
    ("reverse-raises", "afaec42cabf74af1ee1dab56054f608e"),
    ("skull-crushers", "3c4f3e0f8bfe72f5c6bfe113f0676abb"),
];
const ROUTINE_A: &str = "1a09f4c29bea4781fd72169b600ea0cd";
const ROUTINE_B: &str = "6d2f1c399b65dab6321179a97a869753";
const ROTATION: &str = "74d6a05d3fc075f17322ad6a1afd22e9";
const SETTINGS: &str = "e4e53ab7f7349569bc7546f9eccb9f85";
const HANDLE: &str = "fa55a31ece0774cfa4bb0b35f2e83728";
const PLATE_25: &str = "4b6aae042a530bc5ea1185759cfcd939";
const PLATE_05: &str = "428541612856651d83fe18dc85905c1a";
const HA_SETTINGS: &str = "9b136563f5e411d4799922166284d2b5";

fn ex(slug: &str) -> String {
    EXERCISES
        .iter()
        .find(|(s, _)| *s == slug)
        .unwrap()
        .1
        .to_string()
}

fn find(id: &str) -> workoutd::protocol::Record {
    seed_records().into_iter().find(|r| r.id == id).unwrap()
}

fn ids_of(items: &Value) -> Vec<Value> {
    items
        .as_array()
        .unwrap()
        .iter()
        .map(|i| {
            if i.get("variant_block").is_some() {
                json!("variant_block")
            } else {
                json!(i["exercise_id"])
            }
        })
        .collect()
}

#[test]
fn seed_ids_follow_the_rule() {
    let mut all: Vec<(&str, &str, &str)> = EXERCISES
        .iter()
        .map(|(s, i)| ("exercise", *s, *i))
        .collect();
    all.push(("routine", "routine-a", ROUTINE_A));
    all.push(("routine", "routine-b", ROUTINE_B));
    all.push(("rotation", "main", ROTATION));
    all.push(("settings", "main", SETTINGS));
    all.push(("handle", "default", HANDLE));
    all.push(("weight_chip", "2.5", PLATE_25));
    all.push(("weight_chip", "0.5", PLATE_05));
    all.push(("ha_settings", "main", HA_SETTINGS));
    assert_eq!(all.len(), 23);
    let recs = seed_records();
    for (kind, slug, id) in all {
        assert_eq!(seed_id(kind, slug), id, "{kind}/{slug}");
        assert!(
            recs.iter().any(|r| r.id == id && r.kind == kind),
            "{kind}/{slug}"
        );
    }
}

#[test]
fn seed_records_are_fixed_versions() {
    let recs = seed_records();
    assert_eq!(recs.len(), 23);
    for r in &recs {
        assert_eq!(r.writer, SEED_WRITER);
        // The seed revision: the exercises' second version brought `how`.
        let revision = if r.kind == "exercise" { 1 } else { 0 };
        assert_eq!(r.changed_at_ms, revision, "{} {}", r.kind, r.id);
        assert!(!r.approx && !r.hidden);
        assert_eq!(r.seq, None);
    }
    let n = |k: &str| recs.iter().filter(|r| r.kind == k).count();
    assert_eq!(
        (n("exercise"), n("routine"), n("rotation"), n("settings")),
        (15, 2, 1, 1)
    );
    assert_eq!((n("handle"), n("weight_chip"), n("ha_settings")), (1, 2, 1));
}

#[test]
fn equipment_seeds_match_the_device() {
    assert_eq!(
        find(HANDLE).data,
        json!({"name": "Dumbbell handle", "weight_g": 1250, "count": 2, "is_default": true})
    );
    assert_eq!(find(PLATE_25).data, json!({"weight_g": 2500, "count": 4}));
    assert_eq!(find(PLATE_05).data, json!({"weight_g": 500, "count": 8}));
}

#[test]
fn the_home_assistant_settings_seed_has_nothing_chosen() {
    assert_eq!(
        find(HA_SETTINGS).data,
        json!({"media_player": null, "presence_sensor": null, "reference_light": null,
               "reference_max_pct": 70, "notify_action": null, "auto_workout_music": false})
    );
}

#[test]
fn routines_match_the_owner_notes() {
    let vb = json!("variant_block");
    let a = find(ROUTINE_A);
    assert_eq!(a.data["name"], "Routine A");
    assert_eq!(a.data["short"], "A");
    assert_eq!(a.data["type"], "full_body");
    assert_eq!(
        ids_of(&a.data["items"]),
        vec![
            json!(ex("front-squats")),
            json!(ex("bench-press")),
            json!(ex("bent-over-rows")),
            json!(ex("calf-raises")),
            vb.clone()
        ]
    );
    let va: Vec<Vec<Value>> = a.data["variants"]
        .as_array()
        .unwrap()
        .iter()
        .map(ids_of)
        .collect();
    assert_eq!(
        va,
        vec![
            vec![
                json!(ex("biceps-curls")),
                json!(ex("lateral-raises")),
                json!(ex("sit-ups"))
            ],
            vec![
                json!(ex("shrugs")),
                json!(ex("decline-fly")),
                json!(ex("russian-twists"))
            ],
        ]
    );
    let b = find(ROUTINE_B);
    assert_eq!(b.data["short"], "B");
    assert_eq!(
        ids_of(&b.data["items"]),
        vec![
            json!(ex("deadlifts")),
            json!(ex("shoulder-press")),
            vb,
            json!(ex("reverse-raises")),
            json!(ex("calf-raises"))
        ]
    );
    let vbs: Vec<Vec<Value>> = b.data["variants"]
        .as_array()
        .unwrap()
        .iter()
        .map(ids_of)
        .collect();
    assert_eq!(
        vbs,
        vec![
            vec![
                json!(ex("skull-crushers")),
                json!(ex("biceps-curls")),
                json!(ex("russian-twists"))
            ],
            vec![
                json!(ex("decline-press")),
                json!(ex("bent-over-rows")),
                json!(ex("sit-ups"))
            ],
        ]
    );
    let exercise_ids: Vec<String> = EXERCISES.iter().map(|(_, i)| i.to_string()).collect();
    for r in [&a, &b] {
        let items = r.data["items"].as_array().unwrap().iter();
        let variants = r.data["variants"]
            .as_array()
            .unwrap()
            .iter()
            .flat_map(|v| v.as_array().unwrap());
        for i in items.chain(variants) {
            if let Some(e) = i.get("exercise_id") {
                assert!(exercise_ids.contains(&e.as_str().unwrap().to_string()));
                assert_eq!(i["rest_s"], 90);
            }
        }
    }
    assert_eq!(
        find(ROTATION).data["routine_ids"],
        json!([ROUTINE_A, ROUTINE_B])
    );
    assert_eq!(find(SETTINGS).data["weekly_target"], 2);
}

/// An edit of the seeded exercise `bench-press` by writer `W_A`.
fn bench_edit(name: &str, hidden: bool) -> workoutd::protocol::Record {
    let mut r = rec(
        "exercise",
        &ex("bench-press"),
        T0,
        W_A,
        1,
        json!({"name": name}),
    );
    r.hidden = hidden;
    r
}

/// Seeds a file database, applies `edit`, reopens it and seeds again: what the next start does.
fn reseed_after(edit: workoutd::protocol::Record) -> workoutd::protocol::PulledRecord {
    let path = temp_dir().join("w.db");
    {
        let s = Store::open(&path).unwrap();
        let mut c = s.lock();
        assert_eq!(ensure_seeded(&mut c, T0).unwrap(), 23);
        assert_eq!(apply_records(&mut c, &[edit], T0).unwrap(), (1, 0));
    }
    let s = Store::open(&path).unwrap();
    let mut c = s.lock();
    let before = max_change_no(&c).unwrap();
    assert_eq!(ensure_seeded(&mut c, T0 + 1).unwrap(), 0);
    assert_eq!(max_change_no(&c).unwrap(), before);
    assert_eq!(count(&c).unwrap(), 23);
    get(&c, &ex("bench-press")).unwrap().unwrap()
}

#[test]
fn reseeding_keeps_an_edit() {
    let kept = reseed_after(bench_edit("Bench", false));
    assert_eq!(kept.record.data, json!({"name": "Bench"}));
    assert_eq!(kept.record.writer, W_A);
}

#[test]
fn reseeding_resurrects_nothing() {
    assert!(reseed_after(bench_edit("Bench press", true)).record.hidden);
}

#[test]
fn a_new_seed_record_reaches_a_seeded_database() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    // A database an earlier server seeded, before the equipment records existed.
    let older: Vec<_> = seed_records()
        .into_iter()
        .filter(|r| r.kind != "handle" && r.kind != "weight_chip")
        .collect();
    apply_records(&mut c, &older, T0).unwrap();
    c.execute(
        "INSERT OR REPLACE INTO meta (key, value) VALUES ('seeded', '1')",
        [],
    )
    .unwrap();
    assert_eq!(ensure_seeded(&mut c, T0 + 1).unwrap(), 3);
    assert_eq!(count(&c).unwrap(), 23);
    assert!(get(&c, HANDLE).unwrap().is_some());
}

#[tokio::test]
async fn a_new_device_pulls_the_seed() {
    let app = TestApp::new();
    let c = app.state.store.lock();
    let page = changes_since(&c, 0, 500, None).unwrap();
    assert_eq!(page.records.len(), 23);
    assert_eq!(page.next, 23);
    assert!(!page.more);
}

#[test]
fn every_seeded_exercise_says_how_to_do_it() {
    for r in seed_records().iter().filter(|r| r.kind == "exercise") {
        let how = r.data["how"]
            .as_str()
            .unwrap_or_else(|| panic!("{}: no how", r.id));
        // ASCII, so every board font has its characters; within the cap; 3 to 5 numbered steps.
        assert!(how.is_ascii(), "{}", r.id);
        assert!(how.len() <= MAX_HOW_BYTES, "{}: {} bytes", r.id, how.len());
        let steps: Vec<&str> = how.split('\n').collect();
        assert!(
            (3..=5).contains(&steps.len()),
            "{}: {} steps",
            r.id,
            steps.len()
        );
        for (n, step) in steps.iter().enumerate() {
            assert!(
                step.starts_with(&format!("{}. ", n + 1)),
                "{}: {step}",
                r.id
            );
        }
        assert_eq!(r.data["note"], "", "the owner's note stays theirs");
    }
}

/// The seed as an earlier server applied it: the exercises at revision 0, without `how`.
fn revision_zero() -> Vec<workoutd::protocol::Record> {
    seed_records()
        .into_iter()
        .map(|mut r| {
            if r.kind == "exercise" {
                r.changed_at_ms = 0;
                r.data.as_object_mut().unwrap().remove("how");
            }
            r
        })
        .collect()
}

#[test]
fn a_seed_revision_reaches_a_database_seeded_before_it() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    apply_records(&mut c, &revision_zero(), T0).unwrap();
    let before = max_change_no(&c).unwrap();
    assert_eq!(ensure_seeded(&mut c, T0 + 1).unwrap(), 15);
    // Each new version moved the change number, so devices and the web app pull it.
    assert_eq!(max_change_no(&c).unwrap(), before + 15);
    let bench = get(&c, &ex("bench-press")).unwrap().unwrap();
    assert_eq!(bench.record.changed_at_ms, 1);
    assert!(
        bench.record.data["how"]
            .as_str()
            .unwrap()
            .starts_with("1. ")
    );
    // The next start changes nothing.
    assert_eq!(ensure_seeded(&mut c, T0 + 2).unwrap(), 0);
    assert_eq!(max_change_no(&c).unwrap(), before + 15);
}

#[test]
fn a_seed_revision_never_replaces_an_edit_or_a_hide() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    apply_records(&mut c, &revision_zero(), T0).unwrap();
    let mut hide = rec(
        "exercise",
        &ex("shrugs"),
        T0,
        W_A,
        2,
        json!({"name": "Shrugs"}),
    );
    hide.hidden = true;
    apply_records(&mut c, &[bench_edit("Bench", false), hide], T0).unwrap();
    assert_eq!(ensure_seeded(&mut c, T0 + 1).unwrap(), 13);
    let bench = get(&c, &ex("bench-press")).unwrap().unwrap();
    assert_eq!(bench.record.data, json!({"name": "Bench"}));
    let shrugs = get(&c, &ex("shrugs")).unwrap().unwrap();
    assert!(shrugs.record.hidden);
    assert!(shrugs.record.data.get("how").is_none());
}
