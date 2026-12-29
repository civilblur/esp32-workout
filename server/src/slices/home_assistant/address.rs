//! Which addresses the server may reach Home Assistant at. A logged-in web user types the URL and the env login
//! names one, so neither may point the server at itself or at a host-only service: loopback, link-local (the cloud
//! metadata service at 169.254.169.254), unspecified (0.0.0.0/8, ::), multicast and broadcast are refused, IPv4-mapped
//! IPv6 forms of them too. LAN addresses (10/8, 172.16/12, 192.168/16, fc00::/7) and public ones are allowed.
//!
//! A literal address is checked when the URL is normalised (`url.rs`). A name is checked after DNS, and the connection
//! goes only to an address that was checked: reqwest resolves through `CheckedResolver`, and the WebSocket
//! (`ws.rs`) connects itself to what `resolve` returned. A name with any refused address is refused as a whole.

use std::net::{IpAddr, Ipv4Addr, SocketAddr};

/// Which of `is_forbidden`'s addresses are allowed after all: none in production (`AddressPolicy::default()`);
/// loopback only in the tests.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct AddressPolicy {
    allow_loopback: bool,
}

impl AddressPolicy {
    /// Tests only (`HaState::allowing_loopback_for_tests`): the fake Home Assistant listens on 127.0.0.1. Allows
    /// loopback and nothing else of the refused list. No setting or env var leads here.
    #[doc(hidden)]
    pub fn loopback_for_tests() -> AddressPolicy {
        AddressPolicy {
            allow_loopback: true,
        }
    }

    pub fn allows(self, ip: IpAddr) -> bool {
        let ip = ip.to_canonical();
        (self.allow_loopback && ip.is_loopback()) || !is_forbidden(ip)
    }
}

/// True for an address Home Assistant can never be at: loopback, link-local, unspecified, multicast, broadcast
/// (IPv4-mapped IPv6 forms are read as their IPv4 address). Also every IPv4-compatible address (`::/96`, deprecated,
/// which some stacks still route to IPv4) and a NAT64 one (`64:ff9b::/96`) whose IPv4 address is refused.
pub fn is_forbidden(ip: IpAddr) -> bool {
    match ip.to_canonical() {
        IpAddr::V4(v4) => {
            v4.is_loopback()
                || v4.is_link_local()
                // 0.0.0.0/8, "this network": 0.0.0.0 reaches the host itself on Linux and macOS.
                || v4.octets()[0] == 0
                || v4.is_multicast()
                || v4.is_broadcast()
        }
        IpAddr::V6(v6) => {
            v6.is_loopback()
                || v6.is_unspecified()
                || v6.is_multicast()
                // fe80::/10
                || (v6.segments()[0] & 0xffc0) == 0xfe80
                // ::/96, IPv4-compatible (`::7f00:1`)
                || v6.segments()[..6] == [0; 6]
                // 64:ff9b::/96, NAT64, by the IPv4 address in its last 32 bits
                || (v6.segments()[..6] == [0x64, 0xff9b, 0, 0, 0, 0]
                    && is_forbidden(IpAddr::V4(Ipv4Addr::from_bits(v6.to_bits() as u32))))
        }
    }
}

/// The host of `url` when it is a literal address (the URL parser has already read forms such as `127.1` or
/// `[::ffff:127.0.0.1]`); `None` for a name.
pub fn literal_ip(url: &reqwest::Url) -> Option<IpAddr> {
    let host = url.host_str()?;
    host.strip_prefix('[')
        .and_then(|h| h.strip_suffix(']'))
        .unwrap_or(host)
        .parse()
        .ok()
}

/// A request refused because its host is, or resolves to, a refused address. Its text never names the address.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct AddressNotAllowed;

impl std::fmt::Display for AddressNotAllowed {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("address not allowed")
    }
}

impl std::error::Error for AddressNotAllowed {}

