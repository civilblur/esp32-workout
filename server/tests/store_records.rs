mod common;
use common::*;
use serde_json::json;
use workoutd::slices::records::store::*;
use workoutd::store::Store;

fn three(writer: &str) -> workoutd::protocol::PushRequest {
    batch(
        writer,
        (1..=3)
            .map(|n| rec("set", &hex_id(n), T0, writer, n as i64, json!({"n": n})))
            .collect(),
    )
}

#[test]
fn new_records_get_increasing_change_numbers() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let o = apply_batch(&mut c, &three(W_A), T0).unwrap();
    assert_eq!((o.stored, o.kept, o.future, o.acked_seq), (3, 0, 0, 3));
    for n in 1..=3u32 {
        let r = get(&c, &hex_id(n)).unwrap().unwrap();
        assert_eq!(r.change_no, n as i64);
    }
    let received: i64 = c
        .query_row("SELECT MIN(received_at_ms) FROM records", [], |r| r.get(0))
        .unwrap();
    assert_eq!(received, T0);
}

#[test]
fn later_change_replaces_and_bumps() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let x = hex_id(1);
    apply_batch(
        &mut c,
        &batch(W_A, vec![rec("set", &x, T0, W_A, 1, json!({"v": 1}))]),
        T0,
    )
    .unwrap();
    let o = apply_batch(
        &mut c,
        &batch(W_B, vec![rec("set", &x, T0 + 1, W_B, 1, json!({"v": 2}))]),
        T0,
    )
    .unwrap();
    assert_eq!(o.stored, 1);
    let r = get(&c, &x).unwrap().unwrap();
    assert_eq!(r.record.writer, W_B);
    assert_eq!(r.record.data, json!({"v": 2}));
    assert_eq!(r.change_no, 2);
}

#[test]
fn losing_change_is_kept_and_not_bumped() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let x = hex_id(1);
    apply_batch(
        &mut c,
        &batch(W_A, vec![rec("set", &x, T0 + 5, W_A, 1, json!({"v": 1}))]),
        T0,
    )
    .unwrap();
    let o = apply_batch(
        &mut c,
        &batch(W_B, vec![rec("set", &x, T0 + 1, W_B, 1, json!({"v": 2}))]),
        T0,
    )
    .unwrap();
    assert_eq!((o.stored, o.kept), (0, 1));
    let r = get(&c, &x).unwrap().unwrap();
    assert_eq!(r.change_no, 1);
    assert_eq!(r.record.data, json!({"v": 1}));
}

#[test]
fn identical_resend_is_kept_without_bump() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let b = three(W_A);
    apply_batch(&mut c, &b, T0).unwrap();
    let (m, n) = (max_change_no(&c).unwrap(), count(&c).unwrap());
    let o = apply_batch(&mut c, &b, T0 + 1000).unwrap();
    assert_eq!((o.stored, o.kept, o.acked_seq), (0, 3, 3));
    assert_eq!(max_change_no(&c).unwrap(), m);
    assert_eq!(count(&c).unwrap(), n);
    // a resend does not rewrite received_at_ms either
    let min: i64 = c
        .query_row("SELECT MAX(received_at_ms) FROM records", [], |r| r.get(0))
        .unwrap();
    assert_eq!(min, T0);
}

#[test]
fn hiding_is_a_change() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let x = hex_id(1);
    apply_batch(
        &mut c,
        &batch(W_A, vec![rec("exercise", &x, T0, W_A, 1, json!({}))]),
        T0,
    )
    .unwrap();
    let mut h = rec("exercise", &x, T0 + 1, W_A, 2, json!({}));
    h.hidden = true;
    let o = apply_batch(&mut c, &batch(W_A, vec![h]), T0).unwrap();
    assert_eq!(o.stored, 1);
    let r = get(&c, &x).unwrap().unwrap();
    assert!(r.record.hidden);
    assert_eq!(r.change_no, 2);
}

#[test]
fn future_records_are_counted() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let o = apply_batch(
        &mut c,
        &batch(
            W_A,
            vec![rec("set", &hex_id(1), T0 + 300_001, W_A, 1, json!({}))],
        ),
        T0,
    )
    .unwrap();
    assert_eq!(o.future, 1);
    assert_eq!(
        get(&c, &hex_id(1)).unwrap().unwrap().record.changed_at_ms,
        T0 + 300_001
    );
    let o = apply_batch(
        &mut c,
        &batch(
            W_A,
            vec![rec("set", &hex_id(2), T0 + 300_000, W_A, 2, json!({}))],
        ),
        T0,
    )
    .unwrap();
    assert_eq!(o.future, 0);
}

