#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <quickjs.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Extract the single <script>...</script> block (the gridPage component).
std::string extract_script(const std::string& page) {
    const auto open = page.find("<script>");
    const auto close = page.find("</script>", open);
    if (open == std::string::npos || close == std::string::npos) {
        throw std::runtime_error("no <script> block in grid template");
    }
    auto script = page.substr(open + 8, close - open - 8);
    // Mustache placeholders in the component init are filled by SSR; use neutral values in JS tests.
    for (const auto& kv : std::vector<std::pair<std::string, std::string>>{
             {{"{{grid_pages}}", "1"}, {"{{grid_total}}", "5"}, {"{{saved_total_all}}", "5"},
              {"{{has_dup}}", "true"}, {"{{has_stats}}", "true"}, {"{{has_orphan}}", "false"}}}) {
        std::size_t pos = 0;
        while ((pos = script.find(kv.first, pos)) != std::string::npos) {
            script.replace(pos, kv.first.size(), kv.second);
            pos += kv.second.size();
        }
    }
    return script;
}

// Minimal browser shim for the server-driven gridPage component:
// window/document/localStorage/location/URLSearchParams + htmx.ajax/afterRequest.
const char* kShim = R"js(
function El(tag) {
  this.tagName = tag; this.children = []; this.style = {}; this.dataset = {}; this.value = '';
  this.parentElement = null; this._ev = {}; this._cls = {};
  var self = this;
  this.classList = {
    toggle: function(c, f) { if (f === undefined) { self._cls[c] = !self._cls[c]; } else { self._cls[c] = !!f; } },
    add: function(c) { self._cls[c] = true; }, remove: function(c) { delete self._cls[c]; },
    contains: function(c) { return !!self._cls[c]; }
  };
  this.appendChild = function(c) { self.children.push(c); c.parentElement = self; return c; };
  this.addEventListener = function(t, f) { (self._ev[t] = self._ev[t] || []).push(f); };
}
var __L = {}, __els = {}, __side = [], __reqs = [], __nextHeaders = {};
var window = { innerWidth: 1280, addEventListener: function(t, f) { (__L[t] = __L[t] || []).push(f); } };
var document = { body: new El('body'), getElementById: function(id) { return __els[id] || null; },
  querySelectorAll: function(sel) { if (sel === '#saved-cards > li') return __els['saved-cards'].children; if (sel === '[data-grid-plugin]') return __side.slice(); return []; } };
var location = { search: '', pathname: '/', origin: 'http://test' };
function URL(base) {
  var self = this, p = {};
  self.origin = (base && base.origin) || 'http://test'; self.pathname = (base && base.pathname) || '/';
  function parse(s) { var o = {}; String(s || '').replace(/^\?/, '').split('&').filter(Boolean).forEach(function(kv) { var a = kv.split('='); o[a[0]] = a[1] || ''; }); return o; }
  p = parse(base && base.search);
  Object.defineProperty(self, 'search', { get: function() { return self.searchParams.toString() ? '?' + self.searchParams.toString() : ''; }, set: function(v) { p = parse(v); } });
  self.searchParams = { set: function(k, v) { p[k] = String(v); }, toString: function() { return Object.keys(p).map(function(k) { return k + '=' + p[k]; }).join('&'); } };
}
URL.prototype.toString = function() { return this.origin + this.pathname + this.search; };
var __history = { url: '' };
var history = { replaceState: function(_s, _t, u) { __history.url = String(u); } };
var localStorage = { _s: {}, getItem: function(k) { return this._s[k] !== undefined ? this._s[k] : null; },
  setItem: function(k, v) { this._s[k] = String(v); } };
