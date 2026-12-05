//! Minimal C ABI over three HTTP engines with one shared, domain-aware cookie jar:
//!   wreq          - browser impersonation, 130 emulation profiles (in-process)
//!   libcurl       - plain system curl, no fingerprint (in-process)
//!   rust-curl-impersonate - BoringSSL curl-impersonate rewrite (dlopen'd .so)
//! Build: cargo build --release  ->  libisekai_req.so + isekai_req.h (this dir)

use std::ffi::{c_char, c_int, c_longlong, c_void, CStr, CString};
use std::ptr;
use std::cell::RefCell;
use std::collections::HashMap;
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant};

// ---------------------------------------------------------------------------
// Leveled logging: ISEKAI_LOG=off|error|warn|info|debug|trace (default warn),
// overridable at runtime with isekai_set_log_level(). Writes one line per event
// to stderr under a mutex so concurrent threads cannot interleave, or forwards
// it to a host sink (isekai_set_log_sink) such as spdlog.
// ---------------------------------------------------------------------------
use std::io::Write as _;
use std::sync::atomic::{AtomicU8, Ordering};

pub const LOG_OFF: u8 = 0;
pub const LOG_ERROR: u8 = 1;
pub const LOG_WARN: u8 = 2;
pub const LOG_INFO: u8 = 3;
pub const LOG_DEBUG: u8 = 4;
pub const LOG_TRACE: u8 = 5;

const LOG_UNINIT: u8 = u8::MAX;
static LOG_LEVEL: AtomicU8 = AtomicU8::new(LOG_UNINIT);
static LOG_START: OnceLock<Instant> = OnceLock::new();
static LOG_LOCK: Mutex<()> = Mutex::new(());

fn level_from_env() -> u8 {
    match std::env::var("ISEKAI_LOG").unwrap_or_default().trim().to_ascii_lowercase().as_str() {
        "off" | "0" => LOG_OFF,
        "error" | "1" => LOG_ERROR,
        "warn" | "warning" | "2" => LOG_WARN,
        "info" | "3" => LOG_INFO,
        "debug" | "4" => LOG_DEBUG,
        "trace" | "5" => LOG_TRACE,
        _ => LOG_WARN,
    }
}

fn log_level() -> u8 {
    let v = LOG_LEVEL.load(Ordering::Relaxed);
    if v != LOG_UNINIT {
        return v;
    }
    let l = level_from_env();
    LOG_LEVEL.store(l, Ordering::Relaxed);
    l
}

fn log_emit(level: u8, args: std::fmt::Arguments) {
    if level > log_level() {
        return;
    }
    let msg = format!("{args}");
    // Read the sink before taking LOG_LOCK: isekai_set_log_sink() logs too, and
    // calling it while holding the lock would deadlock.
    let sink = LOG_SINK
        .lock()
        .unwrap_or_else(|e| e.into_inner())
        .as_ref()
        .map(|s| (s.f, s.user));
    let _g = LOG_LOCK.lock().unwrap_or_else(|e| e.into_inner());
    if let Some((f, user)) = sink {
        // Host logger (spdlog, ...) adds its own timestamp/level prefix, so the
        // line carries only the message. Interior NULs would truncate a C string.
        let clean = msg.replace('\0', "<NUL>");
        if let Ok(c) = CString::new(clean) {
            unsafe { f(level as c_int, c.as_ptr(), user as *mut c_void) };
        }
        return;
    }
    let ms = LOG_START.get_or_init(Instant::now).elapsed().as_millis();
    let tag = match level {
        LOG_ERROR => "ERROR",
        LOG_WARN => "WARN",
        LOG_INFO => "INFO",
        LOG_DEBUG => "DEBUG",
        _ => "TRACE",
    };
    let line = format!("[{ms:>7}ms] isekai {tag:<5} {msg}\n");
    let _ = std::io::stderr().write_all(line.as_bytes());
}

/// Host log callback: level is ISEKAI_LOG_*, line is the message without the
/// stderr prefix ("[ms] isekai INFO"). Called under the emit lock, so it must
/// not call back into isekai_* logging (deadlock) and should be fast.
pub type LogSinkFn = Option<unsafe extern "C" fn(c_int, *const c_char, *mut c_void)>;

struct Sink {
    f: unsafe extern "C" fn(c_int, *const c_char, *mut c_void),
    user: usize, // *mut c_void as usize: keeps the static Send
}
static LOG_SINK: Mutex<Option<Sink>> = Mutex::new(None);

/// Route every log line to a host logger instead of stderr. NULL fn = back to
/// stderr. Attach after setting the level; lines already emitted are not replayed.
#[no_mangle]
pub extern "C" fn isekai_set_log_sink(f: LogSinkFn, user: *mut c_void) {
    let attached = f.is_some();
    {
        let mut g = LOG_SINK.lock().unwrap_or_else(|e| e.into_inner());
        *g = f.map(|f| Sink { f, user: user as usize });
    }
    logx!(LOG_INFO, "log sink {}", if attached { "attached" } else { "detached (stderr)" });
}

macro_rules! logx {
    ($lvl:expr, $($t:tt)*) => {
        if $lvl <= $crate::log_level() { $crate::log_emit($lvl, format_args!($($t)*)) }
    };
}
// so child modules can reach it as crate::logx! (macro_rules is textual scope)
pub(crate) use logx;

mod rci;

thread_local! {
    static LAST_ERROR: RefCell<String> = const { RefCell::new(String::new()) };
}

