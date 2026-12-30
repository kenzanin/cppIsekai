function readerPage() {
  // /read/<plugin>/<slug..>?ch=&page=&mode=&dir= -- 3.2's resume seeds
  // page/mode/dir; without them: first page, paged rtl (long-strip default).
  const parts = location.pathname.split('/').filter(Boolean);
  return {
    plugin: decodeURIComponent(parts[1] || ''),
    slug: decodeURIComponent(parts.slice(2).join('/')) || '',
    ch: 1, chId: '', pages: [], prev_ch: 0, next_ch: 0, prev_ch_id: '', next_ch_id: '',
    page: 1, mode: 'paged', dir: 'ltr', zoom: 'fit-w', zoomPct: 100, wheelAt: 0,
    pairFrom: 1, _prevMode: '',
    navShown: false, done: false,
    // Display title for the bottom bar; read from a data-* attribute so
    // mustache escaping never leaves HTML entities inside a JS string.
    mangaTitle: document.querySelector('[data-manga-title]')?.dataset.mangaTitle || '',
    seen: [], okList: [], err: '', io: null, chaptersList: [],
    _prefetch: new Map(), _reqToken: 0, _chaptersReady: null, t: null,
    spacer: 'data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7',
    async boot() {
      const q = new URLSearchParams(location.search);
      // seed: stored position (window.RESUME: ch/page/mode/dir),
      // then ?ch and ?page override, then JS defaults (ch 1, paged rtl).
      const resumeCh = Number(RESUME.ch);
      this.ch = Number.isFinite(resumeCh) ? Math.max(0, resumeCh) : 1;
      this.page = Number(RESUME.page) || 1;
      // jump-to-ch always starts at page 1; only the same-chapter resume keeps a page
      const qChRaw = q.get('ch');
      const qCh = qChRaw === null || qChRaw === '' ? NaN : Number(qChRaw);
      if (RESUME.mode) this.mode = RESUME.mode;
      if (RESUME.dir) this.dir = RESUME.dir;
      if (RESUME.zoom) { this.applyZoomSeed(RESUME.zoom); }
      if (Number.isFinite(qCh)) {
        this.ch = Math.max(0, qCh);
        const resume = Number(RESUME.ch);
        if (!q.get('page') && this.ch !== resume) this.page = 1; // different chapter => restart at p1
      }
      if (q.get('mode')) this.mode = q.get('mode');
      if (q.get('dir')) this.dir = q.get('dir');
      if (q.get('page')) this.page = Number(q.get('page')) || 1;
      if (q.get('zoom')) this.applyZoomSeed(q.get('zoom'));
      // entering spread keeps the reader's page as its pair's first page
      this._prevMode = this.mode;
      // chapter list is needed once for position-write id resolution; pages load per chapter
      this._chaptersReady = fetch(`/api/chapters/${encodeURIComponent(this.plugin)}/${encodeURIComponent(this.slug)}`)
        .then(r => r.json())
        .then(c => { this.chaptersList = c.data || []; })
        .catch(e => { this.err = String(e); });
      window.addEventListener('popstate', () => this._onPop());
      await this.loadChapter(this.ch, this.page, {push: false, chId: q.get('ch_id') || ''});
    },
    // fetch (or reuse prefetched) one chapter's pages and swap content in place; no document reload.
    // Navigation always targets a chapter id: the exact release the detail row
    // linked, a neighbour id, the dropdown entry, or the server echo of what it
    // resolved for a number (p.ch_id). Number-only links still work (first
    // number match) for backward compatibility.
    async loadChapter(n, page, opts) {
      const push = !opts || opts.push !== false;
      const chId = (opts && 'chId' in opts) ? opts.chId : this.chId;
      // flush any pending position POST against the OLD chapter before ch/chId change
      if (this.t) { clearTimeout(this.t); this.t = null; this.save(); }
      const token = ++this._reqToken;
      const cached = chId ? this._prefetch.get(chId) : null;
      if (chId) this._prefetch.delete(chId);
      let p;
      try {
        const suffix = chId ? `?ch_id=${encodeURIComponent(chId)}` : '';
        p = cached || await fetch(`/api/pages/${encodeURIComponent(this.plugin)}/${encodeURIComponent(this.slug)}/${n}${suffix}`).then(r => r.json());
      } catch (e) { this.err = String(e); return; }
      await this._chaptersReady;
      if (token !== this._reqToken) return; // stale response: a newer switch is in flight
      if (!p || !Array.isArray(p.pages)) { this.err = (p && p.error) || 'load failed'; return; }
      this.ch = n;
      this.page = Math.max(1, Math.min(page || 1, p.pages.length));
      this.pairFrom = this.pairing ? Math.max(1, this.page) : 1; // the landing page opens its own pair
      this.pages = p.pages;
      this.prev_ch = p.prev_ch || 0;
      this.next_ch = p.next_ch || 0;
      this.prev_ch_id = p.prev_ch_id || '';
      this.next_ch_id = p.next_ch_id || '';
      // The server echoes the chapter id it served; trust it over the request
      // fallback so prev/prefetch keep matching the row even for a number-only URL.
      this.chId = p.ch_id || chId || '';
      this.err = '';
      this.done = false;
      this.seen = [];
      this.okList = [];
      if (this.io) this.io.disconnect();
      this.io = new IntersectionObserver(
          es => es.forEach(e => e.isIntersecting && this.mark(+e.target.dataset.vi)),
          {rootMargin: '400px'});
      if (push) history.pushState({ch: n, page: this.page, chId: this.chId}, '', this.chUrl(n, this.page, this.chId));
      this.$nextTick(() => { this.observe(); this.preload(); this._resetScroll(); this._prefetchAdjacent(); });
    },
    _onPop() {
      const q = new URLSearchParams(location.search);
      const n = Number(q.get('ch'));
      const cid = q.get('ch_id') || '';
      if (!Number.isFinite(n)) return;
      const page = Number(q.get('page')) || 1;
      if (n === this.ch && cid === this.chId) { this.goto_page(page); return; }
      this.loadChapter(n, page, {push: false, chId: cid});
    },
    // prefetch the adjacent chapters' page lists (next first, then previous), keyed by chapter id
    _prefetchAdjacent() {
      const list = [];
      if (this.next_ch_id) list.push({id: this.next_ch_id, n: this.next_ch});
      if (this.prev_ch_id) list.push({id: this.prev_ch_id, n: this.prev_ch});
      for (const {id, n} of list) {
        if (this._prefetch.has(id)) continue;
        fetch(`/api/pages/${encodeURIComponent(this.plugin)}/${encodeURIComponent(this.slug)}/${n}?ch_id=${encodeURIComponent(id)}`)
          .then(r => r.json())
          .then(p => {
            if (!Array.isArray(p.pages)) return;
            this._prefetch.set(id, p);
            const keep = new Set([this.chId, this.next_ch_id, this.prev_ch_id]);
            for (const k of [...this._prefetch.keys()]) if (!keep.has(k)) this._prefetch.delete(k);
          })
          .catch(() => {});
      }
    },
    // --- layout: one screen = one view; page is the view's first page number.
    // Pairing is anchored at pairFrom: the page open when spread mode was entered leads
    // its own pair, so [3,4] [5,6] ... (paged page 3 -> spread stays on 3,4). Pages before
    // the anchor keep plain (1,2) (3,4) pairing so nothing is lost or stacked into one
    // giant view; fresh chapters and non-spread modes anchor at 1.
    get pairing() { return this.mode === 'spread-h' || this.mode === 'spread-v'; },
    get nLead() { // parity views covering pages 1 .. pairFrom-1
      const end = Math.max(0, Math.min(this.pairFrom, this.pages.length + 1) - 1);
      return this.pairing ? Math.ceil(end / 2) : 0;
    },
    get views() {
      if (!this.pairing) return this.pages.map(u => [u]);
      const v = [], end = Math.max(0, Math.min(this.pairFrom, this.pages.length + 1) - 1);
      let i = 0;
      while (i + 2 <= end) { v.push(this.pages.slice(i, i + 2)); i += 2; }
      if (i < end) { v.push(this.pages.slice(i, end)); i = end; }
      for (; i < this.pages.length; i += 2) v.push(this.pages.slice(i, i + 2));
      return v;
    },
    firstOf(i) { // page number that opens view i
      if (!this.pairing) return i + 1;
      const n = this.nLead;
      return i < n ? 2 * i + 1 : this.pairFrom + 2 * (i - n);
    },
    viewOf(p) { // view holding page p (rounds back to that view's first page)
      if (!this.pairing) return p - 1;
      return p < this.pairFrom ? Math.floor((p - 1) / 2) : this.nLead + Math.floor((p - this.pairFrom) / 2);
    },
    cur() { return Math.max(0, Math.min(this.viewOf(this.page), this.views.length - 1)); },
    label() {
      if (!this.pages.length) return '';
      const f = this.firstOf(this.cur());
      const last = f + this.views[this.cur()].length - 1;
      return (last > f ? `p ${f}\u2013${last}` : `p ${f}`) + ` / ${this.pages.length}p`;
    },
      applyZoomSeed(z) { // 'fit-h' | 'fit-w' | '1:1' | 'custom:NN' | 'custom'
        if (typeof z === 'string' && z.indexOf('custom:') === 0) {
          const pct = Number(z.slice(7));
          this.zoom = 'custom';
          this.zoomPct = Number.isFinite(pct) ? Math.min(400, Math.max(25, Math.round(pct))) : 100;
        } else if (z === 'custom') {
          this.zoom = 'custom';
          const pct = this.currentZoomPct();
          this.zoomPct = pct ? Math.min(400, Math.max(25, Math.round(pct))) : 100;
        } else if (z === 'fit-w' || z === 'fit-h' || z === '1:1') {
          this.zoom = z;
          // Determine the actual on‑screen zoom for this mode (fit‑w/h may already enlarge the image).
          const pct = this.currentZoomPct();
          this.zoomPct = pct ? Math.min(400, Math.max(25, Math.round(pct))) : 100;
        }
      },
      // Effective scale of the on-screen image, %: clientWidth / naturalWidth (0 if not measurable).
      currentZoomPct() {
        const img = this.$root.querySelector(`[data-vi="${this.cur()}"] img`);
        if (!img || !img.naturalWidth || !img.clientWidth) return 0;
        return Math.round((img.clientWidth / img.naturalWidth) * 100);
      },
    zoomSeed() { return this.zoom === 'custom' ? 'custom:' + Math.round(this.zoomPct) : this.zoom; },
    formatChapterLabel(c) { // 'ch N — Title'; hidden (skip flag) earns a leading '*'; cap keeps the open dropdown list sane (closed state truncates via CSS)
      const t = 'ch ' + c.number + (c.title ? ' \u2014 ' + c.title : '');
      const capped = t.length > 64 ? t.slice(0, 63) + '\u2026' : t;
      return (c.flags & 2) === 2 ? '*' + capped : capped;
    },
    chUrl(n, page, chId) {
      const q = new URLSearchParams({ch: String(n), mode: this.mode, dir: this.dir, zoom: this.zoomSeed()});
      if (chId) q.set('ch_id', chId);
      if (page) q.set('page', String(page));
      return `/read/${encodeURIComponent(this.plugin)}/${encodeURIComponent(this.slug)}?${q}`;
    },
    // --- navigation
    step(d) {
      const i = this.cur() + d;
      if (i < 0) {
        if (this.prev_ch_id) {
          // land on the LAST page of the previous chapter; the prefetched list tells us the count
          const cached = this._prefetch.get(this.prev_ch_id);
          const last = cached ? cached.pages.length : 9999; // the route clamps to the last page
          this.loadChapter(this.prev_ch, last, {chId: this.prev_ch_id});
        }
        return;
      }
      if (i >= this.views.length) {
        if (this.next_ch_id) { this.loadChapter(this.next_ch, 1, {chId: this.next_ch_id}); }
        else { this.done = true; }
        return;
      }
      this.page = this.firstOf(i);
      this.persist(); // 3.3: debounced position POST on view change
      this.$nextTick(() => { this.preload(); this._resetScroll(); });
    },
    goto_page(n) {
      if (n < 1 || n > this.pages.length) return;
      this.page = this.firstOf(this.viewOf(n));
      this.persist();
      this.$nextTick(() => {
        this.preload();
        if (this.mode !== 'webtoon') { this._resetScroll(); return; }
        const el = this.$root.querySelector(`[data-vi="${this.cur()}"]`);
        if (el) el.scrollIntoView();
      });
    },
    gotoChapter(id) {
      const e = (this.chaptersList || []).find(c => String(c.id) === String(id));
      if (!e) return;
      this.loadChapter(Number(e.number), 1, {chId: String(e.id)});
    },
    wheel(e) {
      const shell = this.$root.querySelector('[data-shell]');
      if (shell && shell.scrollHeight > shell.clientHeight + 2) {
        shell.scrollTop += e.deltaY; // overlays eat native wheel; scroll shell manually
        return;
      }
      if (this.mode === 'webtoon') return; // body handles it
      if (this.zoom !== 'fit-h') return;   // no overflow left: nothing to do
      const d = e.deltaY > 8 ? 1 : e.deltaY < -8 ? -1 : 0;
      if (!d) return;
      const now = Date.now();
      if (this.wheelAt && now - this.wheelAt < 180) return; // debounce trackpad inertia
      this.wheelAt = now;
      this.step(d);
    },
    // Entering custom adopts the on-screen scale as the base, so +/- continues
    // from the size the user actually sees (fit-w on a wide screen may be ~140%).
    _adoptVisibleZoom() {
      if (this.zoom === 'custom') return;
      const pct = this.currentZoomPct();
      if (pct) this.zoomPct = Math.min(400, Math.max(25, pct));
    },
    zoomIn() { this._adoptVisibleZoom(); this.zoom = 'custom'; this.zoomPct = Math.min(400, this.zoomPct + 15); this.persist(); },
    zoomOut() { this._adoptVisibleZoom(); this.zoom = 'custom'; this.zoomPct = Math.max(25, this.zoomPct - 15); this.persist(); },
    _scroller() { // the element that actually scrolls: the shell pane in paged/spread, the document in webtoon
      if (this.mode === 'webtoon') return document.scrollingElement || document.documentElement;
      const shell = this.$root.querySelector('[data-shell]');
      if (shell && shell.scrollHeight > shell.clientHeight + 2) return shell;
      return document.scrollingElement || document.documentElement;
    },
    _scrollBy(f) { const sc = this._scroller(); sc.scrollBy({top: f * sc.clientHeight}); },
    _atEdge(d) {
      const sc = this._scroller();
      if (sc.scrollHeight <= sc.clientHeight + 2) return true; // nothing to pan: page instead
      return d > 0 ? sc.scrollTop + sc.clientHeight >= sc.scrollHeight - 2 : sc.scrollTop <= 2;
    },
    _vscroll(d) { // Arrow Up/Down pan the image; at the edge they turn the page
      if (this._atEdge(d)) { this.step(d); return; }
      const sc = this._scroller();
      sc.scrollBy({top: d * Math.round(sc.clientHeight * 0.8)});
    },
    _resetScroll() { const shell = this.$root.querySelector('[data-shell]'); if (shell) shell.scrollTop = 0;
      if (this.mode === 'webtoon' && document.scrollingElement) document.scrollingElement.scrollTop = 0; },
    keys(e) {
      if (e.key === 'Escape' && this.done) { this.done = false; return; }
      if (/^(SELECT|INPUT|TEXTAREA)$/.test(e.target.tagName)) return; // form controls first, always
      if (e.key === '+' || e.key === '=') { e.preventDefault(); this.zoomIn(); return; }
      if (e.key === '-') { e.preventDefault(); this.zoomOut(); return; }
      if (e.key === '0') { e.preventDefault(); this.zoom = 'custom'; this.zoomPct = 100; this.persist(); return; }
      const s = this.dir === 'rtl' ? -1 : 1; // RTL flips horizontal arrows (manga reads right-to-left)
      if (this.mode === 'webtoon') {
        // ArrowLeft/Right = prev/next page; Up/Down scroll the strip (the default action is not reliable here)
        if (e.key === 'ArrowRight') { e.preventDefault(); this.goto_page(this.page + 1); }
        else if (e.key === 'ArrowLeft') { e.preventDefault(); this.goto_page(this.page - 1); }
        else if (e.key === 'ArrowDown') { e.preventDefault(); this._scrollBy(0.15); }
        else if (e.key === 'ArrowUp') { e.preventDefault(); this._scrollBy(-0.15); }
        else if (e.key === ' ') { e.preventDefault(); this._scrollBy(e.shiftKey ? -0.9 : 0.9); }
        else if (e.key === 'PageDown') { e.preventDefault(); this._scrollBy(0.9); }
        else if (e.key === 'PageUp') { e.preventDefault(); this._scrollBy(-0.9); }
        else if (e.key === 'Home') { e.preventDefault(); this.goto_page(1); }
        else if (e.key === 'End') { e.preventDefault(); this.goto_page(this.pages.length); }
        return;
      }
      if (e.key === 'ArrowRight') { e.preventDefault(); this.step(s); }
      else if (e.key === ' ') { e.preventDefault(); this.step(e.shiftKey ? -1 : 1); } // Space pages (Shift reverses)
      else if (e.key === 'ArrowLeft') { e.preventDefault(); this.step(-s); }
      else if (e.key === 'ArrowDown') { e.preventDefault(); this._vscroll(1); }
      else if (e.key === 'ArrowUp') { e.preventDefault(); this._vscroll(-1); }
      else if (e.key === 'PageDown') { e.preventDefault(); this.step(1); }
      else if (e.key === 'PageUp') { e.preventDefault(); this.step(-1); }
      else if (e.key === 'Home') { e.preventDefault(); this.goto_page(1); }
      else if (e.key === 'End') { e.preventDefault(); this.goto_page(this.pages.length); }
    },
    zoomPresetChanged() { // presets always reset; 'custom' keeps the +/- percentage
      if (this.zoom !== 'custom') this.zoomPct = 100;
      this.persist();
    },
    modeChanged() { // re-paired views: keep page, reseed observers, realign scroll
      const wasPairing = this._prevMode === 'spread-h' || this._prevMode === 'spread-v';
      // paged/webtoon -> spread: the open page leads its pair (page 3 gives [3,4] [5,6] ...).
      // spread h <-> v keeps the pairing that is already on screen.
      if (this.pairing && !wasPairing) this.pairFrom = Math.max(1, this.page);
      if (!this.pairing) this.pairFrom = 1;
      this._prevMode = this.mode;
      this.persist();
      this.$nextTick(() => {
        this.observe();
        this.preload();
        if (this.mode !== 'webtoon') return;
        const el = this.$root.querySelector(`[data-vi="${this.cur()}"]`);
        if (el) el.scrollIntoView();
      });
    },
    // --- lazy loading: webtoon via observer, paged/spread via neighbours
    mark(i) { if (!this.seen.includes(i)) this.seen.push(i); },
    loaded(i) { return this.seen.indexOf(i) >= 0; },
    // per-URL decode tracking: keyed by url, so regrouping into pairs/spreads
    // never invalidates it (unlike per-view counters).
    imgErr: '',
    imgErrCopied: false,
    ok(u) { if (u !== this.spacer && !this.okList.includes(u)) this.okList.push(u); },
    async explainImg(u, ev) {
      const el = ev && ev.target;
      const src = (el && el.src) ? el.src : u;
      try {
        const r = await fetch(src, { headers: { 'Accept': 'application/json' } });
        const ct = r.headers.get('content-type') || '';
        let body = '';
        if (ct.includes('application/json')) {
          const j = await r.json();
          body = JSON.stringify(j, null, 2);
        } else {
          body = (await r.text()).slice(0, 1200);
        }
        this.imgErr = `GET ${src}\nHTTP ${r.status}\n${body || '(no body)'}`;
      } catch (e) {
        this.imgErr = `GET ${src}\nrequest failed: ${e && e.message ? e.message : e}`;
      }
      this.imgErrCopied = false;
    },
    async copyImgErr() {
      try { await navigator.clipboard.writeText(this.imgErr || ''); this.imgErrCopied = true; }
      catch (_) { this.imgErrCopied = false; }
    },
    // REQ-8: one retry per failed page image, after the host has scheduled its
    // silent page-list re-parse; only page urls (with ch_id) get the second
    // chance, once per element.
    _retryTried: new Set(),
    retry(u, ev) {
      if (this._retryTried.has(u)) { this.explainImg(u, ev); return true; }
      const el = ev.target;
      if (!el || !el.src || !el.src.includes('ch_id=')) { this.explainImg(u, ev); return true; }
      this._retryTried.add(u);
      setTimeout(() => {
        const fresh = new URL(el.src);
        fresh.searchParams.set('r', Date.now()); // force the refetch past browser cache
        el.src = fresh.toString();
      }, 1500);
      return true;
    },
    viewReady(i) { return this.loaded(i) && this.views[i].every(u => this.okList.includes(u)); },
    busy() { return this.pages.length > 0 && this.mode !== 'webtoon' && !this.viewReady(this.cur()); },
    preload() {
      if (this.mode === 'webtoon') return;
      const i = this.cur();
      this.mark(i - 1); this.mark(i); this.mark(i + 1);
    },
    observe() { if (this.io) this.$root.querySelectorAll('[data-vi]').forEach(el => this.io.observe(el)); },
    track() { // webtoon: topmost visible row is the page
      if (this.mode !== 'webtoon') return;
      for (const el of this.$root.querySelectorAll('[data-vi]')) {
        if (el.getBoundingClientRect().bottom > 64) {
          const p = this.firstOf(+el.dataset.vi);
          if (p !== this.page) { this.page = p; this.persist(); }
          return;
        }
      }
    },
    persist() { // 3.3: ~300ms debounce -- rapid paging and mode/dir switches coalesce into one POST (the POST is also the worker nudge, D4)
      clearTimeout(this.t);
      this.t = setTimeout(() => this.save(), 300);
    },
    async save() { // fires once, with the page/mode/dir as of 300ms after the last change
      // URL mirrors the stored state (?ch=&page=&mode=&dir=&zoom=) so the address
      // bar always says which page is open; replaceState adds no history entry.
      history.replaceState({ch: this.ch, page: this.page, chId: this.chId}, '',
        this.chUrl(this.ch, this.page, this.chId));
      if (!this.chId) return;
      try {
        await fetch('/reader/position', {method: 'POST', headers: {'Content-Type': 'application/json'},
          body: JSON.stringify({plugin: this.plugin, manga: this.slug, chapter: this.chId,
                                chapter_number: this.ch, page: this.page, mode: this.mode, direction: this.dir, zoom: this.zoomSeed()})});
      } catch (e) { console.warn('position', e); }
    },
    // --- chrome
    shellClass() {
      if (this.mode === 'webtoon') return 'flex flex-col items-center gap-1 py-2';
      // fit-h centers and clips to the screen; wider/taller content scrolls
      if (this.zoom === 'fit-h') return 'flex items-center justify-center h-screen';
      return 'h-screen overflow-auto py-2 text-center';
    },
    viewClass() {
      if (this.mode === 'webtoon') return 'w-full';
      const col = this.mode === 'spread-v' ? 'flex-col ' : '';
      if (this.zoom === 'fit-h') {
        return this.mode === 'spread-v'
          ? 'flex flex-col items-center justify-center gap-1 h-full'
          : 'flex items-center justify-center gap-1 h-full'; // paged + spread-h; :dir mirrors pairs
      }
      return 'inline-flex ' + col + 'items-center justify-center gap-1 min-w-full min-h-full';
    },
    imgClass() {
      if (this.mode === 'webtoon') return 'w-full';
      switch (this.zoom) {
        case 'fit-w':
          if (this.mode === 'spread-h') return 'w-1/2 h-auto object-contain';
          return 'w-full h-auto object-contain'; // paged + spread-v
        case '1:1':
          return 'max-w-none max-h-none w-auto h-auto'; // natural size, scroll
        case 'custom':
          return 'max-w-none max-h-none w-auto h-auto'; // CSS zoom (view :style) scales this
        default: // fit-h
          return 'max-h-full max-w-full object-contain';
      }
    },
  };
}