#[test]
fn paging_never_skips_a_change() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let recs = (1..=5)
        .map(|n| rec("set", &hex_id(n), T0, W_A, n as i64, json!({})))
        .collect();
    apply_batch(&mut c, &batch(W_A, recs), T0).unwrap();
    let nos = |p: &ChangesPage| p.records.iter().map(|r| r.change_no).collect::<Vec<_>>();
    let p = changes_since(&c, 0, 2, None).unwrap();
    assert_eq!((nos(&p), p.next, p.more), (vec![1, 2], 2, true));
    apply_batch(
        &mut c,
        &batch(
            W_A,
            vec![rec("set", &hex_id(1), T0 + 1, W_A, 6, json!({"x": 1}))],
        ),
        T0,
    )
    .unwrap();
    let p = changes_since(&c, 2, 2, None).unwrap();
    assert_eq!((nos(&p), p.next, p.more), (vec![3, 4], 4, true));
    let p = changes_since(&c, 4, 2, None).unwrap();
    assert_eq!((nos(&p), p.next, p.more), (vec![5, 6], 6, false));
    assert_eq!(p.records[1].record.id, hex_id(1));
    let p = changes_since(&c, 6, 2, None).unwrap();
    assert_eq!((nos(&p), p.next, p.more), (vec![], 6, false));
}

#[test]
fn exclude_writer_still_advances_next() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let recs: Vec<_> = (1..=3)
        .map(|n| rec("set", &hex_id(n), T0, W_A, n as i64, json!({})))
        .collect();
    apply_batch(&mut c, &batch(W_A, recs), T0).unwrap();
    apply_batch(
        &mut c,
        &batch(W_B, vec![rec("set", &hex_id(4), T0, W_B, 1, json!({}))]),
        T0,
    )
    .unwrap();
    let p = changes_since(&c, 0, 10, Some(W_A)).unwrap();
    assert_eq!(
        p.records.iter().map(|r| r.change_no).collect::<Vec<_>>(),
        vec![4]
    );
    assert_eq!((p.next, p.more), (4, false));
    let p = changes_since(&c, 0, 2, Some(W_A)).unwrap();
    assert!(p.records.is_empty());
    assert_eq!((p.next, p.more), (2, true));
}

#[test]
fn two_versions_in_one_batch_apply_in_order() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let x = hex_id(1);
    let b = batch(
        W_A,
        vec![
            rec("set", &x, T0, W_A, 1, json!({"v": 1})),
            rec("set", &x, T0 + 1, W_A, 2, json!({"v": 2})),
        ],
    );
    let o = apply_batch(&mut c, &b, T0).unwrap();
    assert_eq!((o.stored, o.acked_seq), (2, 2));
    let r = get(&c, &x).unwrap().unwrap();
    assert_eq!((r.record.data, r.change_no), (json!({"v": 2}), 2));
    assert_eq!(max_change_no(&c).unwrap(), 2);
}

#[test]
fn pulled_records_carry_change_no_not_seq() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    apply_batch(&mut c, &three(W_A), T0).unwrap();
    let p = changes_since(&c, 0, 10, None).unwrap();
    let v = serde_json::to_value(&p.records[0]).unwrap();
    assert!(v.get("change_no").is_some());
    assert!(v.get("seq").is_none());
}

#[test]
fn a_failing_record_rolls_the_whole_batch_back() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    // A batch that the database refuses midway: force it with a trigger on one id.
    c.execute_batch(
        "CREATE TRIGGER boom BEFORE INSERT ON records WHEN NEW.id = '00000000000000000000000000000003' \
         BEGIN SELECT RAISE(ABORT, 'boom'); END;",
    )
    .unwrap();
    assert!(apply_batch(&mut c, &three(W_A), T0).is_err());
    assert_eq!(count(&c).unwrap(), 0);
    assert_eq!(max_change_no(&c).unwrap(), 0);
    c.execute_batch("DROP TRIGGER boom").unwrap();
    // the same batch now applies cleanly, change numbers start at 1
    let o = apply_batch(&mut c, &three(W_A), T0).unwrap();
    assert_eq!(o.stored, 3);
    assert_eq!(max_change_no(&c).unwrap(), 3);
}

#[test]
fn all_of_kind_includes_hidden() {
    let s = Store::open_in_memory().unwrap();
    let mut c = s.lock();
    let mut h = rec("exercise", &hex_id(1), T0, W_A, 1, json!({}));
    h.hidden = true;
    let o = rec("exercise", &hex_id(2), T0, W_A, 2, json!({}));
    let other = rec("set", &hex_id(3), T0, W_A, 3, json!({}));
    apply_batch(&mut c, &batch(W_A, vec![h, o, other]), T0).unwrap();
    assert_eq!(all_of_kind(&c, "exercise").unwrap().len(), 2);
}
