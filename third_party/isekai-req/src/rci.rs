//! Engine 3: rust-curl-impersonate, opened at runtime with dlopen.
//!
//! Cargo refuses both stacks in one crate: `wreq` and rust-curl-impersonate each
//! pull a `btls-sys`, and `links = "boringssl"` may appear only once per graph.
//! So the second BoringSSL ships in its own .so and is opened with RTLD_LOCAL,
//! which keeps its symbols out of the global namespace (no interposition with
//! the BoringSSL already inside libisekai_req.so).
//!
//! Cookies stay in OUR jar: the Cookie header is built from it, and Set-Cookie
//! comes back to the caller's jar like the libcurl engine. `discard_cookies` is
//! forced on because rust-curl-impersonate's own jar sends every cookie to every
//! host (it ignores the URI in `CookieStore::cookies`).

use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::sync::{Mutex, OnceLock};

use serde_json::{json, Map, Value};

use crate::Sent;

type Ptr = *mut c_void;

const RTLD_NOW: c_int = 2;
const RTLD_LOCAL: c_int = 0;

extern "C" {
    fn dlopen(filename: *const c_char, flags: c_int) -> Ptr;
    fn dlsym(handle: Ptr, symbol: *const c_char) -> Ptr;
    fn dlerror() -> *mut c_char;
    fn dladdr(addr: *const c_void, info: *mut DlInfo) -> c_int;
}

#[repr(C)]
struct DlInfo {
    dli_fname: *const c_char,
    dli_fbase: Ptr,
    dli_sname: *const c_char,
    dli_saddr: Ptr,
}

/// Directory of this .so, so a shipped app finds the sibling engine 3 library
/// without an rpath or a CWD dependency.
fn self_dir() -> Option<std::path::PathBuf> {
    let mut info = DlInfo {
        dli_fname: std::ptr::null(),
        dli_fbase: std::ptr::null_mut(),
        dli_sname: std::ptr::null(),
        dli_saddr: std::ptr::null_mut(),
    };
    if unsafe { dladdr(self_dir as *const c_void, &mut info) } == 0 || info.dli_fname.is_null() {
        return None;
    }
    let path = unsafe { CStr::from_ptr(info.dli_fname) }.to_string_lossy().into_owned();
    std::path::Path::new(&path).parent().map(|p| p.to_path_buf())
}

const RCI_NAMES: [&str; 2] = ["librust_curl_impersonate_ffi.so", "librci.so"];

fn dl_error() -> String {
    let p = unsafe { dlerror() };
    if p.is_null() {
        return String::new();
    }
    unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
}

struct Lib {
    path: String,
    client_new: unsafe extern "C" fn(*const c_char, *const c_char) -> Ptr,
    client_free: unsafe extern "C" fn(Ptr),
    request_with: unsafe extern "C" fn(Ptr, *const c_char, *const c_char, *const c_char, *const c_char) -> *mut c_char,
    request: unsafe extern "C" fn(Ptr, *const c_char, *const c_char, *const u8, usize) -> *mut c_char,
    string_free: unsafe extern "C" fn(*mut c_char),
    last_error: unsafe extern "C" fn() -> *mut c_char,
    profiles: unsafe extern "C" fn() -> *mut c_char,
}

unsafe fn sym<T: Copy>(h: Ptr, name: &str) -> Result<T, String> {
    let c = CString::new(name).expect("symbol name");
    let p = dlsym(h, c.as_ptr());
    if p.is_null() {
        return Err(format!("missing symbol {name}: {}", dl_error()));
    }
    Ok(std::mem::transmute_copy(&p))
}