// ponytail: ONE runtime shared by all clients; Runtime::new() per client spawned
// N*threads. Upgrade only if a caller needs per-client runtime knobs.
static RUNTIME: OnceLock<Runtime> = OnceLock::new();
fn rt() -> &'static Runtime { RUNTIME.get_or_init(|| Runtime::new().expect("tokio runtime")) }

use curl::easy::List;
use rmpv::Value as Mv;
use serde_json::json;
use wreq::redirect::Policy;
use wreq_util::Profile;

// no tokio dep: wreq's async can be driven by its own runtime handle.
// ponytail: we still need a runtime; use tokio minimal rt via wreq's re-export if any.
// Actually simplest: pull tokio rt only.
use tokio::runtime::Runtime;

pub struct IsekaiClient {
    engine: Engine,
    jar: Arc<wreq::cookie::Jar>,
    // (origin URL, raw Set-Cookie line) for durable restore; last write wins
    origins: Arc<Mutex<HashMap<String, String>>>,
}

enum Engine {
    Wreq(wreq::Client),
    Rci(rci::Client),
    /// Stateless transport: the handle only carries the shared jar + origins.
    Curl,
}

impl Engine {
    fn name(&self) -> &'static str {
        match self {
            Engine::Wreq(_) => "wreq",
            Engine::Rci(_) => "rci",
            Engine::Curl => "curl",
        }
    }
}

/// Engine-independent response, shared by all three transports.
struct Sent {
    status: c_longlong,
    url: String,
    headers: serde_json::Map<String, serde_json::Value>,
    set_cookie: Vec<String>,
    body: Vec<u8>,
}

fn set_err(e: String) {
    // Single choke point: every failure path in this file ends up here, so the
    // ERROR level needs no per-call-site logging. Empty = clearing, not an error.
    if !e.is_empty() {
        logx!(LOG_ERROR, "{e}");
    }
    LAST_ERROR.with(|g| *g.borrow_mut() = e);
}

fn set_err_code(e: &str) -> c_int {
    set_err(e.to_string());
    -1
}

fn take_err() -> *mut c_char {
    LAST_ERROR.with(|g| str_to_c(g.borrow().as_str()))
}

fn str_to_c(s: &str) -> *mut c_char {
    // NUL inside a Rust string cannot be produced by C callers' payloads we accept;
    // interior NULs fall back to an empty string rather than aborting (CString::new panics).
    CString::new(s.replace('\0', "")).unwrap().into_raw()
}

/// Raw bytes as a NUL-terminated buffer: body_len tells the caller the real
/// length (interior NULs are preserved). Free with isekai_free_bytes(ptr, len+1).
fn bytes_to_c(bytes: &[u8]) -> *mut c_char {
    let mut buf = Vec::with_capacity(bytes.len() + 1);
    buf.extend_from_slice(bytes);
    buf.push(0);
    Box::into_raw(buf.into_boxed_slice()) as *mut c_char
}

fn rstr<'a>(p: *const c_char) -> String {
    if p.is_null() {
        return String::new();
    }
    unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
}

fn parse_profile(name: &str) -> Option<Profile> {
    let want = norm(name);
    Profile::VARIANTS
        .iter()
        .find(|p| norm(&format!("{p:?}")) == want)
        .copied()
}

/// Spelling-insensitive key: "Chrome 131", "chrome-131", "chrome_131" and
/// "CHROME131" all collapse to "chrome131".
fn norm(s: &str) -> String {
    s.chars()
        .filter(|c| c.is_ascii_alphanumeric())
        .map(|c| c.to_ascii_lowercase())
        .collect()
}

/// Engine 1's canonical names (what isekai_profiles() lists).
fn wreq_names() -> Vec<String> {
    Profile::VARIANTS
        .iter()
        .map(|p| {
            let d = format!("{p:?}");
            let mut out = String::new();
            for (i, ch) in d.chars().enumerate() {
                if ch.is_ascii_uppercase() {
                    if i != 0 {
                        out.push('_');
                    }
                    out.push(ch.to_ascii_lowercase());
                } else {
                    out.push(ch);
                }
            }
            out
        })
        .collect()
}

fn rci_names() -> Result<Vec<String>, String> {
    let j = rci::profiles()?;
    serde_json::from_str::<Vec<String>>(&j).map_err(|e| format!("bad engine-3 profile list: {e}"))
}

fn lcp(a: &str, b: &str) -> usize {
    a.chars().zip(b.chars()).take_while(|(x, y)| x == y).count()
}

/// Up to 6 names sharing a decent prefix, best first: "chrome150, chrome170".
fn suggest(want: &str, names: &[String]) -> String {
    let mut v: Vec<(usize, &str)> = names
        .iter()
        .map(|n| (lcp(want, &norm(n)), n.as_str()))
        .filter(|(score, _)| *score >= 3.min(want.len()))
        .collect();
    v.sort_by(|a, b| b.0.cmp(&a.0).then(a.1.cmp(b.1)));
    v.dedup_by(|a, b| a.1 == b.1);
    if v.is_empty() {
        return "no similar name available".into();
    }
    v.iter().take(6).map(|(_, n)| *n).collect::<Vec<_>>().join(", ")
}

/// Canonical name in `names` for any spelling, or Err with close matches.
fn find_norm(name: &str, names: &[String]) -> Result<String, String> {
    let want = norm(name);
    if want.is_empty() {
        return Err("profile name is empty".into());
    }
    names
        .iter()
        .find(|n| norm(n) == want)
        .cloned()
        .ok_or_else(|| format!("closest: {}", suggest(&want, names)))
}