function URLSearchParams(s) {
  this.m = {}; var q = String(s || '').replace(/^\?/, '');
  if (q) q.split('&').forEach(function(p) { var kv = p.split('='); this.m[kv[0]] = kv[1] || ''; }, this);
}
URLSearchParams.prototype.get = function(k) { return k in this.m ? this.m[k] : null; };
URLSearchParams.prototype.has = function(k) { return k in this.m; };
var htmx = { ajax: function(verb, path, opts) {
  __reqs.push({ verb: verb, path: path, target: opts && opts.target, swap: opts && opts.swap });
} };
// Simulate the server's X-Grid-* response headers for the last htmx.ajax request.
function __respond(total, pages, page, perPage, path) {
  var h = { 'X-Grid-Total': String(total), 'X-Grid-Pages': String(pages),
            'X-Grid-Page': String(page), 'X-Grid-Per-Page': String(perPage) };
  var xhr = { getResponseHeader: function(k) { return h[k] || null; } };
  (document.body._ev['htmx:afterRequest'] || []).forEach(function(f) {
    f({ detail: { path: path || (__reqs.length ? __reqs[__reqs.length - 1].path : '/library/grid/cards'), xhr: xhr } });
  });
}
function __world(prefs, init) {
  __els = { 'saved-cards': new El('ul'), 'lib-q': new El('input') };
  __side = []; document.body = new El('body'); __L = {}; __reqs = []; __history.url = '';
  localStorage._s = {};
  if (prefs) localStorage.setItem('grid_prefs', JSON.stringify(prefs));
  return gridPage();
}
function __expect(cond, msg) { if (!cond) throw new Error(msg); }
)js";

class Qjs {
  public:
    Qjs() {
        rt = JS_NewRuntime();
        ctx = JS_NewContext(rt);
    }
    ~Qjs() {
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    std::string eval(const std::string& code, const char* name = "<gridjs>") {
        JSValue r = JS_Eval(ctx, code.c_str(), code.size(), name, JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(r)) {
            JSValue e = JS_GetException(ctx);
            std::string msg = "?";
            if (!JS_IsNull(e) && !JS_IsUndefined(e)) {
                size_t len = 0;
                const char* s = JS_ToCStringLen(ctx, &len, e);
                if (s != nullptr) msg.assign(s, len);
                JS_FreeCString(ctx, s);
                JSValue st = JS_GetPropertyStr(ctx, e, "stack");
                if (JS_IsString(st)) {
                    size_t sl = 0;
                    const char* ss = JS_ToCStringLen(ctx, &sl, st);
                    if (ss != nullptr) msg += " @ " + std::string(ss, sl);
                    JS_FreeCString(ctx, ss);
                }
                JS_FreeValue(ctx, st);
            }
            { std::ofstream dbg("/tmp/opencode/gridjs_fail.js", std::ios::binary); dbg << code; }
            JS_FreeValue(ctx, e);
            JS_FreeValue(ctx, r);
            throw std::runtime_error("js: " + msg);
        }
        size_t len = 0;
        const char* s = JS_ToCStringLen(ctx, &len, r);
        std::string out;
        if (s != nullptr) out.assign(s, len);
        JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, r);
        return out;
    }
    JSRuntime* rt = nullptr;
    JSContext* ctx = nullptr;
};

Qjs boot() {
    Qjs js;
    js.eval(kShim, "shim");
    js.eval(extract_script(slurp(CPPISEKAI_GRID_SRC)), "gridcomp");
    return js;
}

} // namespace

TEST_CASE("grid controller: SSR state does not trigger a redundant fetch") {
    auto js = boot();
    const auto out = js.eval(R"js(
(function(){
  location.search = '';
  const c = __world(null);
  c.init();
  __expect(__reqs.length === 0, 'init must not fetch the SSR page');
  __expect(c._sig === c.requestQuery(), 'signature initialized');
  __expect(c.requestQuery().indexOf('perPage=30') > 0, 'perPage sent to server');
  __expect(c.requestQuery().indexOf('sort=read&dir=desc') >= 0, 'default sort/dir sent');
  return 'ok';})()
)js");
    CHECK_MESSAGE(out == "ok", "ssr-init: ", out);
}