fn open() -> Result<Lib, String> {
    let mut names: Vec<String> = Vec::new();
    if let Ok(p) = std::env::var("ISEKAI_RCI_LIB") {
        if !p.is_empty() {
            names.push(p);
        }
    }
    let dir = self_dir();
    for n in RCI_NAMES {
        if let Some(d) = &dir {
            names.push(d.join(n).to_string_lossy().into_owned());
        }
        names.push(format!("./{n}"));
        names.push(n.to_string());
    }
    let mut tried = Vec::new();
    crate::logx!(crate::LOG_DEBUG, "rci: searching {} candidate path(s)", names.len());
    for name in names {
        let c = CString::new(name.clone()).expect("lib path");
        let h = unsafe { dlopen(c.as_ptr(), RTLD_NOW | RTLD_LOCAL) };
        if h.is_null() {
            let why = dl_error();
            crate::logx!(crate::LOG_DEBUG, "rci: dlopen {name} failed: {why}");
            tried.push(format!("{name}: {why}"));
            continue;
        }
        crate::logx!(crate::LOG_INFO, "rci: dlopen {name} ok (RTLD_LOCAL)");
        let lib = unsafe {
            Lib {
                path: name,
                client_new: sym(h, "rci_client_new_with_options")?,
                client_free: sym(h, "rci_client_free")?,
                request_with: sym(h, "rci_request_with")?,
                request: sym(h, "rci_request")?,
                string_free: sym(h, "rci_string_free")?,
                last_error: sym(h, "rci_last_error")?,
                profiles: sym(h, "rci_profiles")?,
            }
        };
        return Ok(lib);
    }
    Err(format!(
        "rust-curl-impersonate not loadable (set ISEKAI_RCI_LIB to its .so); tried {}",
        tried.join("; ")
    ))
}

fn lib() -> Result<&'static Lib, String> {
    static LIB: OnceLock<Result<Lib, String>> = OnceLock::new();
    match LIB.get_or_init(open) {
        Ok(l) => Ok(l),
        Err(e) => Err(e.clone()),
    }
}

/// Diagnostic: {"loaded":true,"path":"..."} or {"loaded":false,"error":"..."}.
pub fn status() -> String {
    match lib() {
        Ok(l) => json!({"loaded": true, "path": l.path}).to_string(),
        Err(e) => json!({"loaded": false, "error": e}).to_string(),
    }
}

/// Forward the rust-curl-impersonate profile list (48 presets + captured records).
pub fn profiles() -> Result<String, String> {
    let l = lib()?;
    let p = unsafe { (l.profiles)() };
    if p.is_null() {
        return Err("rci_profiles returned NULL".into());
    }
    let s = unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned();
    unsafe { (l.string_free)(p) };
    Ok(s)
}

/// One client = one fingerprint. Handle is serialised: rust-curl-impersonate's
/// C ABI does not promise concurrent requests on one handle.
pub struct Client {
    lib: &'static Lib,
    handle: Mutex<Ptr>,
}

unsafe impl Send for Client {}
unsafe impl Sync for Client {}

impl Drop for Client {
    fn drop(&mut self) {
        let h = *self.handle.lock().unwrap_or_else(|e| e.into_inner());
        if !h.is_null() {
            unsafe { (self.lib.client_free)(h) };
        }
    }
}

pub fn new(profile: &str, options_json: Option<&str>) -> Result<Client, String> {
    let l = lib()?;
    // Pass their options through untouched: the accepted key set differs per ABI
    // version (v0.3.0 rejects e.g. discard_cookies), so an unknown key must be
    // their error, not ours.
    let text = match options_json {
        Some(s) if !s.trim().is_empty() => {
            match serde_json::from_str::<Value>(s) {
                Ok(Value::Object(_)) => s.to_string(),
                Ok(_) => return Err("rci options must be a JSON object".into()),
                Err(e) => return Err(format!("rci options: {e}")),
            }
        }
        _ => "{}".to_string(),
    };
    let opts = CString::new(text).map_err(|_| "options contain NUL".to_string())?;
    let prof = CString::new(profile).map_err(|_| "profile contains NUL".to_string())?;
    let handle = unsafe { (l.client_new)(prof.as_ptr(), opts.as_ptr()) };
    if handle.is_null() {
        let p = unsafe { (l.last_error)() };
        // rci_last_error is a const char* owned by the library's thread-local
        // (valid until its next call): copying it is fine, freeing it is a
        // double free when that TLS destructor runs at thread exit.
        let why = if p.is_null() {
            "unknown profile".to_string()
        } else {
            unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
        };
        return Err(format!("rci: {why}"));
    }
    Ok(Client { lib: l, handle: Mutex::new(handle) })
}

fn hex_decode(s: &str) -> Result<Vec<u8>, String> {
    if s.len() % 2 != 0 {
        return Err("rci: odd-length hex body".into());
    }
    (0..s.len())
        .step_by(2)
        .map(|i| u8::from_str_radix(&s[i..i + 2], 16).map_err(|_| "rci: body is not hex".to_string()))
        .collect()
}