/// Canonical spelling of a profile name for one engine, so callers on the C/C++
/// side never have to guess underscore/case/version formatting.
/// engine: 1 (or 0) = wreq, 3 = rust-curl-impersonate. Engine 2 has no profiles.
/// Returns an allocated canonical name, or NULL + isekai_last_error() with the
/// close matches available in that engine.
#[no_mangle]
pub extern "C" fn isekai_profile_canonical(name: *const c_char, engine: c_int) -> *mut c_char {
    set_err(String::new());
    let raw = rstr(name);
    let (names, label) = match engine {
        0 | 1 => (wreq_names(), "engine 1 (wreq)"),
        3 => match rci_names() {
            Ok(n) => (n, "engine 3 (rci)"),
            Err(e) => {
                set_err(e);
                return ptr::null_mut();
            }
        },
        _ => {
            set_err(format!(
                "unknown engine {engine}: use 1 (wreq) or 3 (rci); engine 2 (curl) has no profiles"
            ));
            return ptr::null_mut();
        }
    };
    match find_norm(&raw, &names) {
        Ok(canonical) => {
            logx!(LOG_DEBUG, "profile {raw:?} -> {canonical} [{label}]");
            str_to_c(&canonical)
        }
        Err(hint) => {
            set_err(format!("profile {raw:?} not available in {label}; {hint}"));
            ptr::null_mut()
        }
    }
}

/// Per-request overrides. NULL = client defaults (30s total timeout, no proxy).
#[repr(C)]
pub struct IsekaiOpts {
    pub proxy: *const c_char,   // e.g. "http://127.0.0.1:8080" or "socks5://..." (NULL = none)
    pub timeout_ms: c_longlong, // total request timeout; 0 = 30s default
    pub connect_timeout_ms: c_longlong, // connect timeout; 0 = wreq default (curl: 30s)
}

fn opt_str(p: *const c_char) -> Option<String> {
    if p.is_null() { None } else { Some(rstr(p)).filter(|s| !s.is_empty()) }
}

fn opt_ms(v: c_longlong, default: Duration) -> Duration {
    if v > 0 { Duration::from_millis(v as u64) } else { default }
}

/// Response payload returned by isekai_request; free with isekai_free.
#[repr(C)]
pub struct IsekaiResponse {
    pub status: c_longlong,      // HTTP status code
    pub body: *mut c_char,       // response body (decompressed); free with isekai_free_bytes(body, body_len+1)
    pub body_len: usize,        // real byte length (may include interior NULs)
    pub headers: *mut c_char,    // JSON object {name: value} (last value wins)
    pub set_cookie: *mut c_char, // JSON array of Set-Cookie header lines
    pub url: *mut c_char,        // final URL after redirects
}

#[no_mangle]
pub extern "C" fn isekai_new(profile_name: *const c_char) -> *mut IsekaiClient {
    isekai_new_with_jar(profile_name, ptr::null_mut())
}

/// New client sharing another client's cookie jar (chrome -> firefox fallback
/// must keep cf_clearance). NULL source = fresh jar.
#[no_mangle]
pub extern "C" fn isekai_new_with_jar(profile_name: *const c_char, source: *mut IsekaiClient) -> *mut IsekaiClient {
    set_err(String::new());
    let name = rstr(profile_name);
    let (jar, origins) = if let Some(src) = unsafe { source.as_ref() } {
        (src.jar.clone(), src.origins.clone())
    } else {
        (Arc::default(), Arc::new(Mutex::new(HashMap::new())))
    };
    let mut b = wreq::Client::builder()
        .cookie_provider(jar.clone())
        .redirect(Policy::limited(5))
        .timeout(Duration::from_secs(30));
    logx!(LOG_INFO, "new wreq client profile={} shared_jar={}",
        if name.is_empty() { "(default)" } else { name.as_str() }, !source.is_null());
    if !name.is_empty() {
        match parse_profile(&name) {
            Some(p) => b = b.emulation(p),
            None => {
                let hint = find_norm(&name, &wreq_names())
                    .err()
                    .unwrap_or_else(|| "see isekai_profiles()".into());
                set_err(format!("unknown emulation profile {name:?}; {hint}"));
                return ptr::null_mut();
            }
        }
    }
    let client = match b.build() {
        Ok(c) => c,
        Err(e) => {
            set_err(e.to_string());
            return ptr::null_mut();
        }
    };
    // Arc refcount: isekai_free drops only the caller's reference; isekai_retain before sharing.
    Arc::into_raw(Arc::new(IsekaiClient { engine: Engine::Wreq(client), jar, origins })) as *mut IsekaiClient
}