/// True when `AddressNotAllowed` is anywhere in `e`'s source chain (reqwest wraps the resolver's error).
pub fn is_not_allowed(e: &(dyn std::error::Error + 'static)) -> bool {
    let mut source = Some(e);
    while let Some(err) = source {
        if err.is::<AddressNotAllowed>() {
            return true;
        }
        source = err.source();
    }
    false
}

/// Why `resolve` gave no addresses.
#[derive(Debug)]
pub enum ResolveError {
    NotAllowed,
    /// DNS failed or gave nothing.
    Failed(std::io::Error),
}

/// Resolves `host` (a name, not a literal address) to the addresses to connect to, with `port`; refused as a whole
/// when any of them is refused.
pub async fn resolve(
    host: &str,
    port: u16,
    policy: AddressPolicy,
) -> Result<Vec<SocketAddr>, ResolveError> {
    let addrs: Vec<SocketAddr> = tokio::net::lookup_host((host, port))
        .await
        .map_err(ResolveError::Failed)?
        .collect();
    if addrs.is_empty() {
        return Err(ResolveError::Failed(std::io::Error::new(
            std::io::ErrorKind::NotFound,
            "no address",
        )));
    }
    if addrs.iter().any(|a| !policy.allows(a.ip())) {
        return Err(ResolveError::NotAllowed);
    }
    Ok(addrs)
}

/// reqwest's DNS resolver for every Home Assistant request (`login::http_client`): `resolve`, so a request goes only
/// to a checked address. A refused name fails the request with `AddressNotAllowed` in its source chain.
pub struct CheckedResolver {
    policy: AddressPolicy,
}

impl CheckedResolver {
    pub fn new(policy: AddressPolicy) -> CheckedResolver {
        CheckedResolver { policy }
    }
}

impl reqwest::dns::Resolve for CheckedResolver {
    fn resolve(&self, name: reqwest::dns::Name) -> reqwest::dns::Resolving {
        let (host, policy) = (name.as_str().to_owned(), self.policy);
        Box::pin(async move {
            // Port 0: reqwest puts the URL's port in.
            match resolve(&host, 0, policy).await {
                Ok(addrs) => Ok(Box::new(addrs.into_iter()) as reqwest::dns::Addrs),
                Err(ResolveError::NotAllowed) => {
                    Err(Box::new(AddressNotAllowed) as Box<dyn std::error::Error + Send + Sync>)
                }
                Err(ResolveError::Failed(e)) => Err(e.into()),
            }
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn ip(s: &str) -> IpAddr {
        s.parse().unwrap()
    }

    const FORBIDDEN: [&str; 16] = [
        "127.0.0.1",
        "127.255.0.9",
        "169.254.169.254",
        "169.254.0.1",
        "0.0.0.0",
        "224.0.0.251",
        "239.255.255.250",
        "255.255.255.255",
        "::1",
        "::",
        "ff02::1",
        "ff0e::fb",
        "fe80::1",
        "febf::1",
        "::ffff:127.0.0.1",
        "::ffff:169.254.169.254",
    ];

    const ALLOWED: [&str; 8] = [
        "192.168.1.20",
        "10.0.0.5",
        "172.16.0.1",
        "172.31.255.254",
        "fc00::1",
        "fd12:3456::20",
        "93.184.216.34",
        "2606:4700::1111",
    ];

    #[test]
    fn refused_classes() {
        for s in FORBIDDEN {
            assert!(is_forbidden(ip(s)), "{s}");
            assert!(!AddressPolicy::default().allows(ip(s)), "{s}");
        }
        // IPv4-mapped forms of the rest of the list.
        for s in [
            "::ffff:0.0.0.0",
            "::ffff:224.0.0.1",
            "::ffff:255.255.255.255",
        ] {
            assert!(is_forbidden(ip(s)), "{s}");
        }
    }

    #[test]
    fn ipv4_compatible_and_nat64_forms_are_refused() {
        // IPv4-compatible (::/96, deprecated): refused whatever it embeds.
        for s in [
            "::7f00:1",
            "::127.0.0.1",
            "::a9fe:a9fe",
            "::c0a8:114",
            "::2",
        ] {
            assert!(is_forbidden(ip(s)), "{s}");
        }
        // NAT64 (64:ff9b::/96): refused when the IPv4 address it embeds is.
        for s in [
            "64:ff9b::7f00:1",
            "64:ff9b::169.254.169.254",
            "64:ff9b::",
            "64:ff9b::e000:1",
            "64:ff9b::ffff:ffff",
        ] {
            assert!(is_forbidden(ip(s)), "{s}");
            // Not loopback to this host: the test escape doesn't open it.
            assert!(!AddressPolicy::loopback_for_tests().allows(ip(s)), "{s}");
        }
        for s in ["64:ff9b::c0a8:114", "64:ff9b::93.184.216.34"] {
            assert!(!is_forbidden(ip(s)), "{s}");
        }
    }

    #[test]
    fn lan_and_public_are_allowed() {
        for s in ALLOWED.into_iter().chain(["::ffff:192.168.1.20"]) {
            assert!(!is_forbidden(ip(s)), "{s}");
            assert!(AddressPolicy::default().allows(ip(s)), "{s}");
        }
    }

    #[test]
    fn the_test_escape_allows_loopback_only() {
        let tests = AddressPolicy::loopback_for_tests();
        for s in ["127.0.0.1", "::1", "::ffff:127.0.0.1"] {
            assert!(tests.allows(ip(s)), "{s}");
        }
        for s in FORBIDDEN
            .into_iter()
            .filter(|s| !ip(s).to_canonical().is_loopback())
        {
            assert!(!tests.allows(ip(s)), "{s}");
        }
        for s in ALLOWED {
            assert!(tests.allows(ip(s)), "{s}");
        }
    }

    #[tokio::test]
    async fn a_name_resolving_to_loopback_is_refused() {
        assert!(matches!(
            resolve("localhost", 8123, AddressPolicy::default()).await,
            Err(ResolveError::NotAllowed)
        ));
        let addrs = resolve("localhost", 8123, AddressPolicy::loopback_for_tests())
            .await
            .unwrap();
        assert!(
            addrs
                .iter()
                .all(|a| a.ip().is_loopback() && a.port() == 8123)
        );
    }

    #[tokio::test]
    async fn the_http_client_resolves_through_the_check() {
        let client = crate::slices::home_assistant::login::http_client(AddressPolicy::default());
        // Nothing listens there; the refusal comes before any connect.
        let e = client
            .get("http://localhost:9/api/states")
            .send()
            .await
            .unwrap_err();
        assert!(is_not_allowed(&e), "{e:?}");
    }
}
