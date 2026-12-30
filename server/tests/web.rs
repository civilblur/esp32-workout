mod common;
use axum::http::header;
use axum::response::Response;
use common::{Auth, TestApp};
use http_body_util::BodyExt;
use rust_embed::RustEmbed;
use serde_json::{Value, json};
use workoutd::api::web::serve_embedded;

#[derive(RustEmbed)]
#[folder = "tests/fixtures/web/"]
struct Fixture;

/// Ruling W15, verbatim.
const CSP: &str = "default-src 'self'; img-src 'self' data: blob:; media-src 'self' data: blob:; \
style-src 'self' 'unsafe-inline'; font-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; \
base-uri 'self'; form-action 'self'";

fn serve(path: &str) -> Response {
    serve_embedded::<Fixture>(path).expect("the fixture has an index.html")
}

fn head(r: &Response, name: header::HeaderName) -> &str {
    r.headers().get(&name).map_or("", |v| v.to_str().unwrap())
}

async fn body(r: Response) -> String {
    let bytes = r.into_body().collect().await.unwrap().to_bytes();
    String::from_utf8(bytes.to_vec()).unwrap()
}

#[tokio::test]
async fn assets_are_served_with_their_type_and_cached_for_good() {
    let r = serve("assets/app-abc123.js");
    assert_eq!(r.status(), 200);
    assert_eq!(head(&r, header::CONTENT_TYPE), "text/javascript");
    assert_eq!(
        head(&r, header::CACHE_CONTROL),
        "public, max-age=31536000, immutable"
    );
    assert_eq!(head(&r, header::X_CONTENT_TYPE_OPTIONS), "nosniff");
    assert_eq!(head(&r, header::REFERRER_POLICY), "same-origin");
    assert_eq!(body(r).await, "console.log('fixture');\n");
}

#[tokio::test]
async fn index_is_served_for_app_paths() {
    for path in ["", "/", "index.html", "routines/abc", "/a/b"] {
        let r = serve(path);
        assert_eq!(r.status(), 200, "{path}");
        assert_eq!(head(&r, header::CONTENT_TYPE), "text/html", "{path}");
        assert_eq!(head(&r, header::CACHE_CONTROL), "no-cache", "{path}");
        let html = body(r).await;
        assert!(html.contains("<div id=\"root\">"), "{path}");
        let version = format!("fixture {}", env!("CARGO_PKG_VERSION"));
        assert!(html.contains(&version), "{path}");
    }
}

#[tokio::test]
async fn missing_asset_is_a_json_404() {
    for path in [
        "assets/nope.js",
        "assets/nope",
        "favicon.png",
        "../../../Cargo.toml",
    ] {
        let r = serve(path);
        assert_eq!(r.status(), 404, "{path}");
        let json: Value = serde_json::from_str(&body(r).await).unwrap();
        assert_eq!(json["error"], "not_found", "{path}");
    }
}

#[tokio::test]
async fn pages_carry_security_headers() {
    for path in ["", "stats"] {
        let r = serve(path);
        assert_eq!(head(&r, header::CONTENT_SECURITY_POLICY), CSP);
        assert_eq!(head(&r, header::X_CONTENT_TYPE_OPTIONS), "nosniff");
        assert_eq!(head(&r, header::REFERRER_POLICY), "same-origin");
    }
}

/// The router serves `web/dist` when it was built and the placeholder otherwise; both hold for either.
#[tokio::test]
async fn api_paths_never_fall_back_to_the_page() {
    let app = TestApp::new();
    for (method, path, payload) in [
        ("GET", "/api/nope", None),
        ("GET", "/api", None),
        ("POST", "/routines", Some(json!({}))),
    ] {
        let r = app.call(method, path, payload, &Auth::None).await;
        assert_eq!(
            (r.status, r.json["error"].as_str()),
            (404, Some("not_found")),
            "{method} {path}"
        );
    }
    let r = app.call("GET", "/", None, &Auth::None).await;
    assert_eq!(r.status, 200);
    assert_eq!(r.headers["content-type"], "text/html");
    assert_eq!(r.headers["content-security-policy"], CSP);
}

#[tokio::test]
async fn well_known_paths_are_json_404() {
    let app = TestApp::new();
    for path in [
        "/.well-known/oauth-protected-resource",
        "/.well-known/oauth-protected-resource/mcp",
        "/.well-known/oauth-authorization-server",
        "/.well-known/openid-configuration",
    ] {
        let r = app.call("GET", path, None, &Auth::None).await;
        assert_eq!(r.status, 404, "{path}: {}", r.text);
        assert!(
            r.headers["content-type"]
                .to_str()
                .unwrap()
                .starts_with("application/json"),
            "{path}"
        );
        assert_eq!(r.json["error"], "not_found", "{path}");
    }
}