/// ONE constructor for all three engines, so the engine can come from config
/// instead of three call sites. engine: "wreq" | "curl" | "rci" (case and
/// separators ignored, "" = wreq). profile / options_json mean what they mean in
/// isekai_new and isekai_rci_new; source = a client whose jar to share, or NULL.
#[no_mangle]
pub extern "C" fn isekai_client_new(
    engine: *const c_char,
    profile: *const c_char,
    options_json: *const c_char,
    source: *mut IsekaiClient,
) -> *mut IsekaiClient {
    set_err(String::new());
    let raw = rstr(engine);
    match norm(&raw).as_str() {
        "" | "wreq" => isekai_new_with_jar(profile, source),
        "rci" => isekai_rci_new(profile, options_json, source),
        "curl" => {
            let prof = rstr(profile);
            if !prof.is_empty() {
                set_err(format!(
                    "engine 2 (curl) has no TLS profile (got {prof:?}); use \"wreq\" or \"rci\" for impersonation"
                ));
                return ptr::null_mut();
            }
            if !options_json.is_null() {
                set_err("engine 2 (curl) takes proxy/timeout per request, not at construction".to_string());
                return ptr::null_mut();
            }
            let (jar, origins) = if let Some(src) = unsafe { source.as_ref() } {
                (src.jar.clone(), src.origins.clone())
            } else {
                (Arc::default(), Arc::new(Mutex::new(HashMap::new())))
            };
            logx!(LOG_INFO, "new curl client shared_jar={}", !source.is_null());
            Arc::into_raw(Arc::new(IsekaiClient { engine: Engine::Curl, jar, origins })) as *mut IsekaiClient
        }
        _ => {
            set_err(format!("unknown engine {raw:?}; use \"wreq\", \"curl\" or \"rci\""));
            ptr::null_mut()
        }
    }
}

/// Engine name of a handle ("wreq" / "curl" / "rci") for logs and dispatch checks.
#[no_mangle]
pub extern "C" fn isekai_engine(h: *mut IsekaiClient) -> *mut c_char {
    match unsafe { h.as_ref() } {
        Some(cli) => str_to_c(cli.engine.name()),
        None => ptr::null_mut(),
    }
}

/// Engine 3: rust-curl-impersonate (dlopen'd librust_curl_impersonate_ffi.so).
/// profile: a name from isekai_rci_profiles() ("chrome150", "firefox147", ...).
/// options_json: their client options ({"proxy":...,"timeout_ms":...,"cookies":...})
///   or NULL. "discard_cookies" is forced true: the cookie jar stays ours.
/// source: NULL for a fresh jar, or another client to share its jar.
#[no_mangle]
pub extern "C" fn isekai_rci_new(profile: *const c_char, options_json: *const c_char, source: *mut IsekaiClient) -> *mut IsekaiClient {
    set_err(String::new());
    let (jar, origins) = if let Some(src) = unsafe { source.as_ref() } {
        (src.jar.clone(), src.origins.clone())
    } else {
        (Arc::default(), Arc::new(Mutex::new(HashMap::new())))
    };
    let opts = opt_str(options_json);
    let raw = rstr(profile);
    logx!(LOG_INFO, "new rci client profile={raw} options={} shared_jar={}",
        opts.as_deref().unwrap_or("-"), !source.is_null());
    // Same spelling tolerance as engine 1: "Chrome 150" -> "chrome150".
    let canonical = match rci_names().and_then(|n| find_norm(&raw, &n)) {
        Ok(c) => c,
        Err(hint) => {
            set_err(format!("profile {raw:?} not usable on engine 3; {hint}"));
            return ptr::null_mut();
        }
    };
    match rci::new(&canonical, opts.as_deref()) {
        Ok(c) => Arc::into_raw(Arc::new(IsekaiClient { engine: Engine::Rci(c), jar, origins })) as *mut IsekaiClient,
        Err(e) => {
            set_err(e);
            ptr::null_mut()
        }
    }
}

/// {"loaded":true,"path":"..."} or {"loaded":false,"error":"..."}.
#[no_mangle]
pub extern "C" fn isekai_rci_status() -> *mut c_char {
    str_to_c(&rci::status())
}

/// Profile names accepted by isekai_rci_new, as JSON (48 presets + records).
#[no_mangle]
pub extern "C" fn isekai_rci_profiles() -> *mut c_char {
    match rci::profiles() {
        Ok(j) => str_to_c(&j),
        Err(e) => {
            set_err(e);
            ptr::null_mut()
        }
    }
}

/// Add one strong ref to a client handle. Call before sharing a handle across threads.
#[no_mangle]
pub extern "C" fn isekai_retain(h: *mut IsekaiClient) {
    if !h.is_null() {
        unsafe { Arc::increment_strong_count(h as *const IsekaiClient) };
        logx!(LOG_TRACE, "retain {h:p}");
    }
}

#[no_mangle]
pub extern "C" fn isekai_free(h: *mut IsekaiClient) {
    if !h.is_null() {
        logx!(LOG_TRACE, "free {h:p}");
        unsafe { Arc::decrement_strong_count(h as *const IsekaiClient) };
    }
}

#[no_mangle]
pub extern "C" fn isekai_free_str(s: *mut c_char) {
    if !s.is_null() {
        unsafe { drop(CString::from_raw(s)) };
    }
}

/// List of valid emulation profile names, JSON array of strings. These are the
/// canonical spellings isekai_profile_canonical() returns.
#[no_mangle]
pub extern "C" fn isekai_profiles() -> *mut c_char {
    str_to_c(&serde_json::to_string(&wreq_names()).unwrap())
}

