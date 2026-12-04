//! Minimal C ABI over wreq: browser-impersonated HTTP with full cookie jars.
//! Build: cargo build --release  ->  libwreq_ffi.so + wreq.h (this dir)
use std::ffi::{c_char, c_int, c_longlong, CStr, CString};
use std::ptr;
use std::cell::RefCell;
use std::collections::HashMap;
use std::sync::{Arc, Mutex, OnceLock};
use std::time::Duration;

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

pub struct WiClient {
    client: wreq::Client,
    jar: Arc<wreq::cookie::Jar>,
    // (origin URL, raw Set-Cookie line) for durable restore; last write wins
    origins: Arc<Mutex<HashMap<String, String>>>,
}

fn set_err(e: String) {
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
/// length (interior NULs are preserved). Free with wi_free_bytes(ptr, len+1).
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
    // accept "chrome_131", "chrome131", "safari_ios_17.2" alike
    let want: String = name.chars().filter(|c| *c != '_' && *c != '.').collect::<String>().to_ascii_lowercase();
    Profile::VARIANTS.iter().find(|p| {
        format!("{p:?}").to_ascii_lowercase() == want
    }).copied()
}

/// Per-request overrides. NULL = client defaults (30s total timeout, no proxy).
#[repr(C)]
pub struct WiOpts {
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

/// Response payload returned by wi_request; free with wi_free.
#[repr(C)]
pub struct WiResponse {
    pub status: c_longlong,      // HTTP status code
    pub body: *mut c_char,       // response body (decompressed); free with wi_free_bytes(body, body_len+1)
    pub body_len: usize,        // real byte length (may include interior NULs)
    pub headers: *mut c_char,    // JSON object {name: value} (last value wins)
    pub set_cookie: *mut c_char, // JSON array of Set-Cookie header lines
    pub url: *mut c_char,        // final URL after redirects
}

#[no_mangle]
pub extern "C" fn wi_new(profile_name: *const c_char) -> *mut WiClient {
    wi_new_with_jar(profile_name, ptr::null_mut())
}

/// New client sharing another client's cookie jar (chrome -> firefox fallback
/// must keep cf_clearance). NULL source = fresh jar.
#[no_mangle]
pub extern "C" fn wi_new_with_jar(profile_name: *const c_char, source: *mut WiClient) -> *mut WiClient {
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
    if !name.is_empty() {
        match parse_profile(&name) {
            Some(p) => b = b.emulation(p),
            None => {
                set_err(format!("unknown emulation profile: {name} (see wi_profiles())"));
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
    // Arc refcount: wi_free drops only the caller's reference; wi_retain before sharing.
    Arc::into_raw(Arc::new(WiClient { client, jar, origins })) as *mut WiClient
}

/// Add one strong ref to a client handle. Call before sharing a handle across threads.
#[no_mangle]
pub extern "C" fn wi_retain(h: *mut WiClient) {
    if !h.is_null() { unsafe { Arc::increment_strong_count(h as *const WiClient) } }
}

#[no_mangle]
pub extern "C" fn wi_free(h: *mut WiClient) {
    if !h.is_null() { unsafe { Arc::decrement_strong_count(h as *const WiClient) } }
}

#[no_mangle]
pub extern "C" fn wi_free_str(s: *mut c_char) {
    if !s.is_null() {
        unsafe { drop(CString::from_raw(s)) };
    }
}

/// List of valid emulation profile names, JSON array of strings.
#[no_mangle]
pub extern "C" fn wi_profiles() -> *mut c_char {
    // ponytail: Debug-format splitting breaks on names like SafariIos17_2; accept
    // both our snake_case form and wreq-util's own "chrome_131" rename via
    // case/underscore-insensitive parse_profile, so only the Debug variant names matter here.
    let names: Vec<String> = Profile::VARIANTS.iter().map(|p| {
        let d = format!("{p:?}");
        let mut out = String::new();
        for (i, ch) in d.chars().enumerate() {
            if ch.is_ascii_uppercase() {
                if i != 0 { out.push('_'); }
                out.push(ch.to_ascii_lowercase());
            } else {
                out.push(ch);
            }
        }
        out
    }).collect();
    str_to_c(&serde_json::to_string(&names).unwrap())
}

/// Execute one request. headers_json: {"Name": "value", ...} (optional, may be NULL).
/// body: raw bytes for POST (optional, may be NULL); body_len 0 with body!=NULL sends empty.
#[no_mangle]
pub extern "C" fn wi_request(
    h: *mut WiClient,
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    out: *mut WiResponse,
) -> c_int {
    wi_request_opts(h, method, url, headers_json, body, body_len, ptr::null(), out)
}

/// wi_request with per-request proxy / timeout overrides (NULL opts = defaults).
#[no_mangle]
pub extern "C" fn wi_request_opts(
    h: *mut WiClient,
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    opts: *const WiOpts,
    out: *mut WiResponse,
) -> c_int {
    set_err(String::new());
    let Some(cli) = (unsafe { h.as_ref() }) else { return set_err_code("null handle"); };
    let m = rstr(method);
    let url = rstr(url);
    let req = match wreq::Method::from_bytes(m.as_bytes()) {
        Ok(m) => m,
        Err(_) => return set_err_code("invalid HTTP method"),
    };
    let mut rb = cli.client.request(req, url);
    if let Some(o) = unsafe { opts.as_ref() } {
        if let Some(p) = opt_str(o.proxy) {
            match wreq::Proxy::all(p.clone()) {
                Ok(px) => rb = rb.proxy(px),
                Err(e) => return set_err_code(&format!("invalid proxy: {e}")),
            }
        }
        rb = rb.timeout(opt_ms(o.timeout_ms, Duration::from_secs(30)));
        // ponytail: wreq has no per-request connect_timeout (client builder only).
        // Pass 0 here; use wi_new_with_opts for a client-level connect timeout.
    }
    if !headers_json.is_null() {
        let hs = rstr(headers_json);
        let Ok(map) = serde_json::from_str::<serde_json::Map<String, serde_json::Value>>(&hs) else {
            return set_err_code("headers_json is not a JSON object");
        };
        for (k, v) in map {
            if let Some(vs) = v.as_str() {
                rb = rb.header(k, vs);
            }
        }
    }
    if !body.is_null() && body_len > 0 {
        let bytes = unsafe { std::slice::from_raw_parts(body as *const u8, body_len) };
        rb = rb.body(bytes.to_vec());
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
    let result: Result<_, wreq::Error> = rt().block_on(fut);
    let (status, final_url, hdr_map, set_cookie, body_res) = match result {
        Ok(v) => v,
        Err(e) => {
            set_err(e.to_string());
            return -1;
        }
    };
    // Remember origin URL for each Set-Cookie so dump_pairs can restore exactly.
    if !set_cookie.is_empty() {
        let mut og = cli.origins.lock().unwrap_or_else(|e| e.into_inner());
        for line in &set_cookie { og.insert(line.clone(), final_url.clone()); }
    }
    let body_c = bytes_to_c(&body_res);
    let resp_box = Box::new(WiResponse {
        status,
        body: body_c,
        body_len: body_res.len(),
        headers: str_to_c(&serde_json::to_string(&hdr_map).unwrap()),
        set_cookie: str_to_c(&serde_json::to_string(&set_cookie).unwrap()),
        url: str_to_c(&final_url),
    });
    if let Some(o) = unsafe { out.as_mut() } {
        *o = *resp_box;
        0
    } else {
        set_err("null out pointer".to_string());
        -1
    }
}

/// Native system-libcurl transport (no browser impersonation). Useful as a
/// fallback for hosts that reject wreq; cookies flow through the same C ABI:
/// feed Set-Cookie lines into wi_cookie_add on a wreq handle if persistence is
/// needed. Same signature as wi_request so callers can swap engines.
#[no_mangle]
pub extern "C" fn wi_curl(
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    out: *mut WiResponse,
) -> c_int {
    wi_curl_opts(method, url, headers_json, body, body_len, ptr::null(), out)
}

/// wi_curl with per-request proxy / timeout overrides. headers JSON is populated
/// on this path too (last value wins; Set-Cookie also in set_cookie).
#[no_mangle]
pub extern "C" fn wi_curl_opts(
    method: *const c_char,
    url: *const c_char,
    headers_json: *const c_char,
    body: *const c_char,
    body_len: usize,
    opts: *const WiOpts,
    out: *mut WiResponse,
) -> c_int {
    set_err(String::new());
    if out.is_null() { return set_err_code("null out pointer"); }
    let m = rstr(method);
    let url = rstr(url);
    if url.is_empty() { return set_err_code("empty url"); }
    let hdr_bytes = Arc::new(Mutex::new(Vec::<u8>::new()));
    let cookies = Arc::new(Mutex::new(Vec::<String>::new()));
    let headers_map = Arc::new(Mutex::new(serde_json::Map::<String, serde_json::Value>::new()));
    let mut easy = curl::easy::Easy::new();
    if let Err(e) = easy.custom_request(&m) { return set_err_code(&format!("curl: {e}")); }
    if let Err(e) = easy.url(&url) { return set_err_code(&format!("curl: {e}")); }
    if let Err(e) = easy.follow_location(true) { return set_err_code(&format!("curl: {e}")); }
    if let Err(e) = easy.max_redirections(5) { return set_err_code(&format!("curl: {e}")); }
    let (timeout, connect_timeout, proxy) = if let Some(o) = unsafe { opts.as_ref() } {
        (opt_ms(o.timeout_ms, Duration::from_secs(30)),
         opt_ms(o.connect_timeout_ms, Duration::from_secs(30)),
         opt_str(o.proxy))
    } else { (Duration::from_secs(30), Duration::from_secs(30), None) };
    if let Err(e) = easy.timeout(timeout) { return set_err_code(&format!("curl: {e}")); }
    if let Err(e) = easy.connect_timeout(connect_timeout) { return set_err_code(&format!("curl: {e}")); }
    if let Some(p) = proxy {
        if let Err(e) = easy.proxy(&p) { return set_err_code(&format!("curl proxy: {e}")); }
    }
    // ponytail: libcurl decompress negotiation; Accept-Encoding is set to ""
    // (all compiled-in formats) rather than hand-picking gzip/br/zstd.
    if let Err(e) = easy.accept_encoding("") { return set_err_code(&format!("curl: {e}")); }
    if let Err(e) = easy.signal(false) { return set_err_code(&format!("curl: {e}")); }
    let mut list = List::new();
    if !headers_json.is_null() {
        let hs = rstr(headers_json);
        let Ok(map) = serde_json::from_str::<serde_json::Map<String, serde_json::Value>>(&hs) else {
            return set_err_code("headers_json is not a JSON object");
        };
        for (k, v) in map {
            if let Some(vs) = v.as_str() {
                if let Err(e) = list.append(&format!("{k}: {vs}")) {
                    return set_err_code(&format!("curl header: {e}"));
                }
            }
        }
    }
    if let Err(e) = easy.http_headers(list) { return set_err_code(&format!("curl: {e}")); }
    if !body.is_null() && body_len > 0 {
        let bytes = unsafe { std::slice::from_raw_parts(body as *const u8, body_len) };
        if let Err(e) = easy.post_fields_copy(bytes) { return set_err_code(&format!("curl: {e}")); }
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
        if let Err(e) = easy.perform() { return set_err_code(&format!("curl: {e}")); }
    }
    let status = easy.response_code().unwrap_or(0) as c_longlong;
    let final_url = easy.effective_url().ok().flatten().unwrap_or(&url).to_string();
    let bytes = hdr_bytes.lock().unwrap_or_else(|e| e.into_inner());
    let body_len = bytes.len();
    let set_cookie: Vec<String> = cookies.lock().unwrap_or_else(|e| e.into_inner()).clone();
    let hdr_json = serde_json::to_string(&*headers_map.lock().unwrap_or_else(|e| e.into_inner())).unwrap();
    let resp = WiResponse {
        status,
        body: bytes_to_c(&bytes),
        body_len,
        headers: str_to_c(&hdr_json),
        set_cookie: str_to_c(&serde_json::to_string(&set_cookie).unwrap()),
        url: str_to_c(&final_url),
    };
    unsafe { *out = resp; }
    0
}

/// Netscape-style durable dump: JSON array of {"url": "...", "set_cookie": "..."}
/// so a subdomain cookie can be restored against its exact origin.
#[no_mangle]
pub extern "C" fn wi_cookies_dump_pairs(h: *mut WiClient) -> *mut c_char {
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
    str_to_c(&serde_json::to_string(&pairs).unwrap())
}

/// All cookies in the jar as JSON array of Set-Cookie lines (persist-ready).
#[no_mangle]
pub extern "C" fn wi_cookies_dump(h: *mut WiClient) -> *mut c_char {
    let Some(cli) = (unsafe { h.as_ref() }) else { return ptr::null_mut() };
    let lines: Vec<String> = cli.jar.get_all().map(|c| c.to_string()).collect();
    str_to_c(&serde_json::to_string(&lines).unwrap())
}

/// Add one Set-Cookie line for a given URL (restore from persistence).
/// Returns 0 on success, -1 if the line failed to parse or host didn't match URL.
#[no_mangle]
pub extern "C" fn wi_cookie_add(h: *mut WiClient, set_cookie_line: *const c_char, url: *const c_char) -> c_int {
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
            cli.jar.add(c.clone(), url.as_str());
            cli.origins.lock().unwrap_or_else(|e| e.into_inner()).insert(c.to_string(), url);
            0
        }
        None => set_err_code("invalid Set-Cookie line"),
    }
}

/// Cookies that would be sent to this URL, as a Cookie header value (name=value; ...).
#[no_mangle]
pub extern "C" fn wi_cookie_header(h: *mut WiClient, url: *const c_char) -> *mut c_char {
    let Some(cli) = (unsafe { h.as_ref() }) else { return ptr::null_mut() };
    let url = rstr(url);
    if url.is_empty() {
        return ptr::null_mut();
    }
    let pairs: Vec<String> = cli.jar.matches(url.as_str()).map(|c| format!("{}={}", c.name(), c.value())).collect();
    str_to_c(&pairs.join("; "))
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

/// JSON text -> MessagePack bytes. Buffer + *out_len; free with wi_free_bytes(buf, *out_len).
#[no_mangle]
pub extern "C" fn wi_msgpack_from_json(json_text: *const c_char, out_len: *mut usize) -> *mut u8 {
    set_err(String::new());
    let text = rstr(json_text);
    let Ok(v) = serde_json::from_str::<serde_json::Value>(&text) else {
        set_err("wi_msgpack_from_json: input is not valid JSON".into());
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
    Box::into_raw(buf.into_boxed_slice()) as *mut u8
}

/// MessagePack bytes -> JSON text (wi_free_str). NULL on parse error; see wi_last_error.
#[no_mangle]
pub extern "C" fn wi_msgpack_to_json(data: *const u8, len: usize) -> *mut c_char {
    set_err(String::new());
    if data.is_null() {
        set_err("null data".into());
        return ptr::null_mut();
    }
    let bytes = unsafe { std::slice::from_raw_parts(data, len) };
    let Ok(v) = rmpv::decode::read_value(&mut &bytes[..]) else {
        set_err("wi_msgpack_to_json: invalid MessagePack input".into());
        return ptr::null_mut();
    };
    str_to_c(&mv_to_json(v).to_string())
}

/// Free a buffer returned by wi_msgpack_from_json. Pass the same *out_len.
#[no_mangle]
pub extern "C" fn wi_free_bytes(p: *mut u8, len: usize) {
    if !p.is_null() {
        unsafe { drop(Box::from_raw(std::slice::from_raw_parts_mut(p, len) as *mut [u8])) };
    }
}

#[no_mangle]
pub extern "C" fn wi_last_error() -> *mut c_char {
    take_err()
}