/// One request through rust-curl-impersonate. `opts` per-request proxy/timeout
/// is rejected: their ABI only takes them at client construction.
pub fn send(
    client: &Client,
    jar: &wreq::cookie::Jar,
    method: &str,
    url: &str,
    headers: &[(String, String)],
    body: Option<&[u8]>,
    opts: *const crate::IsekaiOpts,
) -> Result<Sent, String> {
    if unsafe { opts.as_ref() }.is_some() {
        return Err("rci: proxy/timeout are client-level; pass them in isekai_rci_new options_json".into());
    }
    let l = client.lib;
    let mut hdrs: Vec<(String, String)> = headers.to_vec();
    let has_cookie = hdrs.iter().any(|(k, _)| k.eq_ignore_ascii_case("cookie"));
    if !has_cookie {
        let pairs: Vec<String> = jar.matches(url).map(|c| format!("{}={}", c.name(), c.value())).collect();
        crate::logx!(crate::LOG_DEBUG, "rci: jar sent {} cookie(s) to {url}", pairs.len());
        if !pairs.is_empty() {
            hdrs.push(("Cookie".into(), pairs.join("; ")));
        }
    }
    let hdr_json = CString::new(
        Value::Array(hdrs.iter().map(|(k, v)| json!([k, v])).collect()).to_string(),
    )
    .map_err(|_| "header contains NUL".to_string())?;
    let m = CString::new(method).map_err(|_| "method contains NUL".to_string())?;
    let u = CString::new(url).map_err(|_| "url contains NUL".to_string())?;
    let binary = body.map(|b| b.contains(&0)).unwrap_or(false);
    let body_text = match body {
        Some(b) if !binary => Some(CString::new(b).map_err(|_| "body contains NUL".to_string())?),
        _ => None,
    };
    let raw_ptr = {
        let h = client.handle.lock().unwrap_or_else(|e| e.into_inner());
        unsafe {
            match (binary, body) {
                // rci_request has no per-request headers; keep the caller honest.
                (true, Some(_)) if !hdrs.is_empty() => {
                    return Err("rci: binary body (interior NUL) cannot carry per-request headers".into());
                }
                (true, Some(b)) => (l.request)(*h, m.as_ptr(), u.as_ptr(), b.as_ptr(), b.len()),
                (_, _) => (l.request_with)(
                    *h,
                    m.as_ptr(),
                    u.as_ptr(),
                    hdr_json.as_ptr(),
                    body_text.as_ref().map(|c| c.as_ptr()).unwrap_or(std::ptr::null()),
                ),
            }
        }
    };
    if raw_ptr.is_null() {
        return Err("rci: request returned NULL".into());
    }
    let text = unsafe { CStr::from_ptr(raw_ptr) }.to_string_lossy().into_owned();
    unsafe { (l.string_free)(raw_ptr) };
    let v: Value = serde_json::from_str(&text).map_err(|e| format!("rci: bad response JSON: {e}"))?;
    if let Some(err) = v.get("error").and_then(|e| e.as_str()) {
        return Err(format!("rci: {err}"));
    }
    let status = v.get("status").and_then(|s| s.as_i64()).unwrap_or(0);
    let final_url = v.get("url").and_then(|s| s.as_str()).unwrap_or(url).to_string();
    let mut map = Map::new();
    let mut set_cookie = Vec::new();
    if let Some(list) = v.get("headers").and_then(|h| h.as_array()) {
        for pair in list {
            let (Some(name), Some(value)) = (
                pair.get(0).and_then(|s| s.as_str()),
                pair.get(1).and_then(|s| s.as_str()),
            ) else {
                continue;
            };
            if name.eq_ignore_ascii_case("set-cookie") {
                set_cookie.push(value.to_string());
            }
            map.insert(name.to_ascii_lowercase(), json!(value));
        }
    }
    let body_text_out = v.get("body").and_then(|b| b.as_str()).unwrap_or("");
    let bytes = if v.get("body_is_text").and_then(|b| b.as_bool()).unwrap_or(true) {
        body_text_out.as_bytes().to_vec()
    } else {
        hex_decode(body_text_out)?
    };
    Ok(Sent { status, url: final_url, headers: map, set_cookie, body: bytes })
}