/// Engine 1: wreq with a browser emulation profile.
fn wreq_send(
    client: &wreq::Client,
    method: &str,
    url: &str,
    headers: &[(String, String)],
    body: Option<&[u8]>,
    opts: *const IsekaiOpts,
) -> Result<Sent, String> {
    let m = wreq::Method::from_bytes(method.as_bytes()).map_err(|_| "invalid HTTP method".to_string())?;
    let mut rb = client.request(m, url);
    if let Some(o) = unsafe { opts.as_ref() } {
        if let Some(p) = opt_str(o.proxy) {
            let px = wreq::Proxy::all(p).map_err(|e| format!("invalid proxy: {e}"))?;
            rb = rb.proxy(px);
        }
        rb = rb.timeout(opt_ms(o.timeout_ms, Duration::from_secs(30)));
        // ponytail: wreq has no per-request connect_timeout (client builder only).
    }
    for (k, v) in headers {
        rb = rb.header(k, v);
    }
    if let Some(b) = body {
        rb = rb.body(b.to_vec());
    }
    let fut = async {
        let resp = rb.send().await?;
        let status = resp.status().as_u16() as c_longlong;
        let final_url = resp.uri().to_string();
        let mut hdr_map = serde_json::Map::new();
        for (k, v) in resp.headers() {
            if let Ok(vs) = v.to_str() {
                hdr_map.insert(k.as_str().to_string(), json!(vs));
            }
        }
        let set_cookie: Vec<String> = resp
            .headers()
            .get_all("set-cookie")
            .iter()
            .filter_map(|v| v.to_str().ok().map(String::from))
            .collect();
        let body = resp.bytes().await?;
        Ok((status, final_url, hdr_map, set_cookie, body))
    };
    let (status, url, headers, set_cookie, body) =
        rt().block_on(fut).map_err(|e: wreq::Error| e.to_string())?;
    Ok(Sent { status, url, headers, set_cookie, body: body.to_vec() })
}

/// Trace-level body preview (capped at 2 KiB): enough to see what a host answered
/// without dumping a binary blob into the log.
fn log_body(target: &str, body: &[u8]) {
    if LOG_TRACE > log_level() {
        return;
    }
    let cut = body.len().min(2048);
    let text = String::from_utf8_lossy(&body[..cut]);
    logx!(LOG_TRACE, "{target} body ({}B): {}{}", body.len(), text,
        if cut < body.len() { "..." } else { "" });
}

/// Execute one request. headers_json: {"Name": "value", ...} (optional, may be NULL).
/// body: raw bytes for POST (optional, may be NULL); body_len 0 with body!=NULL sends empty.
#[no_mangle]
pub extern "C" fn isekai_request(
    h: *mut IsekaiClient,
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    out: *mut IsekaiResponse,
) -> c_int {
    isekai_request_opts(h, method, url, headers_json, body, body_len, ptr::null(), out)
}

/// isekai_request with per-request proxy / timeout overrides (NULL opts = defaults).
#[no_mangle]
pub extern "C" fn isekai_request_opts(
    h: *mut IsekaiClient,
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    opts: *const IsekaiOpts,
    out: *mut IsekaiResponse,
) -> c_int {
    set_err(String::new());
    let Some(cli) = (unsafe { h.as_ref() }) else { return set_err_code("null handle"); };
    let m = rstr(method);
    let url = rstr(url);
    let mut hdrs = match parse_headers_json(headers_json) {
        Ok(h) => h,
        Err(e) => return set_err_code(&e),
    };
    let body_bytes: Option<Vec<u8>> = if !body.is_null() && body_len > 0 {
        Some(unsafe { std::slice::from_raw_parts(body as *const u8, body_len) }.to_vec())
    } else { None };
    let engine = cli.engine.name();
    logx!(LOG_DEBUG, "{engine} {m} {url} headers={} body={}B", hdrs.len(),
        body_bytes.as_ref().map_or(0, |b| b.len()));
    if LOG_TRACE <= log_level() && !hdrs.is_empty() {
        logx!(LOG_TRACE, "{engine} request headers: {hdrs:?}");
    }
    // Engines 2 and 3 keep no jar of their own, so they get the jar's Cookie
    // header on the way out and their Set-Cookie lines go back into it below.
    if matches!(cli.engine, Engine::Curl) && !hdrs.iter().any(|(k, _)| k.eq_ignore_ascii_case("cookie")) {
        if let Some(c) = jar_cookie_header(&cli.jar, &url) {
            hdrs.push(("Cookie".to_string(), c));
        }
    }
    let t0 = Instant::now();
    let sent = match &cli.engine {
        Engine::Wreq(client) => wreq_send(client, &m, &url, &hdrs, body_bytes.as_deref(), opts),
        Engine::Rci(client) => rci::send(client, &cli.jar, &m, &url, &hdrs, body_bytes.as_deref(), opts),
        Engine::Curl => curl_send(&m, &url, &hdrs, body_bytes.as_deref(), unsafe { opts.as_ref() }),
    };
    let sent = match sent {
        Ok(s) => s,
        Err(e) => return set_err_code(&e),
    };
    logx!(LOG_INFO, "{engine} {m} {url} -> {} {}B {}ms", sent.status, sent.body.len(),
        t0.elapsed().as_millis());
    if sent.url != url {
        logx!(LOG_DEBUG, "{engine} final url: {}", sent.url);
    }
    log_body(engine, &sent.body);
    // Engine 3 keeps no jar of its own (theirs is host-blind): its Set-Cookie
    // lines go through our RFC 6265 jar with the final URL as origin.
    if !matches!(cli.engine, Engine::Wreq(_)) {
        for line in &sent.set_cookie {
            if let Some(c) = wreq::cookie::IntoCookie::into_cookie(line.as_str()) {
                cli.jar.add(c, sent.url.as_str());
            }
        }
    }
    // Remember origin URL for each Set-Cookie so dump_pairs can restore exactly.
    if !sent.set_cookie.is_empty() {
        let mut og = cli.origins.lock().unwrap_or_else(|e| e.into_inner());
        for line in &sent.set_cookie { og.insert(line.clone(), sent.url.clone()); }
    }
    let resp = response_from(&sent);
    if let Some(o) = unsafe { out.as_mut() } {
        *o = resp;
        0
    } else {
        set_err("null out pointer".to_string());
        -1
    }
}