TEST_CASE("grid controller: dup chip, pin view and sort mutate the server query") {
    auto js = boot();
    const auto out = js.eval(R"js(
(function(){
  location.search = '';
  const c = __world(null);
  c.init();
  c.toggleDup();
  __expect(c.dup === true && c.sort === 'dup', 'dup chip engages cluster order');
  __expect(__reqs.length === 1 && __reqs[0].verb === 'GET', 'one htmx request');
  __expect(__reqs[0].target === '#saved-cards' && __reqs[0].swap === 'innerHTML', 'htmx target/swap');
  __expect(__reqs[0].path.indexOf('/library/grid/cards?') === 0, 'cards endpoint');
  __expect(__reqs[0].path.indexOf('dup=1') > 0 && __reqs[0].path.indexOf('sort=dup') > 0, 'dup in query');
  __respond(3, 1, 1, 30);
  __expect(c.total === 3 && c.pages === 1 && c.page === 1, 'headers update pager');
  __expect(__history.url === 'http://test/?sort=dup&dir=asc&dup=1', 'URL mirrors state, got ' + __history.url);
  c.toggleDup();
  __expect(c.dup === false && c.sort === 'read', 'chip off restores read');
  __expect(__reqs.length === 2, 'second request');
  c.togglePinned();
  __expect(__reqs[2].path.indexOf('pin=1') > 0, 'pin in query');
  c.setSort('title'); c.setSort('title'); // asc -> desc
  __expect(__reqs[4].path.indexOf('sort=title&dir=desc') > 0, 'sort/dir in query');
  return 'ok';})()
)js");
    CHECK_MESSAGE(out == "ok", "controls: ", out);
}

TEST_CASE("grid controller: prefs, URL restoration, events and stale response guard") {
    auto js = boot();
    const auto out = js.eval(R"js(
(function(){
  const c = __world({ v: 2, dup: true, sort: 'read' });
  c.init();
  __expect(c.dup === true && c.sort === 'dup', 'restored chip keeps cluster order');
  const p = JSON.parse(localStorage.getItem('grid_prefs'));
  __expect(p.v === 3 && p.dup === true && p.sort === 'dup', 'prefs normalized to v3');
  __expect(__reqs.length === 0, 'restored state matches SSR signature');
  location.search = '?q=zet&sort=title&dir=desc&f=done:show&pin=1';
  const c2 = __world({ v: 2, q: 'saved', sort: 'read' });
  c2.init();
  __expect(c2.q === 'zet' && c2.sort === 'title' && c2.sortDir.title === 'desc', 'URL beats prefs');
  __expect(c2.filterState.done === 'show' && c2.pinOnly === true, 'filters and pin from URL');
  __expect(__reqs.length === 0, 'fromUrl state matches SSR signature');

  __els['side-dup'] = new El('button'); __els['side-pin'] = new El('button');
  __L['grid:toggle-pin'][0]();
  __expect(c2.pinOnly === false && !__els['side-pin'].classList.contains('border-amber-500'), 'pin card toggles off from URL');
  __L['grid:toggle-dup'][0]();
  __expect(c2.dup === true && __els['side-dup'].classList.contains('border-violet-500'), 'dup card lights up');
  c2.syncSidebar();
  __expect(c2.dup === true, 'sidebar sync keeps dup state');

  // stale response from an outdated query must not clobber the pager
  const before = c2.requestQuery();
  c2.reset();
  __respond(999, 99, 99, 30, '/library/grid/cards?' + before);
  __expect(c2.total !== 999, 'stale headers ignored');
  __respond(2, 1, 1, 30);
  __expect(c2.total === 2 && c2.pages === 1 && c2.count === 2, 'current headers applied');
  return 'ok';})()
)js");
    CHECK_MESSAGE(out == "ok", "state: ", out);
}

TEST_CASE("grid controller: pager buttons and debounced search send the right query") {
    auto js = boot();
    const auto out = js.eval(R"js(
(function(){
  location.search = '';
  const c = __world(null);
  c.init();
  __respond(500, 17, 1, 30);
  c.page = 3; c.apply();
  __expect(__reqs[0].path.indexOf('page=3') > 0, 'page=3 in query');
  __respond(500, 17, 3, 30);
  __expect(c.page === 3 && c.pages === 17, 'headers keep page 3');
  c.q = 'sword'; c.page = 1; c.apply();
  __expect(__reqs[1].path.indexOf('q=sword') > 0, 'q in query');
  __expect(__reqs[1].path.indexOf('page=') < 0, 'page omitted for first page');
  c.filterState['new'] = 'show'; c.filterState['done'] = 'hide'; c.apply();
  __expect(__reqs[2].path.indexOf('f=new:show,done:hide') > 0, '3-state chips in query');
  c.reset();
  __expect(c.q === '' && c.filterState.new === 'off' && c.page === 1, 'reset clears state');
  __expect(__reqs[3].path.indexOf('f=') < 0, 'reset query has no filters');
  return 'ok';})()
)js");
    CHECK_MESSAGE(out == "ok", "pager-query: ", out);
}