/// Parse {"Name":"value",...} into header pairs; NULL means no headers.
fn parse_headers_json(p: *const c_char) -> Result<Vec<(String, String)>, String> {
    let mut out = Vec::new();
    if p.is_null() {
        return Ok(out);
    }
    let hs = rstr(p);
    let map = serde_json::from_str::<serde_json::Map<String, serde_json::Value>>(&hs)
        .map_err(|_| "headers_json is not a JSON object".to_string())?;
    for (k, v) in map {
        if let Some(vs) = v.as_str() {
            out.push((k, vs.to_string()));
        }
    }
    Ok(out)
}

/// C-facing response: body is raw bytes (body_len + NUL), other fields are C strings.
fn response_from(sent: &Sent) -> IsekaiResponse {
    IsekaiResponse {
        status: sent.status,
        body: bytes_to_c(&sent.body),
        body_len: sent.body.len(),
        headers: str_to_c(&serde_json::to_string(&sent.headers).unwrap()),
        set_cookie: str_to_c(&serde_json::to_string(&sent.set_cookie).unwrap()),
        url: str_to_c(&sent.url),
    }
}

/// Engine 2: native system libcurl (no impersonation). Stateless on its own; a
/// curl handle from isekai_client_new gets the shared jar via isekai_request.
fn curl_send(
    method: &str,
    url: &str,
    headers: &[(String, String)],
    body: Option<&[u8]>,
    opts: Option<&IsekaiOpts>,
) -> Result<Sent, String> {
    if url.is_empty() {
        return Err("empty url".to_string());
    }
    let hdr_bytes = Arc::new(Mutex::new(Vec::<u8>::new()));
    let cookies = Arc::new(Mutex::new(Vec::<String>::new()));
    let headers_map = Arc::new(Mutex::new(serde_json::Map::<String, serde_json::Value>::new()));
    let mut easy = curl::easy::Easy::new();
    easy.custom_request(method).map_err(|e| format!("curl: {e}"))?;
    easy.url(url).map_err(|e| format!("curl: {e}"))?;
    easy.follow_location(true).map_err(|e| format!("curl: {e}"))?;
    easy.max_redirections(5).map_err(|e| format!("curl: {e}"))?;
    let (timeout, connect_timeout, proxy) = match opts {
        Some(o) => (
            opt_ms(o.timeout_ms, Duration::from_secs(30)),
            opt_ms(o.connect_timeout_ms, Duration::from_secs(30)),
            opt_str(o.proxy),
        ),
        None => (Duration::from_secs(30), Duration::from_secs(30), None),
    };
    easy.timeout(timeout).map_err(|e| format!("curl: {e}"))?;
    easy.connect_timeout(connect_timeout).map_err(|e| format!("curl: {e}"))?;
    if let Some(p) = proxy {
        easy.proxy(&p).map_err(|e| format!("curl proxy: {e}"))?;
    }
    // ponytail: libcurl decompress negotiation; Accept-Encoding is set to ""
    // (all compiled-in formats) rather than hand-picking gzip/br/zstd.
    easy.accept_encoding("").map_err(|e| format!("curl: {e}"))?;
    // libcurl drops its default User-Agent the moment CURLOPT_HTTPHEADER is set;
    // spell it out (a caller-supplied User-Agent in the headers list still wins).
    easy.useragent(&format!("curl/{}", curl::Version::get().version()))
        .map_err(|e| format!("curl: {e}"))?;
    easy.signal(false).map_err(|e| format!("curl: {e}"))?;
    let mut list = List::new();
    for (k, v) in headers {
        list.append(&format!("{k}: {v}")).map_err(|e| format!("curl header: {e}"))?;
    }
    easy.http_headers(list).map_err(|e| format!("curl: {e}"))?;
    if let Some(b) = body {
        easy.post_fields_copy(b).map_err(|e| format!("curl: {e}"))?;
    }
    {
        let b = Arc::clone(&hdr_bytes);
        let c = Arc::clone(&cookies);
        let _ = easy.write_function(move |data| {
            b.lock().unwrap_or_else(|e| e.into_inner()).extend_from_slice(data);
            Ok(data.len())
        });
        let hm = Arc::clone(&headers_map);
        let _ = easy.header_function(move |line| {
            let s = String::from_utf8_lossy(line);
            if let Some((k, v)) = s.split_once(':') {
                let k = k.trim().to_ascii_lowercase();
                let v = v.trim();
                if k == "set-cookie" {
                    c.lock().unwrap_or_else(|e| e.into_inner()).push(v.to_string());
                }
                hm.lock().unwrap_or_else(|e| e.into_inner()).insert(k, json!(v));
            }
            true
        });
        easy.perform().map_err(|e| format!("curl: {e}"))?;
    }
    let status = easy.response_code().unwrap_or(0) as c_longlong;
    let final_url = easy.effective_url().ok().flatten().unwrap_or(url).to_string();
    let body = hdr_bytes.lock().unwrap_or_else(|e| e.into_inner()).clone();
    let set_cookie = cookies.lock().unwrap_or_else(|e| e.into_inner()).clone();
    let headers = headers_map.lock().unwrap_or_else(|e| e.into_inner()).clone();
    Ok(Sent { status, url: final_url, headers, set_cookie, body })
}

/// Native system-libcurl transport (no browser impersonation). Same signature as
/// isekai_request so callers can swap engines; Set-Cookie comes back for the caller
/// to persist. For jar integration use isekai_client_new("curl", ...) instead.
#[no_mangle]
pub extern "C" fn isekai_curl(
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    out: *mut IsekaiResponse,
) -> c_int {
    isekai_curl_opts(method, url, headers_json, body, body_len, ptr::null(), out)
}

/// isekai_curl with per-request proxy / timeout overrides.
#[no_mangle]
pub extern "C" fn isekai_curl_opts(
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    opts: *const IsekaiOpts,
    out: *mut IsekaiResponse,
) -> c_int {
    set_err(String::new());
    if out.is_null() {
        return set_err_code("null out pointer");
    }
    let m = rstr(method);
    let url = rstr(url);
    let hdrs = match parse_headers_json(headers_json) {
        Ok(h) => h,
        Err(e) => return set_err_code(&e),
    };
    let body_bytes: Option<Vec<u8>> = if !body.is_null() && body_len > 0 {
        Some(unsafe { std::slice::from_raw_parts(body as *const u8, body_len) }.to_vec())
    } else {
        None
    };
    logx!(LOG_DEBUG, "curl {m} {url} headers={} body={}B", hdrs.len(),
        body_bytes.as_ref().map_or(0, |b| b.len()));
    let t0 = Instant::now();
    match curl_send(&m, &url, &hdrs, body_bytes.as_deref(), unsafe { opts.as_ref() }) {
        Ok(sent) => {
            logx!(LOG_INFO, "curl {m} {url} -> {} {}B {}ms", sent.status, sent.body.len(),
                t0.elapsed().as_millis());
            if sent.url != url {
                logx!(LOG_DEBUG, "curl final url: {}", sent.url);
            }
            log_body("curl", &sent.body);
            unsafe { *out = response_from(&sent) };
            0
        }
        Err(e) => set_err_code(&e),
    }
}

/// Netscape-style durable dump: JSON array of {"url": "...", "set_cookie": "..."}
/// so a subdomain cookie can be restored against its exact origin.
#[no_mangle]
pub extern "C" fn isekai_cookies_dump_pairs(h: *mut IsekaiClient) -> *mut c_char {
    let Some(cli) = (unsafe { h.as_ref() }) else { return ptr::null_mut() };
    let og = cli.origins.lock().unwrap_or_else(|e| e.into_inner());
    let pairs: Vec<serde_json::Value> = cli.jar.get_all()
        .map(|c| {
            let line = c.to_string();
            let url = og.get(&line).cloned().unwrap_or_else(|| {
                // Fallback: host-only cookie has no domain in the jar; use its path.
                let domain = c.domain().unwrap_or("");
                let path = c.path().unwrap_or("/");
                format!("https://{domain}{path}")
            });
            json!({ "url": url, "set_cookie": line })
        })
        .collect();
    logx!(LOG_DEBUG, "cookies dumped: {} pairs", pairs.len());
    str_to_c(&serde_json::to_string(&pairs).unwrap())
}

/// All cookies in the jar as JSON array of Set-Cookie lines (persist-ready).
#[no_mangle]
pub extern "C" fn isekai_cookies_dump(h: *mut IsekaiClient) -> *mut c_char {
    let Some(cli) = (unsafe { h.as_ref() }) else { return ptr::null_mut() };
    let lines: Vec<String> = cli.jar.get_all().map(|c| c.to_string()).collect();
    str_to_c(&serde_json::to_string(&lines).unwrap())
}

/// Add one Set-Cookie line for a given URL (restore from persistence).
/// Returns 0 on success, -1 if the line failed to parse or host didn't match URL.
#[no_mangle]
pub extern "C" fn isekai_cookie_add(h: *mut IsekaiClient, set_cookie_line: *const c_char, url: *const c_char) -> c_int {
    set_err(String::new());
    let Some(cli) = (unsafe { h.as_ref() }) else { return set_err_code("null handle"); };
    let line = rstr(set_cookie_line);
    let url = rstr(url);
    if line.is_empty() || url.is_empty() {
        return set_err_code("empty cookie line or url");
    }
    // IntoCookie for &str parses a raw Set-Cookie line; domain check happens inside
    // jar.add (RFC 6265 §5.3 domain-match + PSL), so a mismatched line is safely ignored.
    let cookie_opt = wreq::cookie::IntoCookie::into_cookie(line.as_str());
    match cookie_opt {
        Some(c) => {
            logx!(LOG_DEBUG, "cookie add: {} for {url}", c.name());
            cli.jar.add(c.clone(), url.as_str());
            cli.origins.lock().unwrap_or_else(|e| e.into_inner()).insert(c.to_string(), url);
            0
        }
        None => set_err_code("invalid Set-Cookie line"),
    }
}

/// "a=1; b=2" for the cookies this URL matches, or None when the jar is empty
/// for it (also what engines 2/3 receive as their Cookie header).
fn jar_cookie_header(jar: &wreq::cookie::Jar, url: &str) -> Option<String> {
    let pairs: Vec<String> = jar.matches(url).map(|c| format!("{}={}", c.name(), c.value())).collect();
    if pairs.is_empty() { None } else { Some(pairs.join("; ")) }
}

/// Cookies that would be sent to this URL, as a Cookie header value (name=value; ...).
#[no_mangle]
pub extern "C" fn isekai_cookie_header(h: *mut IsekaiClient, url: *const c_char) -> *mut c_char {
    let Some(cli) = (unsafe { h.as_ref() }) else { return ptr::null_mut() };
    let url = rstr(url);
    if url.is_empty() {
        return ptr::null_mut();
    }
    let header = jar_cookie_header(&cli.jar, &url).unwrap_or_default();
    logx!(LOG_DEBUG, "cookie header for {url}: {}", if header.is_empty() { "none".to_string() } else { header.clone() });
    str_to_c(&header)
}

/// JSON value <-> MessagePack value. Ext/binary -> null (lossy); map keys are stringified.
fn json_to_mv(v: serde_json::Value) -> Mv {
    use serde_json::Value as J;
    match v {
        J::Null => Mv::Nil,
        J::Bool(b) => Mv::Boolean(b),
        J::Number(n) => {
            if let Some(i) = n.as_i64() {
                Mv::Integer(i.into())
            } else if let Some(u) = n.as_u64() {
                Mv::Integer(u.into())
            } else {
                Mv::F64(n.as_f64().unwrap_or(0.0))
            }
        }
        J::String(s) => Mv::String(s.into()),
        J::Array(a) => Mv::Array(a.into_iter().map(json_to_mv).collect()),
        J::Object(o) => {
            Mv::Map(o.into_iter().map(|(k, v)| (Mv::String(k.into()), json_to_mv(v))).collect())
        }
    }
}

fn mv_to_json(v: Mv) -> serde_json::Value {
    use serde_json::Value as J;
    match v {
        Mv::Nil => J::Null,
        Mv::Boolean(b) => J::Bool(b),
        Mv::Integer(i) => {
            if let Some(u) = i.as_u64() {
                J::Number(u.into())
            } else {
                J::Number(i.as_i64().unwrap_or(0).into())
            }
        }
        Mv::F32(f) => serde_json::Number::from_f64(f as f64).map(J::Number).unwrap_or(J::Null),
        Mv::F64(f) => serde_json::Number::from_f64(f).map(J::Number).unwrap_or(J::Null),
        Mv::String(s) => J::String(s.into_str().unwrap_or_default()),
        Mv::Array(a) => J::Array(a.into_iter().map(mv_to_json).collect()),
        Mv::Map(m) => J::Object(
            m.into_iter()
                .map(|(k, v)| {
                    let key = k.as_str().map(String::from).unwrap_or_else(|| mv_to_json(k).to_string());
                    (key, mv_to_json(v))
                })
                .collect(),
        ),
        Mv::Ext(..) | Mv::Binary(..) => J::Null,
    }
}

/// JSON text -> MessagePack bytes. Buffer + *out_len; free with isekai_free_bytes(buf, *out_len).
#[no_mangle]
pub extern "C" fn isekai_msgpack_from_json(json_text: *const c_char, out_len: *mut usize) -> *mut u8 {
    set_err(String::new());
    let text = rstr(json_text);
    let Ok(v) = serde_json::from_str::<serde_json::Value>(&text) else {
        set_err("isekai_msgpack_from_json: input is not valid JSON".into());
        return ptr::null_mut();
    };
    let mut buf = Vec::new();
    if let Err(e) = rmpv::encode::write_value(&mut buf, &json_to_mv(v)) {
        set_err(format!("msgpack encode failed: {e}"));
        return ptr::null_mut();
    }
    if let Some(o) = unsafe { out_len.as_mut() } {
        *o = buf.len();
    }
    logx!(LOG_TRACE, "msgpack encode: {} JSON chars -> {} bytes", text.len(), buf.len());
    Box::into_raw(buf.into_boxed_slice()) as *mut u8
}

/// MessagePack bytes -> JSON text (isekai_free_str). NULL on parse error; see isekai_last_error.
#[no_mangle]
pub extern "C" fn isekai_msgpack_to_json(data: *const u8, len: usize) -> *mut c_char {
    set_err(String::new());
    if data.is_null() {
        set_err("null data".into());
        return ptr::null_mut();
    }
    let bytes = unsafe { std::slice::from_raw_parts(data, len) };
    let Ok(v) = rmpv::decode::read_value(&mut &bytes[..]) else {
        set_err("isekai_msgpack_to_json: invalid MessagePack input".into());
        return ptr::null_mut();
    };
    str_to_c(&mv_to_json(v).to_string())
}

/// Free a buffer returned by isekai_msgpack_from_json. Pass the same *out_len.
#[no_mangle]
pub extern "C" fn isekai_free_bytes(p: *mut u8, len: usize) {
    if !p.is_null() {
        unsafe { drop(Box::from_raw(std::slice::from_raw_parts_mut(p, len) as *mut [u8])) };
    }
}

#[no_mangle]
pub extern "C" fn isekai_last_error() -> *mut c_char {
    take_err()
}

/// Set the log level (0=off 1=error 2=warn 3=info 4=debug 5=trace); clamps to 0..5.
/// Default comes from ISEKAI_LOG, else warn. Logs go to stderr.
#[no_mangle]
pub extern "C" fn isekai_set_log_level(level: c_int) {
    let l = level.clamp(LOG_OFF as c_int, LOG_TRACE as c_int) as u8;
    LOG_LEVEL.store(l, Ordering::Relaxed);
    logx!(LOG_INFO, "log level set to {l}");
}

/// Current log level (0..5).
#[no_mangle]
pub extern "C" fn isekai_log_level() -> c_int {
    log_level() as c_int
}

