/* ==========================================================================
   Samsung NX1 · 7Hack 2026 — Interactive Application Engine (EN / KO Bilingual)
   Zero-dependency vanilla JS: i18n engine, Graph Canvas, 21,759 Files Explorer,
   651 Prefman Keys, st/libcapture Commands, OOTB Migration & 2026 Chart
   ========================================================================== */

(function () {
  'use strict';

  const STATE = {
    lang: 'en',
    theme: 'dark',
    dataCache: {},
    meta: null,
    fwData: null,
    prefData: null,
    stData: null,
    graphData: null,
    featuresData: null,
    compData: null,

    listenersBound: false,
    lastModalTrigger: null,

    // Firmware explorer state
    fwFiltered: [],
    fwPage: 1,
    fwPageSize: 50,
    fwSort: { col: 'key', dir: 'desc' },
    fwModalCurrentPath: '',

    // Prefman explorer state
    prefFiltered: [],
    prefPage: 1,
    prefPageSize: 50,

    // Capture ops state
    capPrefix: 'ALL',

    // SD-boot extension & research section state
    activeMigration: 'S0',
    exploitFilter: 'all',
    waveFilter: 'all',

    // Competitor state
    compFilter: 'all'
  };

  const DOMAIN_COLORS = {
    silicon: { color: '#38BDF8', pillBg: 'rgba(56,189,248,0.16)' },
    partitions: { color: '#22D3EE', pillBg: 'rgba(34,211,238,0.16)' },
    boot: { color: '#60A5FA', pillBg: 'rgba(96,165,250,0.16)' },
    daemons: { color: '#10B981', pillBg: 'rgba(16,185,129,0.16)' },
    libraries: { color: '#F59E0B', pillBg: 'rgba(245,158,11,0.16)' },
    exploits: { color: '#A78BFA', pillBg: 'rgba(167,139,250,0.16)' },
    sevenhack: { color: '#F43F5E', pillBg: 'rgba(244,63,94,0.16)' }
  };

  const EDGE_META = {
    boot: { color: '#22D3EE' },
    ipc: { color: '#38BDF8' },
    storage: { color: '#94A3B8' },
    hardware: { color: '#10B981' },
    research: { color: '#A78BFA' },
    risk: { color: '#F43F5E' },
    mod: { color: '#F59E0B' }
  };

  const FILE_TYPE_ORDER = [
    'fw', 'bin', 'lib', 'sh', 'unit', 'udev', 'cfg', 'db', 'kmod', 'asset', 'doc', 'sym', 'dir'
  ];

  const SLP_COLORS = [
    '#38BDF8', '#22D3EE', '#10B981', '#60A5FA', '#A78BFA',
    '#C084FC', '#F59E0B', '#94A3B8', '#64748B', '#F43F5E'
  ];

  /* =========================================================================
     I18N & UTILITY HELPERS
     ========================================================================= */
  const $ = (sel, root = document) => root.querySelector(sel);
  const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));

  function getLangPack(lang) {
    const dict = window.NX1_I18N || {};
    return dict[lang] || dict.en || {};
  }

  function tr(key, vars) {
    const pack = getLangPack(STATE.lang);
    const enPack = getLangPack('en');
    let out = pack[key] !== undefined ? pack[key] : (enPack[key] !== undefined ? enPack[key] : key);
    if (typeof out === 'string' && vars) {
      Object.keys(vars).forEach(k => {
        out = out.split(`{${k}}`).join(String(vars[k]));
      });
    }
    return out;
  }

  function getDomainLabel(dom) {
    const pack = getLangPack(STATE.lang).domains || {};
    return pack[dom] || dom;
  }

  function getFileCatLabel(cat) {
    const pack = getLangPack(STATE.lang).file_cats || {};
    return pack[cat] || cat;
  }

  function getFileTypeLabel(type) {
    const pack = getLangPack(STATE.lang).file_types || {};
    return pack[type] || type;
  }

  function getEvLabel(ev) {
    const pack = getLangPack(STATE.lang).ev_map || {};
    return pack[ev] || ev;
  }

  function esc(str) {
    if (str === null || str === undefined) return '';
    return String(str)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  function formatInt(n) {
    const locale = STATE.lang === 'ko' ? 'ko-KR' : 'en-US';
    return Number(n || 0).toLocaleString(locale);
  }

  function formatBytes(bytes) {
    const b = Number(bytes || 0);
    if (b === 0) return '0 B';
    if (b < 1024) return `${b} B`;
    if (b < 1024 * 1024) return `${(b / 1024).toFixed(1)} KB`;
    if (b < 1024 * 1024 * 1024) return `${(b / (1024 * 1024)).toFixed(2)} MB`;
    return `${(b / (1024 * 1024 * 1024)).toFixed(2)} GB`;
  }

  function debounce(fn, ms) {
    let timer = null;
    return (...args) => {
      clearTimeout(timer);
      timer = setTimeout(() => fn(...args), ms);
    };
  }

  function renderEvidenceBadge(ev) {
    const clean = ['V', 'S', 'I', 'W'].includes(ev) ? ev : 'S';
    return `<span class="ev-badge ev-${clean}" title="${esc(getEvLabel(clean))}">[${clean}]</span>`;
  }

  function resolveInitialLang() {
    try {
      const qLang = new URLSearchParams(window.location.search).get('lang');
      if (qLang === 'en' || qLang === 'ko') return qLang;
    } catch (_) {
      // Ignore URLSearchParams errors on non-standard locations
    }
    try {
      const saved = localStorage.getItem('nx1_7hack_lang');
      if (saved === 'en' || saved === 'ko') return saved;
    } catch (_) {
      // Ignore storage access errors
    }
    return 'en';
  }

  /* =========================================================================
     THEME, I18N & TOPBAR INIT
     ========================================================================= */
  function updateThemeButton(theme) {
    const icon = $('#themeIcon');
    const lbl = $('#themeLabel');
    if (icon) icon.textContent = theme === 'dark' ? '☀' : '☾';
    if (lbl) lbl.textContent = theme === 'dark' ? tr('theme_light') : tr('theme_dark');
  }

  function hasI18nKey(key) {
    const pack = getLangPack(STATE.lang);
    const enPack = getLangPack('en');
    return pack[key] !== undefined || enPack[key] !== undefined;
  }

  function applyStaticI18n() {
    document.documentElement.lang = STATE.lang;
    $$('[data-gallery]').forEach(link => {
      link.href = './menu-beta2.html?lang=' + STATE.lang;
    });
    if (hasI18nKey('page_title')) document.title = tr('page_title');
    const metaDesc = $('meta[name="description"]');
    if (metaDesc && hasI18nKey('meta_desc')) metaDesc.setAttribute('content', tr('meta_desc'));

    $$('[data-i18n]').forEach(el => {
      if (hasI18nKey(el.dataset.i18n)) el.textContent = tr(el.dataset.i18n);
    });
    $$('[data-i18n-html]').forEach(el => {
      if (hasI18nKey(el.dataset.i18nHtml)) el.innerHTML = tr(el.dataset.i18nHtml);
    });
    $$('[data-i18n-placeholder]').forEach(el => {
      if (hasI18nKey(el.dataset.i18nPlaceholder)) el.setAttribute('placeholder', tr(el.dataset.i18nPlaceholder));
    });
    $$('[data-i18n-aria]').forEach(el => {
      if (hasI18nKey(el.dataset.i18nAria)) el.setAttribute('aria-label', tr(el.dataset.i18nAria));
    });
    $$('[data-i18n-alt]').forEach(el => {
      if (hasI18nKey(el.dataset.i18nAlt)) el.setAttribute('alt', tr(el.dataset.i18nAlt));
    });

    const navFwLink = $('#navFwLink');
    if (navFwLink) {
      const nFiles = STATE.meta?.kpis?.total_files || 21759;
      navFwLink.textContent = tr('nav_fw', { n: formatInt(nFiles) });
    }

    const minWLabel = $('#graphMinWeightLabel');
    if (minWLabel) {
      minWLabel.innerHTML = tr('graph_min_w_html', { w: GRAPH.minWeight });
    }

    $$('.lang-btn').forEach(btn => {
      const active = btn.dataset.lang === STATE.lang;
      btn.classList.toggle('active', active);
      btn.setAttribute('aria-pressed', active ? 'true' : 'false');
    });

    updateThemeButton(STATE.theme);
  }

  function initTopbar() {
    if (window.location.protocol === 'file:') {
      const banner = $('#corsBanner');
      if (banner) banner.hidden = false;
    }

    const closeCors = $('#closeCorsBanner');
    if (closeCors) {
      closeCors.addEventListener('click', () => {
        $('#corsBanner').hidden = true;
      });
    }

    const menuBtn = $('#mobileMenuBtn');
    const topnav = $('#topnav');
    if (menuBtn && topnav) {
      menuBtn.addEventListener('click', () => {
        const isOpen = topnav.classList.toggle('open');
        menuBtn.setAttribute('aria-expanded', isOpen ? 'true' : 'false');
      });
      $$('#topnav a').forEach(a => {
        a.addEventListener('click', () => {
          topnav.classList.remove('open');
          menuBtn.setAttribute('aria-expanded', 'false');
        });
      });
    }

    const legBtn = $('#legendToggle');
    const legPop = $('#legendPopover');
    if (legBtn && legPop) {
      legBtn.addEventListener('click', e => {
        e.stopPropagation();
        const willOpen = legPop.hidden;
        legPop.hidden = !willOpen;
        legBtn.setAttribute('aria-expanded', willOpen ? 'true' : 'false');
      });
      document.addEventListener('click', e => {
        if (!legPop.hidden && !legPop.contains(e.target) && !legBtn.contains(e.target)) {
          legPop.hidden = true;
          legBtn.setAttribute('aria-expanded', 'false');
        }
      });
    }

    let savedTheme = 'dark';
    try {
      savedTheme = localStorage.getItem('nx1_7hack_theme') || 'dark';
    } catch (_) {
      savedTheme = 'dark';
    }
    STATE.theme = savedTheme;
    document.documentElement.setAttribute('data-theme', savedTheme);
    updateThemeButton(savedTheme);

    const themeBtn = $('#themeToggle');
    if (themeBtn) {
      themeBtn.addEventListener('click', () => {
        const cur = document.documentElement.getAttribute('data-theme') || 'dark';
        const next = cur === 'dark' ? 'light' : 'dark';
        STATE.theme = next;
        document.documentElement.setAttribute('data-theme', next);
        try {
          localStorage.setItem('nx1_7hack_theme', next);
        } catch (_) {
          // Ignore storage write failure
        }
        updateThemeButton(next);
        if (GRAPH.initialized) GRAPH.draw();
        drawCompetitorChart();
      });
    }

    $$('.lang-btn').forEach(btn => {
      btn.addEventListener('click', () => {
        const nextLang = btn.dataset.lang;
        if (nextLang && nextLang !== STATE.lang) {
          switchLanguage(nextLang);
        }
      });
    });
  }

  /* =========================================================================
     DATA LOADING & LANGUAGE SWITCHING
     ========================================================================= */
  async function loadDataForLang(lang) {
    if (STATE.dataCache[lang]) {
      const cached = STATE.dataCache[lang];
      STATE.meta = cached.meta;
      STATE.fwData = cached.fw;
      STATE.prefData = cached.pref;
      STATE.stData = cached.st;
      STATE.graphData = cached.graph;
      STATE.featuresData = cached.features;
      STATE.compData = cached.comp;
      return;
    }

    const base = `./data/${lang}`;
    const files = [
      'meta.json',
      'firmware-files.json',
      'prefman.json',
      'st-commands.json',
      'graph.json',
      'features.json',
      'competitors-2026.json'
    ];
    const results = await Promise.all(
      files.map(f =>
        fetch(`${base}/${f}?v=${f === 'features.json' ? '1.6.0-beta.2-en' : '1.5.1'}`).then(r => {
          if (!r.ok) throw new Error(`HTTP ${r.status} on ${base}/${f}`);
          return r.json();
        })
      )
    );

    const bundle = {
      meta: results[0],
      fw: results[1],
      pref: results[2],
      st: results[3],
      graph: results[4],
      features: results[5],
      comp: results[6]
    };

    STATE.dataCache[lang] = bundle;
    STATE.meta = bundle.meta;
    STATE.fwData = bundle.fw;
    STATE.prefData = bundle.pref;
    STATE.stData = bundle.st;
    STATE.graphData = bundle.graph;
    STATE.featuresData = bundle.features;
    STATE.compData = bundle.comp;
  }

  async function switchLanguage(nextLang) {
    if (nextLang !== 'en' && nextLang !== 'ko') return;
    STATE.lang = nextLang;
    try {
      localStorage.setItem('nx1_7hack_lang', nextLang);
    } catch (_) {
      // Ignore storage error
    }
    try {
      const url = new URL(window.location.href);
      if (url.searchParams.has('lang')) {
        url.searchParams.set('lang', nextLang);
        window.history.replaceState({}, '', url.toString());
      }
    } catch (_) {
      // Ignore history error on restricted URLs
    }

    try {
      await loadDataForLang(nextLang);
      applyStaticI18n();
      renderAllModules();
    } catch (err) {
      console.error('Language switch error:', err);
      const summary = $('#fileResultsSummary');
      if (summary) summary.textContent = tr('files_fetch_err');
    }
  }

  /* =========================================================================
     BOOTSTRAP
     ========================================================================= */
  document.addEventListener('DOMContentLoaded', async () => {
    STATE.lang = resolveInitialLang();
    initTopbar();
    applyStaticI18n();

    try {
      await loadDataForLang(STATE.lang);
      applyStaticI18n();
      renderAllModules();
    } catch (err) {
      console.error('JSON data load error:', err);
      const corsBanner = $('#corsBanner');
      if (corsBanner) corsBanner.hidden = false;
      const summary = $('#fileResultsSummary');
      if (summary) summary.textContent = tr('files_fetch_err');
    }
  });

  function renderAllModules() {
    renderMetaAndArchitecture();
    renderGraphModule();
    renderFirmwareExplorer();
    renderPrefmanExplorer();
    renderStCommandsAndOps();
    renderSdSetupSection();
    renderCompetitorSection();
    bindOneTimeEvents();
  }

  function bindOneTimeEvents() {
    if (STATE.listenersBound) return;
    STATE.listenersBound = true;
    bindGraphEvents();
    bindFirmwareExplorerEvents();
    bindPrefmanEvents();
    bindStCommandsEvents();
    bindSdSetupEvents();
    bindCompetitorEvents();
    bindModalEvents();
  }

  /* =========================================================================
     1. ARCHITECTURE, SLP MAP & FIELD TRIALS
     ========================================================================= */
  function renderMetaAndArchitecture() {
    const { meta, fwData } = STATE;
    if (!meta || !fwData) return;

    const k = meta.kpis;
    $('#navFwBadge').textContent = `fw ${meta.firmware_version}`;
    $('#metaRevision').textContent = meta.analyzed_revision;
    const shaEl = $('#metaSha256');
    shaEl.textContent = `${meta.firmware_sha256.slice(0, 12)}…${meta.firmware_sha256.slice(-7)}`;
    shaEl.title = meta.firmware_sha256;
    $('#metaSafety').textContent = tr('meta_safety_val', {
      chk: k.backup_checksums,
      tests: k.emulated_tests
    });

    const totalEl = $('[data-kpi="total_files"]');
    if (totalEl) totalEl.textContent = formatInt(k.total_files);
    const slpEl = $('[data-kpi="slp_partitions"]');
    if (slpEl) slpEl.textContent = k.slp_partitions;
    const prefEl = $('[data-kpi="prefman_keys"]');
    if (prefEl) prefEl.textContent = k.prefman_keys;
    const expEl = $('[data-kpi="exploits_found"]');
    if (expEl) expEl.textContent = k.exploits_found;
    const rmEl = $('[data-kpi="roadmap_features"]');
    if (rmEl) rmEl.textContent = k.roadmap_features;
    const kgEl = $('#kpiGraphSummary');
    if (kgEl) kgEl.textContent = `${k.graph_nodes} / ${k.graph_edges}`;

    $('#footerStats').textContent = tr('footer_stats', {
      rev: meta.analyzed_revision,
      n: formatInt(k.total_files)
    });

    // SLP proportional bar + table
    const slp = fwData.slp_partitions || [];
    const totalSlpBytes = slp.reduce((acc, p) => acc + p.length, 0);
    $('#slpTotalBytes').textContent = formatBytes(totalSlpBytes);

    const barEl = $('#slpVisualBar');
    const legEl = $('#slpBarLegend');
    const tbody = $('#slpTableBody');
    barEl.innerHTML = '';
    legEl.innerHTML = '';
    tbody.innerHTML = '';

    slp.forEach((p, idx) => {
      const pct = Math.max((p.length / totalSlpBytes) * 100, 0.7);
      const color = SLP_COLORS[idx % SLP_COLORS.length];

      const seg = document.createElement('button');
      seg.type = 'button';
      seg.className = 'slp-seg';
      seg.style.width = `${pct.toFixed(3)}%`;
      seg.style.backgroundColor = color;
      seg.title = `${p.file} (${p.emmc}) — ${formatBytes(p.length)}`;
      seg.setAttribute('aria-label', `${p.name}: ${formatBytes(p.length)}`);
      seg.dataset.idx = idx;
      if (pct > 7.5) seg.textContent = p.name;
      barEl.appendChild(seg);

      const leg = document.createElement('button');
      leg.type = 'button';
      leg.className = 'slp-leg-btn';
      leg.dataset.idx = idx;
      leg.innerHTML = `<span class="slp-swatch" style="background:${color}"></span><span class="mono">${esc(p.name)}</span> <span>(${formatBytes(p.length)})</span>`;
      legEl.appendChild(leg);

      let policyBadge = `<span class="badge badge-neutral">${esc(tr('slp_pol_sys'))}</span>`;
      if (/DO NOT modify|수정 금지/i.test(p.desc)) {
        policyBadge = `<span class="badge badge-crimson">${esc(tr('slp_pol_nodir'))}</span>`;
      } else if (/\bp10\b/.test(p.emmc)) {
        policyBadge = `<span class="badge badge-amber">${esc(tr('slp_pol_ro'))}</span>`;
      }

      const trRow = document.createElement('tr');
      trRow.dataset.slpIdx = idx;
      trRow.innerHTML = `
        <td class="mono">${esc(p.file)}</td>
        <td><strong>${esc(p.name)}</strong></td>
        <td class="mono">${esc(p.emmc)}</td>
        <td class="mono num">${esc(p.offset)}</td>
        <td class="mono num">${formatBytes(p.length)}</td>
        <td class="mono">${esc(p.crc32)}</td>
        <td>${policyBadge} <span class="muted-sm">${esc(p.desc)}</span></td>
      `;
      tbody.appendChild(trRow);

      const highlightSlp = () => {
        $$('.slp-seg', barEl).forEach(s => s.classList.remove('active'));
        seg.classList.add('active');
        $$('tr', tbody).forEach(r => r.classList.remove('row-highlight'));
        trRow.classList.add('row-highlight');
        trRow.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
      };
      seg.addEventListener('click', highlightSlp);
      leg.addEventListener('click', highlightSlp);
    });

    // Field Trials Timeline
    const trialsEl = $('#fieldTrialsTimeline');
    trialsEl.innerHTML = '';
    (meta.field_trials || []).forEach(t => {
      let badgeClass = 'badge-neutral';
      if (/VALIDAT|OK|검증/i.test(t.status)) badgeClass = 'badge-emerald';
      else if (/Safety Stop/i.test(t.status)) badgeClass = 'badge-crimson';
      else if (/Emulated|Ready for Field|에뮬|실기/i.test(t.status)) badgeClass = 'badge-cyan';
      else if (/DIAG|Audit|진단|감사/i.test(t.status)) badgeClass = 'badge-amber';

      const card = document.createElement('div');
      card.className = 'trial-card';
      card.innerHTML = `
        <div class="trial-top">
          <code class="trial-ver">${esc(t.ver)}</code>
          <span class="badge ${badgeClass}">${esc(t.status)}</span>
        </div>
        <p>${esc(t.finding)}</p>
      `;
      trialsEl.appendChild(card);
    });
  }

  /* =========================================================================
     2. WEIGHTED ENTITY-RELATIONSHIP GRAPH (HTML5 CANVAS)
     ========================================================================= */
  const GRAPH = {
    initialized: false,
    canvas: null,
    ctx: null,
    width: 900,
    height: 600,
    dpr: 1,
    nodes: [],
    edges: [],
    nodeMap: new Map(),

    layoutMode: 'domain',
    domainFilter: 'all',
    edgeTypeFilter: 'all',
    searchQuery: '',
    minWeight: 1,

    panX: 0,
    panY: 0,
    zoom: 1,

    selectedNodeId: null,
    selectedEdgeIdx: null,
    hoverNodeId: null,
    hoverEdgeIdx: null,

    draggingNode: null,
    isPanning: false,
    dragStartX: 0,
    dragStartY: 0,
    dragMoved: false,

    simAlpha: 0,
    rafId: null,
    resizeObserver: null,
    draw() {}
  };

  function renderGraphModule() {
    if (!STATE.graphData) return;

    const canvas = $('#graphCanvas');
    const stage = $('#graphStage');
    GRAPH.canvas = canvas;
    GRAPH.ctx = canvas.getContext('2d');

    // Preserve positions if switching languages
    const prevPos = new Map();
    GRAPH.nodes.forEach(n => {
      prevPos.set(n.id, { x: n.x, y: n.y, vx: n.vx, vy: n.vy });
    });

    GRAPH.nodes = STATE.graphData.nodes.map(n => {
      const old = prevPos.get(n.id);
      return {
        ...n,
        x: old ? old.x : 0,
        y: old ? old.y : 0,
        vx: old ? old.vx : 0,
        vy: old ? old.vy : 0,
        radius: 13 + (n.weight || 5) * 1.15
      };
    });
    GRAPH.nodeMap = new Map(GRAPH.nodes.map(n => [n.id, n]));
    GRAPH.edges = STATE.graphData.edges.map((e, i) => ({ ...e, _idx: i }));

    const resizeCanvas = () => {
      const rect = stage.getBoundingClientRect();
      GRAPH.dpr = Math.min(window.devicePixelRatio || 1, 2);
      GRAPH.width = Math.max(300, rect.width);
      GRAPH.height = Math.max(460, rect.height);
      canvas.width = Math.floor(GRAPH.width * GRAPH.dpr);
      canvas.height = Math.floor(GRAPH.height * GRAPH.dpr);
      canvas.style.width = '100%';
      canvas.style.height = '100%';
      if (GRAPH.initialized) GRAPH.draw();
    };

    if (!GRAPH.initialized) {
      resizeCanvas();
      GRAPH.resizeObserver = new ResizeObserver(() => resizeCanvas());
      GRAPH.resizeObserver.observe(stage);
      applyDomainLayout();
      fitGraphToStage();
    }

    // Domain pills
    const domContainer = $('#graphDomainPills');
    domContainer.innerHTML = '';
    const domCounts = {};
    GRAPH.nodes.forEach(n => {
      domCounts[n.domain] = (domCounts[n.domain] || 0) + 1;
    });

    const addPill = (container, val, labelText, activeVal, dotColor, onClick) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `pill-btn${val === activeVal ? ' active' : ''}`;
      btn.dataset.val = val;
      if (dotColor) {
        btn.innerHTML = `<span class="dot" style="background:${dotColor}"></span> ${esc(labelText)}`;
      } else {
        btn.textContent = labelText;
      }
      btn.addEventListener('click', () => {
        $$('.pill-btn', container).forEach(b => b.classList.remove('active'));
        btn.classList.add('active');
        onClick(val);
      });
      container.appendChild(btn);
    };

    addPill(domContainer, 'all', tr('graph_all', { n: GRAPH.nodes.length }), GRAPH.domainFilter, null, v => {
      GRAPH.domainFilter = v;
      GRAPH.draw();
    });
    Object.keys(DOMAIN_COLORS).forEach(dom => {
      addPill(domContainer, dom, `${getDomainLabel(dom)} (${domCounts[dom] || 0})`, GRAPH.domainFilter, DOMAIN_COLORS[dom].color, v => {
        GRAPH.domainFilter = v;
        GRAPH.draw();
      });
    });

    // Edge type pills
    const edgeContainer = $('#graphTypePills');
    edgeContainer.innerHTML = '';
    addPill(edgeContainer, 'all', tr('graph_all', { n: GRAPH.edges.length }), GRAPH.edgeTypeFilter, null, v => {
      GRAPH.edgeTypeFilter = v;
      GRAPH.draw();
    });
    Object.keys(EDGE_META).forEach(et => {
      addPill(edgeContainer, et, et, GRAPH.edgeTypeFilter, EDGE_META[et].color, v => {
        GRAPH.edgeTypeFilter = v;
        GRAPH.draw();
      });
    });

    GRAPH.draw = drawGraph;
    GRAPH.initialized = true;
    drawGraph();

    if (GRAPH.selectedNodeId) {
      renderInspectorForNode(GRAPH.selectedNodeId);
    } else if (GRAPH.selectedEdgeIdx !== null) {
      renderInspectorForEdge(GRAPH.edges[GRAPH.selectedEdgeIdx]);
    } else {
      renderInspectorOverview();
    }
  }

  function bindGraphEvents() {
    const canvas = $('#graphCanvas');
    if (!canvas) return;

    const searchInput = $('#graphSearch');
    if (searchInput) {
      searchInput.addEventListener('input', debounce(() => {
        GRAPH.searchQuery = searchInput.value.trim().toLowerCase();
        GRAPH.draw();
      }, 120));
    }

    const weightSlider = $('#graphMinWeight');
    if (weightSlider) {
      weightSlider.addEventListener('input', () => {
        GRAPH.minWeight = Number(weightSlider.value);
        const minWLabel = $('#graphMinWeightLabel');
        if (minWLabel) minWLabel.innerHTML = tr('graph_min_w_html', { w: GRAPH.minWeight });
        GRAPH.draw();
      });
    }

    $('#layoutDomainBtn').addEventListener('click', () => {
      stopForceSimulation();
      GRAPH.layoutMode = 'domain';
      $('#layoutDomainBtn').classList.add('active', 'btn-secondary');
      $('#layoutDomainBtn').classList.remove('btn-outline');
      $('#layoutForceBtn').classList.remove('active', 'btn-secondary');
      $('#layoutForceBtn').classList.add('btn-outline');
      applyDomainLayout();
      fitGraphToStage();
      GRAPH.draw();
    });

    $('#layoutForceBtn').addEventListener('click', () => {
      GRAPH.layoutMode = 'force';
      $('#layoutForceBtn').classList.add('active', 'btn-secondary');
      $('#layoutForceBtn').classList.remove('btn-outline');
      $('#layoutDomainBtn').classList.remove('active', 'btn-secondary');
      $('#layoutDomainBtn').classList.add('btn-outline');
      startForceSimulation(1.0);
    });

    $('#graphZoomIn').addEventListener('click', () => zoomGraphBy(1.22));
    $('#graphZoomOut').addEventListener('click', () => zoomGraphBy(1 / 1.22));
    $('#graphResetBtn').addEventListener('click', () => {
      GRAPH.selectedNodeId = null;
      GRAPH.selectedEdgeIdx = null;
      GRAPH.domainFilter = 'all';
      GRAPH.edgeTypeFilter = 'all';
      GRAPH.searchQuery = '';
      GRAPH.minWeight = 1;
      if (searchInput) searchInput.value = '';
      if (weightSlider) weightSlider.value = '1';
      const minWLabel = $('#graphMinWeightLabel');
      if (minWLabel) minWLabel.innerHTML = tr('graph_min_w_html', { w: 1 });
      $$('#graphDomainPills .pill-btn').forEach(b => b.classList.toggle('active', b.dataset.val === 'all'));
      $$('#graphTypePills .pill-btn').forEach(b => b.classList.toggle('active', b.dataset.val === 'all'));
      applyDomainLayout();
      fitGraphToStage();
      renderInspectorOverview();
      GRAPH.draw();
    });

    $('#clearSelectionBtn').addEventListener('click', () => {
      GRAPH.selectedNodeId = null;
      GRAPH.selectedEdgeIdx = null;
      renderInspectorOverview();
      GRAPH.draw();
    });

    const getCanvasPos = e => {
      const rect = canvas.getBoundingClientRect();
      return {
        sx: e.clientX - rect.left,
        sy: e.clientY - rect.top
      };
    };

    const screenToWorld = (sx, sy) => ({
      wx: (sx - GRAPH.panX) / GRAPH.zoom,
      wy: (sy - GRAPH.panY) / GRAPH.zoom
    });

    const hitTestNode = (wx, wy) => {
      const { visibleNodes } = getFilteredGraph();
      for (let i = GRAPH.nodes.length - 1; i >= 0; i--) {
        const n = GRAPH.nodes[i];
        if (!visibleNodes.has(n.id)) continue;
        const dx = wx - n.x;
        const dy = wy - n.y;
        if (dx * dx + dy * dy <= (n.radius + 6) * (n.radius + 6)) {
          return n;
        }
      }
      return null;
    };

    const hitTestEdge = (wx, wy) => {
      const { visibleEdges } = getFilteredGraph();
      let best = null;
      let bestDist = 11 / GRAPH.zoom;
      for (const e of visibleEdges) {
        const s = GRAPH.nodeMap.get(e.source);
        const t = GRAPH.nodeMap.get(e.target);
        if (!s || !t) continue;
        const dist = distPointToSegment(wx, wy, s.x, s.y, t.x, t.y);
        if (dist < bestDist) {
          bestDist = dist;
          best = e;
        }
      }
      return best;
    };

    canvas.addEventListener('pointerdown', e => {
      canvas.setPointerCapture(e.pointerId);
      const { sx, sy } = getCanvasPos(e);
      const { wx, wy } = screenToWorld(sx, sy);
      const node = hitTestNode(wx, wy);

      GRAPH.dragStartX = sx;
      GRAPH.dragStartY = sy;
      GRAPH.dragMoved = false;

      if (node) {
        GRAPH.draggingNode = node;
        canvas.style.cursor = 'grabbing';
      } else {
        GRAPH.isPanning = true;
        canvas.style.cursor = 'grabbing';
      }
    });

    canvas.addEventListener('pointermove', e => {
      const { sx, sy } = getCanvasPos(e);
      const tooltip = $('#graphTooltip');

      if (GRAPH.draggingNode) {
        const dx = (sx - GRAPH.dragStartX) / GRAPH.zoom;
        const dy = (sy - GRAPH.dragStartY) / GRAPH.zoom;
        if (Math.hypot(sx - GRAPH.dragStartX, sy - GRAPH.dragStartY) > 3) {
          GRAPH.dragMoved = true;
        }
        GRAPH.draggingNode.x += dx;
        GRAPH.draggingNode.y += dy;
        GRAPH.dragStartX = sx;
        GRAPH.dragStartY = sy;
        tooltip.hidden = true;
        GRAPH.draw();
        return;
      }

      if (GRAPH.isPanning) {
        const dx = sx - GRAPH.dragStartX;
        const dy = sy - GRAPH.dragStartY;
        if (Math.hypot(dx, dy) > 3) GRAPH.dragMoved = true;
        GRAPH.panX += dx;
        GRAPH.panY += dy;
        GRAPH.dragStartX = sx;
        GRAPH.dragStartY = sy;
        tooltip.hidden = true;
        GRAPH.draw();
        return;
      }

      const { wx, wy } = screenToWorld(sx, sy);
      const hNode = hitTestNode(wx, wy);
      const hEdge = hNode ? null : hitTestEdge(wx, wy);

      const newHoverNode = hNode ? hNode.id : null;
      const newHoverEdge = hEdge ? hEdge._idx : null;

      if (newHoverNode !== GRAPH.hoverNodeId || newHoverEdge !== GRAPH.hoverEdgeIdx) {
        GRAPH.hoverNodeId = newHoverNode;
        GRAPH.hoverEdgeIdx = newHoverEdge;
        GRAPH.draw();
      }

      if (hNode) {
        canvas.style.cursor = 'pointer';
        tooltip.hidden = false;
        tooltip.innerHTML = `
          <div class="mono" style="color:${(DOMAIN_COLORS[hNode.domain] || DOMAIN_COLORS.silicon).color}">${esc(getDomainLabel(hNode.domain))} · ${renderEvidenceBadge(hNode.evidence)}</div>
          <strong>${esc(hNode.label)}</strong>
          <div>${esc(hNode.role)}</div>
        `;
        positionTooltip(tooltip, sx, sy, GRAPH.width, GRAPH.height);
      } else if (hEdge) {
        canvas.style.cursor = 'pointer';
        tooltip.hidden = false;
        const em = EDGE_META[hEdge.type] || EDGE_META.ipc;
        tooltip.innerHTML = `
          <div class="mono" style="color:${em.color}">${esc(hEdge.type.toUpperCase())} · ${esc(tr('graph_weight_pill', { w: hEdge.weight }))} ${renderEvidenceBadge(hEdge.evidence)}</div>
          <strong>${esc(hEdge.source)} → ${esc(hEdge.target)}</strong>
          <div>${esc(hEdge.label)}</div>
        `;
        positionTooltip(tooltip, sx, sy, GRAPH.width, GRAPH.height);
      } else {
        canvas.style.cursor = 'grab';
        tooltip.hidden = true;
      }
    });

    canvas.addEventListener('pointerup', e => {
      const { sx, sy } = getCanvasPos(e);
      if (!GRAPH.dragMoved) {
        const { wx, wy } = screenToWorld(sx, sy);
        const node = hitTestNode(wx, wy);
        if (node) {
          GRAPH.selectedNodeId = node.id;
          GRAPH.selectedEdgeIdx = null;
          renderInspectorForNode(node.id);
          GRAPH.draw();
        } else {
          const edge = hitTestEdge(wx, wy);
          if (edge) {
            GRAPH.selectedEdgeIdx = edge._idx;
            GRAPH.selectedNodeId = null;
            renderInspectorForEdge(edge);
            GRAPH.draw();
          }
        }
      }
      GRAPH.draggingNode = null;
      GRAPH.isPanning = false;
      canvas.style.cursor = 'grab';
    });

    canvas.addEventListener('pointerleave', () => {
      $('#graphTooltip').hidden = true;
    });

    canvas.addEventListener('wheel', e => {
      e.preventDefault();
      const factor = e.deltaY < 0 ? 1.12 : 1 / 1.12;
      zoomGraphBy(factor, e.clientX, e.clientY);
    }, { passive: false });
  }

  function applyDomainLayout() {
    const clusters = {
      silicon: { cx: -320, cy: -260, cols: 3 },
      partitions: { cx: 40, cy: -260, cols: 4 },
      boot: { cx: -360, cy: 10, cols: 3 },
      daemons: { cx: 30, cy: 30, cols: 3 },
      libraries: { cx: 420, cy: -30, cols: 3 },
      exploits: { cx: -210, cy: 295, cols: 4 },
      sevenhack: { cx: 330, cy: 295, cols: 3 }
    };

    const byDom = {};
    GRAPH.nodes.forEach(n => {
      if (!byDom[n.domain]) byDom[n.domain] = [];
      byDom[n.domain].push(n);
    });

    Object.entries(byDom).forEach(([dom, list]) => {
      const cfg = clusters[dom] || { cx: 0, cy: 0, cols: 3 };
      const spacingX = 148;
      const spacingY = 104;
      const rows = Math.ceil(list.length / cfg.cols);
      list.forEach((n, idx) => {
        const col = idx % cfg.cols;
        const row = Math.floor(idx / cfg.cols);
        n.x = cfg.cx + (col - (cfg.cols - 1) / 2) * spacingX;
        n.y = cfg.cy + (row - (rows - 1) / 2) * spacingY;
        n.vx = 0;
        n.vy = 0;
      });
    });
  }

  function startForceSimulation(alpha = 1.0) {
    GRAPH.simAlpha = alpha;
    if (GRAPH.rafId) return;
    let ticks = 0;
    const step = () => {
      if (GRAPH.simAlpha < 0.015 && !GRAPH.draggingNode) {
        GRAPH.rafId = null;
        if (GRAPH.layoutMode === 'force') fitGraphToStage();
        GRAPH.draw();
        return;
      }
      runForceTick();
      ticks++;
      if (ticks === 16 || ticks === 40) fitGraphToStage();
      GRAPH.simAlpha *= 0.962;
      GRAPH.draw();
      GRAPH.rafId = requestAnimationFrame(step);
    };
    GRAPH.rafId = requestAnimationFrame(step);
  }

  function stopForceSimulation() {
    if (GRAPH.rafId) {
      cancelAnimationFrame(GRAPH.rafId);
      GRAPH.rafId = null;
    }
    GRAPH.simAlpha = 0;
  }

  function runForceTick() {
    const nodes = GRAPH.nodes;
    const nLen = nodes.length;
    const kRepulse = 32000;
    const kAttract = 0.016;
    const idealLen = 225;

    for (let i = 0; i < nLen; i++) {
      const a = nodes[i];
      for (let j = i + 1; j < nLen; j++) {
        const b = nodes[j];
        const dx = b.x - a.x;
        const dy = b.y - a.y;
        const d2 = dx * dx + dy * dy + 0.1;
        const dist = Math.sqrt(d2);
        const f = kRepulse / d2;
        const fx = (dx / dist) * f;
        const fy = (dy / dist) * f;
        a.vx -= fx;
        a.vy -= fy;
        b.vx += fx;
        b.vy += fy;

        const minW = 165;
        const minH = 70;
        if (Math.abs(dx) < minW && Math.abs(dy) < minH) {
          const pushX = ((minW - Math.abs(dx)) / minW) * 2.8 * (dx >= 0 ? 1 : -1);
          const pushY = ((minH - Math.abs(dy)) / minH) * 2.4 * (dy >= 0 ? 1 : -1);
          a.vx -= pushX;
          b.vx += pushX;
          a.vy -= pushY;
          b.vy += pushY;
        }
      }
    }

    GRAPH.edges.forEach(e => {
      const s = GRAPH.nodeMap.get(e.source);
      const t = GRAPH.nodeMap.get(e.target);
      if (!s || !t) return;
      const dx = t.x - s.x;
      const dy = t.y - s.y;
      const dist = Math.sqrt(dx * dx + dy * dy) || 1;
      const wFactor = 0.72 + (e.weight / 10) * 0.56;
      const force = (dist - idealLen) * kAttract * wFactor;
      const fx = (dx / dist) * force;
      const fy = (dy / dist) * force;
      s.vx += fx;
      s.vy += fy;
      t.vx -= fx;
      t.vy -= fy;
    });

    nodes.forEach(n => {
      if (n === GRAPH.draggingNode) {
        n.vx = 0;
        n.vy = 0;
        return;
      }
      n.vx -= n.x * 0.007;
      n.vy -= n.y * 0.007;
      n.vx *= 0.76;
      n.vy *= 0.76;
      n.x += Math.max(-18, Math.min(18, n.vx));
      n.y += Math.max(-18, Math.min(18, n.vy));
    });
  }

  function fitGraphToStage() {
    if (!GRAPH.nodes.length) return;
    let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
    GRAPH.nodes.forEach(n => {
      if (n.x < minX) minX = n.x;
      if (n.x > maxX) maxX = n.x;
      if (n.y < minY) minY = n.y;
      if (n.y > maxY) maxY = n.y;
    });
    const padX = 135;
    const padY = 110;
    const spanW = (maxX - minX) + padX * 2;
    const spanH = (maxY - minY) + padY * 2;
    const scale = Math.min(GRAPH.width / spanW, GRAPH.height / spanH, 1.15);
    GRAPH.zoom = Math.max(0.32, scale);
    const cx = (minX + maxX) / 2;
    const cy = (minY + maxY) / 2;
    GRAPH.panX = GRAPH.width / 2 - cx * GRAPH.zoom;
    GRAPH.panY = GRAPH.height / 2 - cy * GRAPH.zoom;
    if (GRAPH.initialized) GRAPH.draw();
  }

  function zoomGraphBy(factor, clientX, clientY) {
    const rect = GRAPH.canvas.getBoundingClientRect();
    const sx = clientX !== undefined ? clientX - rect.left : GRAPH.width / 2;
    const sy = clientY !== undefined ? clientY - rect.top : GRAPH.height / 2;
    const wx = (sx - GRAPH.panX) / GRAPH.zoom;
    const wy = (sy - GRAPH.panY) / GRAPH.zoom;
    const nextZoom = Math.max(0.32, Math.min(2.6, GRAPH.zoom * factor));
    GRAPH.zoom = nextZoom;
    GRAPH.panX = sx - wx * nextZoom;
    GRAPH.panY = sy - wy * nextZoom;
    GRAPH.draw();
  }

  function getFilteredGraph() {
    const q = GRAPH.searchQuery;
    const dom = GRAPH.domainFilter;
    const et = GRAPH.edgeTypeFilter;
    const minW = GRAPH.minWeight;

    const primaryNodes = new Set();
    GRAPH.nodes.forEach(n => {
      const domOk = dom === 'all' || n.domain === dom;
      const qOk = !q || n.label.toLowerCase().includes(q) || n.id.toLowerCase().includes(q) || n.role.toLowerCase().includes(q);
      if (domOk && qOk) primaryNodes.add(n.id);
    });

    const visibleNodes = new Set(primaryNodes);
    const visibleEdges = GRAPH.edges.filter(e => {
      if (e.weight < minW) return false;
      if (et !== 'all' && e.type !== et) return false;
      if (dom === 'all' && !q) return true;
      return primaryNodes.has(e.source) || primaryNodes.has(e.target);
    });

    visibleEdges.forEach(e => {
      visibleNodes.add(e.source);
      visibleNodes.add(e.target);
    });

    return { primaryNodes, visibleNodes, visibleEdges };
  }

  function drawGraph() {
    const ctx = GRAPH.ctx;
    if (!ctx) return;

    const isDark = document.documentElement.getAttribute('data-theme') !== 'light';
    const bgCanvas = isDark ? '#0D1117' : '#F8FAFC';
    const gridStroke = isDark ? 'rgba(147,161,181,0.06)' : 'rgba(20,25,32,0.06)';
    const labelColor = isDark ? '#E6EDF5' : '#0F172A';
    const labelSubBg = isDark ? 'rgba(13,17,23,0.88)' : 'rgba(255,255,255,0.92)';

    ctx.save();
    ctx.setTransform(GRAPH.dpr, 0, 0, GRAPH.dpr, 0, 0);
    ctx.fillStyle = bgCanvas;
    ctx.fillRect(0, 0, GRAPH.width, GRAPH.height);

    ctx.strokeStyle = gridStroke;
    ctx.lineWidth = 1;
    const gridStep = 40 * GRAPH.zoom;
    const offX = ((GRAPH.panX % gridStep) + gridStep) % gridStep;
    const offY = ((GRAPH.panY % gridStep) + gridStep) % gridStep;
    for (let x = offX; x < GRAPH.width; x += gridStep) {
      ctx.beginPath();
      ctx.moveTo(x, 0);
      ctx.lineTo(x, GRAPH.height);
      ctx.stroke();
    }
    for (let y = offY; y < GRAPH.height; y += gridStep) {
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(GRAPH.width, y);
      ctx.stroke();
    }

    ctx.translate(GRAPH.panX, GRAPH.panY);
    ctx.scale(GRAPH.zoom, GRAPH.zoom);

    const { visibleNodes, visibleEdges } = getFilteredGraph();
    const selId = GRAPH.selectedNodeId;
    const selEdge = GRAPH.selectedEdgeIdx;

    const statsHud = $('#graphStatsHud');
    const zoomHud = $('#graphZoomHud');
    if (statsHud) {
      statsHud.textContent = tr('graph_stats_hud', {
        n: visibleNodes.size,
        e: visibleEdges.length,
        w: GRAPH.minWeight
      });
    }
    if (zoomHud) {
      zoomHud.textContent = `${Math.round(GRAPH.zoom * 100)}%`;
    }

    // 1. Domain halo in domain layout
    if (GRAPH.layoutMode === 'domain' && GRAPH.domainFilter === 'all' && !GRAPH.searchQuery) {
      const domBoxes = {};
      GRAPH.nodes.forEach(n => {
        if (!visibleNodes.has(n.id)) return;
        if (!domBoxes[n.domain]) {
          domBoxes[n.domain] = { minX: n.x, maxX: n.x, minY: n.y, maxY: n.y };
        } else {
          const b = domBoxes[n.domain];
          b.minX = Math.min(b.minX, n.x);
          b.maxX = Math.max(b.maxX, n.x);
          b.minY = Math.min(b.minY, n.y);
          b.maxY = Math.max(b.maxY, n.y);
        }
      });

      Object.entries(domBoxes).forEach(([dom, b]) => {
        const meta = DOMAIN_COLORS[dom] || DOMAIN_COLORS.silicon;
        const pad = 44;
        const rx = b.minX - pad;
        const ry = b.minY - pad;
        const rw = (b.maxX - b.minX) + pad * 2;
        const rh = (b.maxY - b.minY) + pad * 2;

        ctx.save();
        ctx.fillStyle = isDark ? 'rgba(255,255,255,0.02)' : 'rgba(15,23,42,0.025)';
        ctx.strokeStyle = meta.color;
        ctx.globalAlpha = 0.25;
        ctx.setLineDash([5, 5]);
        ctx.lineWidth = 1.2;
        roundRectPath(ctx, rx, ry, rw, rh, 12);
        ctx.fill();
        ctx.stroke();

        ctx.globalAlpha = 0.8;
        ctx.font = '600 11px "JetBrains Mono", monospace';
        ctx.fillStyle = meta.color;
        ctx.fillText(getDomainLabel(dom).toUpperCase(), rx + 10, ry + 16);
        ctx.restore();
      });
    }

    // 2. Draw edges
    visibleEdges.forEach(e => {
      const s = GRAPH.nodeMap.get(e.source);
      const t = GRAPH.nodeMap.get(e.target);
      if (!s || !t) return;

      const isEdgeSelected = selEdge === e._idx;
      const isEdgeHover = GRAPH.hoverEdgeIdx === e._idx;
      const isConnectedToSelNode = selId && (e.source === selId || e.target === selId);

      let alpha = selId || selEdge !== null ? 0.14 : 0.42;
      if (isEdgeSelected || isEdgeHover || isConnectedToSelNode) alpha = 0.96;

      const em = EDGE_META[e.type] || EDGE_META.ipc;
      const lineW = 0.9 + (e.weight / 10) * 3.1;

      const dx = t.x - s.x;
      const dy = t.y - s.y;
      const dist = Math.sqrt(dx * dx + dy * dy) || 1;
      const ux = dx / dist;
      const uy = dy / dist;

      const startX = s.x + ux * (s.radius + 2);
      const startY = s.y + uy * (s.radius + 2);
      const endX = t.x - ux * (t.radius + 6);
      const endY = t.y - uy * (t.radius + 6);

      ctx.save();
      ctx.strokeStyle = em.color;
      ctx.fillStyle = em.color;
      ctx.globalAlpha = alpha;
      ctx.lineWidth = isEdgeSelected || isEdgeHover ? lineW + 1.4 : lineW;

      ctx.beginPath();
      ctx.moveTo(startX, startY);
      ctx.lineTo(endX, endY);
      ctx.stroke();

      const headLen = 6 + (e.weight / 10) * 4;
      const angle = Math.atan2(dy, dx);
      ctx.beginPath();
      ctx.moveTo(endX, endY);
      ctx.lineTo(endX - headLen * Math.cos(angle - Math.PI / 7), endY - headLen * Math.sin(angle - Math.PI / 7));
      ctx.lineTo(endX - headLen * Math.cos(angle + Math.PI / 7), endY - headLen * Math.sin(angle + Math.PI / 7));
      ctx.closePath();
      ctx.fill();

      if (isEdgeSelected || isEdgeHover || isConnectedToSelNode || (e.weight >= 9 && GRAPH.zoom > 0.72 && !selId)) {
        const mx = (startX + endX) / 2;
        const my = (startY + endY) / 2;
        ctx.globalAlpha = isEdgeSelected || isConnectedToSelNode ? 0.98 : 0.85;
        ctx.fillStyle = isDark ? '#11161E' : '#FFFFFF';
        ctx.beginPath();
        ctx.arc(mx, my, 9, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = em.color;
        ctx.lineWidth = 1.2;
        ctx.stroke();

        ctx.fillStyle = isDark ? '#F8FAFC' : '#0F172A';
        ctx.font = '700 9px "JetBrains Mono", monospace';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(String(e.weight), mx, my + 0.5);
      }
      ctx.restore();
    });

    // 3. Draw nodes
    const neighborSet = new Set();
    if (selId) {
      neighborSet.add(selId);
      visibleEdges.forEach(e => {
        if (e.source === selId) neighborSet.add(e.target);
        if (e.target === selId) neighborSet.add(e.source);
      });
    } else if (selEdge !== null && GRAPH.edges[selEdge]) {
      neighborSet.add(GRAPH.edges[selEdge].source);
      neighborSet.add(GRAPH.edges[selEdge].target);
    }

    GRAPH.nodes.forEach(n => {
      if (!visibleNodes.has(n.id)) return;
      const meta = DOMAIN_COLORS[n.domain] || DOMAIN_COLORS.silicon;
      const isSelected = selId === n.id;
      const isHover = GRAPH.hoverNodeId === n.id;
      const dimmed = (selId || selEdge !== null) && !neighborSet.has(n.id);

      ctx.save();
      ctx.globalAlpha = dimmed ? 0.25 : 1;

      if (isSelected || isHover) {
        ctx.beginPath();
        ctx.arc(n.x, n.y, n.radius + 7, 0, Math.PI * 2);
        ctx.fillStyle = meta.pillBg;
        ctx.fill();
      }

      ctx.beginPath();
      ctx.arc(n.x, n.y, n.radius, 0, Math.PI * 2);
      ctx.fillStyle = isDark ? '#151B23' : '#FFFFFF';
      ctx.fill();
      ctx.lineWidth = isSelected ? 3 : 2;
      ctx.strokeStyle = meta.color;
      ctx.stroke();

      ctx.beginPath();
      ctx.arc(n.x, n.y, n.radius - 4.5, 0, Math.PI * 2);
      ctx.fillStyle = meta.pillBg;
      ctx.fill();

      ctx.fillStyle = meta.color;
      ctx.font = '700 10px "JetBrains Mono", monospace';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(String(n.weight), n.x, n.y + 0.5);

      if (GRAPH.zoom >= 0.45 || isSelected || isHover || n.weight >= 9) {
        const text = n.label;
        ctx.font = isSelected || isHover
          ? '700 11.5px "IBM Plex Sans", "Noto Sans KR", sans-serif'
          : '600 10.5px "IBM Plex Sans", "Noto Sans KR", sans-serif';
        const metrics = ctx.measureText(text);
        const padW = 8;
        const boxW = metrics.width + padW;
        const boxH = 16;
        const lx = n.x - boxW / 2;
        const ly = n.y + n.radius + 5;

        ctx.fillStyle = labelSubBg;
        roundRectPath(ctx, lx, ly, boxW, boxH, 4);
        ctx.fill();

        ctx.fillStyle = labelColor;
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(text, n.x, ly + boxH / 2 + 0.5);
      }
      ctx.restore();
    });

    ctx.restore();
  }

  function renderInspectorOverview() {
    $('#clearSelectionBtn').hidden = true;
    const topNodes = [...GRAPH.nodes].sort((a, b) => b.weight - a.weight).slice(0, 6);
    const body = $('#inspectorBody');
    body.innerHTML = `
      <p class="muted-sm">${esc(tr('graph_insp_intro'))}</p>
      <div class="inspector-rel-section">
        <h4>${esc(tr('graph_insp_top'))}</h4>
        <div class="rel-list">
          ${topNodes.map(n => `
            <div class="rel-item" data-jump-node="${esc(n.id)}" role="button" tabindex="0">
              <div class="rel-item-top">
                <span class="rel-node-name" style="color:${(DOMAIN_COLORS[n.domain] || DOMAIN_COLORS.silicon).color}">${esc(n.label)}</span>
                <span class="rel-weight-pill">${esc(tr('graph_weight_pill', { w: n.weight }))}</span>
              </div>
              <div class="rel-desc">${esc(n.role)}</div>
            </div>
          `).join('')}
        </div>
      </div>
    `;
    bindInspectorJumpClicks();
  }

  function renderInspectorForNode(nodeId) {
    const node = GRAPH.nodeMap.get(nodeId);
    if (!node) return renderInspectorOverview();
    $('#clearSelectionBtn').hidden = false;
    const dMeta = DOMAIN_COLORS[node.domain] || DOMAIN_COLORS.silicon;

    const outgoing = GRAPH.edges.filter(e => e.source === nodeId).sort((a, b) => b.weight - a.weight);
    const incoming = GRAPH.edges.filter(e => e.target === nodeId).sort((a, b) => b.weight - a.weight);

    const renderRelItem = (e, dir) => {
      const otherId = dir === 'out' ? e.target : e.source;
      const otherNode = GRAPH.nodeMap.get(otherId);
      const em = EDGE_META[e.type] || EDGE_META.ipc;
      return `
        <div class="rel-item" data-jump-node="${esc(otherId)}" role="button" tabindex="0">
          <div class="rel-item-top">
            <span class="rel-node-name">${dir === 'out' ? '→' : '←'} ${esc(otherNode ? otherNode.label : otherId)}</span>
            <span class="rel-weight-pill" style="color:${em.color}">${esc(e.type)} · ${e.weight}/10</span>
          </div>
          <div class="rel-desc">${renderEvidenceBadge(e.evidence)} ${esc(e.label)}</div>
        </div>
      `;
    };

    $('#inspectorBody').innerHTML = `
      <div class="inspector-node-title">${esc(node.label)}</div>
      <div class="inspector-badges">
        <span class="badge" style="color:${dMeta.color}; background:${dMeta.pillBg}">${esc(getDomainLabel(node.domain))}</span>
        ${renderEvidenceBadge(node.evidence)}
        <span class="badge badge-neutral mono">${esc(tr('graph_weight_pill', { w: node.weight }))}</span>
      </div>
      <div class="inspector-role">${esc(node.role)}</div>

      <div class="inspector-rel-section">
        <h4>${esc(tr('graph_rel_out', { n: outgoing.length }))}</h4>
        <div class="rel-list">
          ${outgoing.length ? outgoing.map(e => renderRelItem(e, 'out')).join('') : `<p class="muted-sm">${esc(tr('graph_rel_none'))}</p>`}
        </div>
      </div>

      <div class="inspector-rel-section">
        <h4>${esc(tr('graph_rel_in', { n: incoming.length }))}</h4>
        <div class="rel-list">
          ${incoming.length ? incoming.map(e => renderRelItem(e, 'in')).join('') : `<p class="muted-sm">${esc(tr('graph_rel_none'))}</p>`}
        </div>
      </div>
    `;
    bindInspectorJumpClicks();
  }

  function renderInspectorForEdge(edge) {
    if (!edge) return renderInspectorOverview();
    $('#clearSelectionBtn').hidden = false;
    const em = EDGE_META[edge.type] || EDGE_META.ipc;
    const s = GRAPH.nodeMap.get(edge.source);
    const t = GRAPH.nodeMap.get(edge.target);

    $('#inspectorBody').innerHTML = `
      <div class="inspector-node-title mono">${esc(edge.source)} → ${esc(edge.target)}</div>
      <div class="inspector-badges">
        <span class="badge" style="color:${em.color}">${esc(edge.type.toUpperCase())}</span>
        ${renderEvidenceBadge(edge.evidence)}
        <span class="badge badge-neutral mono">${esc(tr('graph_weight_pill', { w: edge.weight }))}</span>
      </div>
      <div class="inspector-role">${esc(edge.label)}</div>
      <div class="inspector-rel-section">
        <h4>${esc(tr('graph_type_lbl'))} &amp; ${esc(tr('graph_weight_lbl'))}</h4>
        <div class="rel-list">
          <div class="rel-item" data-jump-node="${esc(edge.source)}" role="button" tabindex="0">
            <div class="rel-item-top"><span class="rel-node-name">${esc(s ? s.label : edge.source)}</span></div>
            <div class="rel-desc">${esc(s ? s.role : '')}</div>
          </div>
          <div class="rel-item" data-jump-node="${esc(edge.target)}" role="button" tabindex="0">
            <div class="rel-item-top"><span class="rel-node-name">${esc(t ? t.label : edge.target)}</span></div>
            <div class="rel-desc">${esc(t ? t.role : '')}</div>
          </div>
        </div>
      </div>
    `;
    bindInspectorJumpClicks();
  }

  function bindInspectorJumpClicks() {
    $$('[data-jump-node]', $('#inspectorBody')).forEach(el => {
      const jump = () => {
        const id = el.dataset.jumpNode;
        GRAPH.selectedNodeId = id;
        GRAPH.selectedEdgeIdx = null;
        renderInspectorForNode(id);
        GRAPH.draw();
      };
      el.addEventListener('click', jump);
      el.addEventListener('keydown', e => {
        if (e.key === 'Enter' || e.key === ' ') {
          e.preventDefault();
          jump();
        }
      });
    });
  }

  function distPointToSegment(px, py, x1, y1, x2, y2) {
    const l2 = (x2 - x1) ** 2 + (y2 - y1) ** 2;
    if (l2 === 0) return Math.hypot(px - x1, py - y1);
    let t = ((px - x1) * (x2 - x1) + (py - y1) * (y2 - y1)) / l2;
    t = Math.max(0, Math.min(1, t));
    return Math.hypot(px - (x1 + t * (x2 - x1)), py - (y1 + t * (y2 - y1)));
  }

  function positionTooltip(el, sx, sy, maxW, maxH) {
    const left = Math.min(sx + 14, maxW - 310);
    const top = sy + 14 > maxH - 110 ? Math.max(10, sy - 95) : sy + 14;
    el.style.left = `${Math.max(10, left)}px`;
    el.style.top = `${top}px`;
  }

  function roundRectPath(ctx, x, y, w, h, r) {
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.lineTo(x + w - r, y);
    ctx.quadraticCurveTo(x + w, y, x + w, y + r);
    ctx.lineTo(x + w, y + h - r);
    ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
    ctx.lineTo(x + r, y + h);
    ctx.quadraticCurveTo(x, y + h, x, y + h - r);
    ctx.lineTo(x, y + r);
    ctx.quadraticCurveTo(x, y, x + r, y);
    ctx.closePath();
  }

  /* =========================================================================
     3A. FIRMWARE EXPLORER (21,759 FILES)
     ========================================================================= */
  function renderFirmwareExplorer() {
    if (!STATE.fwData) return;

    const catSelect = $('#fileCatSelect');
    const typeSelect = $('#fileTypeSelect');
    const prevCat = catSelect.value || 'all';
    const prevType = typeSelect.value || 'all';

    const catCounts = new Array(STATE.fwData.categories.length).fill(0);
    const typeCounts = new Array(STATE.fwData.types.length).fill(0);
    const files = STATE.fwData.files || [];
    for (let i = 0; i < files.length; i++) {
      const f = files[i];
      if (catCounts[f[4]] !== undefined) catCounts[f[4]] += 1;
      if (typeCounts[f[2]] !== undefined) typeCounts[f[2]] += 1;
    }

    catSelect.innerHTML = `<option value="all">${esc(tr('file_cat_all'))}</option>`;
    STATE.fwData.categories.forEach((cat, idx) => {
      const opt = document.createElement('option');
      opt.value = String(idx);
      opt.textContent = `${getFileCatLabel(cat)} (${formatInt(catCounts[idx] || 0)})`;
      catSelect.appendChild(opt);
    });
    catSelect.value = prevCat;

    typeSelect.innerHTML = `<option value="all">${esc(tr('file_type_all'))}</option>`;
    STATE.fwData.types.forEach((t, idx) => {
      const opt = document.createElement('option');
      opt.value = String(idx);
      opt.textContent = `${getFileTypeLabel(t)} (${formatInt(typeCounts[idx] || 0)})`;
      typeSelect.appendChild(opt);
    });
    typeSelect.value = prevType;

    // Update partition dropdown labels accurately from counts
    const partSel = $('#filePartSelect');
    const countsByPart = STATE.fwData.counts || {};
    const total = files.length || 21759;
    partSel.options[0].textContent = `${tr('file_part_all').replace(/\([\d.,]+\)/, '').trim()} (${formatInt(total)})`;
    if (partSel.options[1]) partSel.options[1].textContent = `SLP (${formatInt(countsByPart.SLP || 10)})`;
    if (partSel.options[2]) partSel.options[2].textContent = `p10 rootfs (${formatInt(countsByPart.p10 || 20375)})`;
    if (partSel.options[3]) partSel.options[3].textContent = `p11 /opt (${formatInt(countsByPart.p11 || 1374)})`;

    applyFirmwareFilters(false);
  }

  function applyFirmwareFilters(resetPage = true) {
    if (!STATE.fwData) return;
    const { files, desc_pool, partitions, types, categories } = STATE.fwData;
    const q = $('#fileSearchInput').value.trim().toLowerCase();
    const partVal = $('#filePartSelect').value;
    const catVal = $('#fileCatSelect').value;
    const typeVal = $('#fileTypeSelect').value;
    const keyOnly = $('#fileKeyOnly').checked;

    const partIdx = partVal === 'all' ? -1 : Number(partVal);
    const catIdx = catVal === 'all' ? -1 : Number(catVal);
    const typeIdx = typeVal === 'all' ? -1 : Number(typeVal);

    const out = [];
    for (let i = 0; i < files.length; i++) {
      const f = files[i];
      if (partIdx !== -1 && f[3] !== partIdx) continue;
      if (catIdx !== -1 && f[4] !== catIdx) continue;
      if (typeIdx !== -1 && f[2] !== typeIdx) continue;
      if (keyOnly && f[5] !== 1) continue;
      if (q) {
        const pathLower = f[0].toLowerCase();
        const descLower = (desc_pool[f[6]] || '').toLowerCase();
        if (!pathLower.includes(q) && !descLower.includes(q)) continue;
      }
      out.push(f);
    }

    const { col, dir } = STATE.fwSort;
    const mult = dir === 'asc' ? 1 : -1;
    out.sort((a, b) => {
      if (col === 'size') return (a[1] - b[1]) * mult;
      if (col === 'path') return a[0].localeCompare(b[0]) * mult;
      if (col === 'type') return (types[a[2]] || '').localeCompare(types[b[2]] || '') * mult;
      if (col === 'part') return (partitions[a[3]] || '').localeCompare(partitions[b[3]] || '') * mult;
      if (col === 'cat') return (categories[a[4]] || '').localeCompare(categories[b[4]] || '') * mult;
      if (col === 'desc') return (desc_pool[a[6]] || '').localeCompare(desc_pool[b[6]] || '') * mult;
      if (a[5] !== b[5]) return b[5] - a[5];
      if (a[1] !== b[1]) return b[1] - a[1];
      return a[0].localeCompare(b[0]);
    });

    STATE.fwFiltered = out;
    if (resetPage) STATE.fwPage = 1;
    renderFirmwarePage();
  }

  function renderFirmwarePage() {
    if (!STATE.fwData) return;
    const { partitions, types, categories, desc_pool } = STATE.fwData;
    const list = STATE.fwFiltered;
    const total = list.length;
    const totalPages = Math.max(1, Math.ceil(total / STATE.fwPageSize));
    STATE.fwPage = Math.min(Math.max(1, STATE.fwPage), totalPages);

    const start = (STATE.fwPage - 1) * STATE.fwPageSize;
    const slice = list.slice(start, start + STATE.fwPageSize);

    let totalBytesFiltered = 0;
    for (let i = 0; i < total; i++) totalBytesFiltered += list[i][1];

    $('#fileResultsSummary').textContent = total
      ? tr('files_shown', {
          s: formatInt(start + 1),
          e: formatInt(start + slice.length),
          t: formatInt(total),
          b: formatBytes(totalBytesFiltered)
        })
      : tr('files_none');

    $('#filePageInfo').textContent = tr('page_of', {
      p: formatInt(STATE.fwPage),
      t: formatInt(totalPages)
    });

    const jumpInput = $('#filePageJump');
    jumpInput.value = STATE.fwPage;
    jumpInput.max = totalPages;
    $('#filePrevPage').disabled = STATE.fwPage <= 1;
    $('#fileNextPage').disabled = STATE.fwPage >= totalPages;

    const tbody = $('#filesTableBody');
    if (!slice.length) {
      tbody.innerHTML = `<tr><td colspan="6" class="muted-sm">${esc(tr('files_empty_row'))}</td></tr>`;
      return;
    }

    tbody.innerHTML = slice.map((f, idx) => {
      const tCode = types[f[2]] || '';
      const partName = partitions[f[3]] || '';
      const catCode = categories[f[4]] || '';
      const desc = desc_pool[f[6]] || '';
      const isKey = f[5] === 1;
      const typeClass =
        tCode === 'bin' || tCode === 'fw' || tCode === 'kmod' ? 'badge-cyan' :
        tCode === 'sh' || tCode === 'unit' || tCode === 'udev' ? 'badge-emerald' :
        tCode === 'lib' ? 'badge-violet' : 'badge-neutral';

      return `
        <tr class="clickable-row ${isKey ? 'key-row' : ''}" data-fw-slice-idx="${idx}" tabindex="0">
          <td class="path-cell mono">
            ${isKey ? `<span class="badge badge-amber" title="${esc(tr('key_re_badge_title'))}">★ RE</span> ` : ''}
            <span>${esc(f[0])}</span>
          </td>
          <td class="mono num">${formatBytes(f[1])}</td>
          <td><span class="badge ${typeClass}">${esc(tCode)}</span></td>
          <td class="mono">${esc(partName)}</td>
          <td><span class="tag-muted">${esc(getFileCatLabel(catCode))}</span></td>
          <td class="desc-cell">${esc(desc)}</td>
        </tr>
      `;
    }).join('');

    $$('tr.clickable-row', tbody).forEach(row => {
      const openRow = () => {
        const item = slice[Number(row.dataset.fwSliceIdx)];
        if (item) openFileModal(item, row);
      };
      row.addEventListener('click', openRow);
      row.addEventListener('keydown', e => {
        if (e.key === 'Enter' || e.key === ' ') {
          e.preventDefault();
          openRow();
        }
      });
    });
  }

  function bindFirmwareExplorerEvents() {
    $$('.tabs-bar .tab-btn').forEach(btn => {
      btn.addEventListener('click', () => {
        const targetId = btn.getAttribute('aria-controls');
        $$('.tabs-bar .tab-btn').forEach(b => {
          b.classList.remove('active');
          b.setAttribute('aria-selected', 'false');
        });
        btn.classList.add('active');
        btn.setAttribute('aria-selected', 'true');
        $$('.tab-panel').forEach(p => {
          const match = p.id === targetId;
          p.hidden = !match;
          p.classList.toggle('active', match);
        });
      });
    });

    const debouncedApply = debounce(() => applyFirmwareFilters(true), 160);
    $('#fileSearchInput').addEventListener('input', debouncedApply);
    $('#filePartSelect').addEventListener('change', () => applyFirmwareFilters(true));
    $('#fileCatSelect').addEventListener('change', () => applyFirmwareFilters(true));
    $('#fileTypeSelect').addEventListener('change', () => applyFirmwareFilters(true));
    $('#fileKeyOnly').addEventListener('change', () => applyFirmwareFilters(true));

    $('#fileResetFilters').addEventListener('click', () => {
      $('#fileSearchInput').value = '';
      $('#filePartSelect').value = 'all';
      $('#fileCatSelect').value = 'all';
      $('#fileTypeSelect').value = 'all';
      $('#fileKeyOnly').checked = false;
      STATE.fwSort = { col: 'key', dir: 'desc' };
      $$('#filesTable th.sortable').forEach(h => h.setAttribute('aria-sort', 'none'));
      applyFirmwareFilters(true);
    });

    $$('#filesTable th.sortable').forEach(th => {
      const doSort = () => {
        const col = th.dataset.sort;
        if (STATE.fwSort.col === col) {
          STATE.fwSort.dir = STATE.fwSort.dir === 'asc' ? 'desc' : 'asc';
        } else {
          STATE.fwSort.col = col;
          STATE.fwSort.dir = col === 'size' ? 'desc' : 'asc';
        }
        $$('#filesTable th.sortable').forEach(h => h.setAttribute('aria-sort', 'none'));
        th.setAttribute('aria-sort', STATE.fwSort.dir === 'asc' ? 'ascending' : 'descending');
        applyFirmwareFilters(false);
      };
      th.addEventListener('click', doSort);
      th.addEventListener('keydown', e => {
        if (e.key === 'Enter' || e.key === ' ') {
          e.preventDefault();
          doSort();
        }
      });
    });

    $('#filePrevPage').addEventListener('click', () => {
      STATE.fwPage = Math.max(1, STATE.fwPage - 1);
      renderFirmwarePage();
    });
    $('#fileNextPage').addEventListener('click', () => {
      STATE.fwPage += 1;
      renderFirmwarePage();
    });
    $('#filePageJump').addEventListener('change', () => {
      STATE.fwPage = Number($('#filePageJump').value) || 1;
      renderFirmwarePage();
    });

    $('#exportJsonBtn').addEventListener('click', () => {
      const { partitions, types, categories, desc_pool } = STATE.fwData;
      const rows = STATE.fwFiltered.map(f => ({
        path: f[0],
        size_bytes: f[1],
        type: types[f[2]],
        partition: partitions[f[3]],
        category: getFileCatLabel(categories[f[4]]),
        key_re: f[5] === 1,
        description: desc_pool[f[6]]
      }));
      triggerDownload(
        `nx1-firmware-files-${STATE.lang}-${rows.length}.json`,
        JSON.stringify(rows, null, 2),
        'application/json'
      );
    });

    $('#exportCsvBtn').addEventListener('click', () => {
      const { partitions, types, categories, desc_pool } = STATE.fwData;
      const header = tr('csv_header');
      const lines = [header];
      const csvEsc = v => `"${String(v ?? '').replace(/"/g, '""')}"`;
      STATE.fwFiltered.forEach(f => {
        lines.push([
          csvEsc(f[0]),
          f[1],
          csvEsc(types[f[2]]),
          csvEsc(partitions[f[3]]),
          csvEsc(getFileCatLabel(categories[f[4]])),
          f[5] === 1 ? csvEsc(tr('yes')) : csvEsc(tr('no')),
          csvEsc(desc_pool[f[6]])
        ].join(','));
      });
      triggerDownload(
        `nx1-firmware-files-${STATE.lang}-${STATE.fwFiltered.length}.csv`,
        '\uFEFF' + lines.join('\n'),
        'text/csv;charset=utf-8'
      );
    });
  }

  function openFileModal(f, triggerEl) {
    STATE.lastModalTrigger = triggerEl || document.activeElement;
    const { partitions, categories, desc_pool } = STATE.fwData;
    const [path, size, typeIdx, partIdx, catIdx, isKey, descIdx] = f;
    const tCode = STATE.fwData.types[typeIdx];
    const partName = partitions[partIdx];
    const catCode = categories[catIdx];
    const desc = desc_pool[descIdx];

    STATE.fwModalCurrentPath = path;
    $('#fileModalPartTag').textContent = tr('modal_part_tag', {
      part: partName,
      cat: getFileCatLabel(catCode)
    });
    $('#fileModalTitle').textContent = path;
    $('#fileModalBody').innerHTML = `
      <div class="modal-kv-grid">
        <div class="meta-chip">
          <span class="meta-label">${esc(tr('modal_size_lbl'))}</span>
          <code>${formatBytes(size)} (${formatInt(size)} B)</code>
        </div>
        <div class="meta-chip">
          <span class="meta-label">${esc(tr('modal_type_lbl'))}</span>
          <code>${esc(getFileTypeLabel(tCode))} ${isKey ? `· ★ ${esc(tr('modal_key_re'))}` : ''}</code>
        </div>
        <div class="meta-chip">
          <span class="meta-label">${esc(tr('modal_part_lbl'))}</span>
          <code>${esc(partName)}</code>
        </div>
        <div class="meta-chip">
          <span class="meta-label">${esc(tr('modal_cat_lbl'))}</span>
          <code>${esc(getFileCatLabel(catCode))}</code>
        </div>
      </div>
      <div class="meta-chip" style="margin-top:12px;">
        <span class="meta-label">${esc(tr('modal_role_lbl'))}</span>
        <p style="margin:6px 0 0; color: var(--text-main);">${esc(desc)}</p>
      </div>
    `;
    $('#fileModalBackdrop').hidden = false;
    $('#closeFileModal').focus();
  }

  function closeFileModal() {
    $('#fileModalBackdrop').hidden = true;
    if (STATE.lastModalTrigger && typeof STATE.lastModalTrigger.focus === 'function') {
      STATE.lastModalTrigger.focus();
    }
  }

  function bindModalEvents() {
    $('#closeFileModal').addEventListener('click', closeFileModal);
    $('#closeFileModalFooter').addEventListener('click', closeFileModal);
    $('#fileModalBackdrop').addEventListener('click', e => {
      if (e.target === $('#fileModalBackdrop')) closeFileModal();
    });
    document.addEventListener('keydown', e => {
      if (e.key === 'Escape' && !$('#fileModalBackdrop').hidden) closeFileModal();
    });
    $('#copyFilePathBtn').addEventListener('click', () => {
      if (!STATE.fwModalCurrentPath) return;
      navigator.clipboard?.writeText(STATE.fwModalCurrentPath);
      const btn = $('#copyFilePathBtn');
      btn.textContent = tr('st_copied');
      setTimeout(() => { btn.textContent = tr('modal_copy_path'); }, 1200);
    });
  }

  function triggerDownload(filename, content, mime) {
    const blob = new Blob([content], { type: mime });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    URL.revokeObjectURL(url);
  }

  /* =========================================================================
     3B. PREFMAN EXPLORER (651 KEYS)
     ========================================================================= */
  function renderPrefmanExplorer() {
    if (!STATE.prefData) return;

    const sel = $('#prefCatSelect');
    const prevVal = sel.value || 'all';
    sel.innerHTML = `<option value="all">${esc(tr('pref_cat_all'))}</option>`;
    Object.entries(STATE.prefData.categories || {}).forEach(([catKey, catLabel]) => {
      const opt = document.createElement('option');
      opt.value = catKey;
      opt.textContent = catLabel;
      sel.appendChild(opt);
    });
    sel.value = prevVal;

    applyPrefFilters(false);
  }

  function applyPrefFilters(resetPage = true) {
    if (!STATE.prefData) return;
    const q = $('#prefSearchInput').value.trim().toLowerCase();
    const catKey = $('#prefCatSelect').value;
    const hiOnly = $('#prefHighlightOnly').checked;

    STATE.prefFiltered = STATE.prefData.entries.filter(e => {
      if (catKey !== 'all' && (e.cat_key || e.category) !== catKey) return false;
      if (hiOnly && !e.highlight) return false;
      if (q) {
        const hay = `${e.offset} ${e.name} ${e.value} ${e.category} ${e.note}`.toLowerCase();
        if (!hay.includes(q)) return false;
      }
      return true;
    });

    if (resetPage) STATE.prefPage = 1;
    renderPrefPage();
  }

  function renderPrefPage() {
    const list = STATE.prefFiltered;
    const total = list.length;
    const totalPages = Math.max(1, Math.ceil(total / STATE.prefPageSize));
    STATE.prefPage = Math.min(Math.max(1, STATE.prefPage), totalPages);
    const start = (STATE.prefPage - 1) * STATE.prefPageSize;
    const slice = list.slice(start, start + STATE.prefPageSize);

    $('#prefResultsSummary').textContent = total
      ? tr('pref_shown', { s: formatInt(start + 1), e: formatInt(start + slice.length), t: formatInt(total) })
      : tr('pref_none');
    $('#prefPageInfo').textContent = tr('page_of', { p: formatInt(STATE.prefPage), t: formatInt(totalPages) });
    $('#prefPrevPage').disabled = STATE.prefPage <= 1;
    $('#prefNextPage').disabled = STATE.prefPage >= totalPages;

    const tbody = $('#prefTableBody');
    if (!slice.length) {
      tbody.innerHTML = `<tr><td colspan="6" class="muted-sm">${esc(tr('pref_empty_row'))}</td></tr>`;
      return;
    }

    tbody.innerHTML = slice.map(e => `
      <tr class="${e.highlight ? 'key-row' : ''}">
        <td class="mono">${esc(e.offset)}</td>
        <td class="mono num">${e.size}</td>
        <td class="mono">${e.highlight ? '<span class="badge badge-cyan">7HACK</span> ' : ''}${esc(e.name)}</td>
        <td class="mono">${esc(e.value)}</td>
        <td><span class="tag-muted">${esc(e.category)}</span></td>
        <td class="desc-cell">${esc(e.note)}</td>
      </tr>
    `).join('');
  }

  function bindPrefmanEvents() {
    $('#prefSearchInput').addEventListener('input', debounce(() => applyPrefFilters(true), 140));
    $('#prefCatSelect').addEventListener('change', () => applyPrefFilters(true));
    $('#prefHighlightOnly').addEventListener('change', () => applyPrefFilters(true));
    $('#prefResetFilters').addEventListener('click', () => {
      $('#prefSearchInput').value = '';
      $('#prefCatSelect').value = 'all';
      $('#prefHighlightOnly').checked = false;
      applyPrefFilters(true);
    });
    $('#prefPrevPage').addEventListener('click', () => {
      STATE.prefPage = Math.max(1, STATE.prefPage - 1);
      renderPrefPage();
    });
    $('#prefNextPage').addEventListener('click', () => {
      STATE.prefPage += 1;
      renderPrefPage();
    });
  }

  /* =========================================================================
     3C. ST COMMANDS (31) & LIBCAPTURE OPS (143)
     ========================================================================= */
  function renderStCommandsAndOps() {
    if (!STATE.stData) return;

    const grid = $('#stGroupsGrid');
    grid.innerHTML = STATE.stData.groups.map(g => `
      <article class="panel st-group-card ${g.danger ? 'st-danger' : ''}">
        <div class="card-head">
          <span class="mono tag-muted">${esc(g.source)}</span>
          ${g.danger
            ? `<span class="badge badge-crimson">${esc(tr('st_danger_badge'))}</span>`
            : `<span class="badge badge-cyan">${esc(tr('st_cmd_count', { n: g.commands.length }))}</span>`}
        </div>
        <h3>${esc(g.group)}</h3>
        <div class="st-cmd-list">
          ${g.commands.map(c => `
            <div class="st-cmd-item">
              <div class="st-cmd-top">
                <code class="st-cmd-code">${esc(c.cmd)}</code>
                <button type="button" class="btn btn-xs btn-ghost copy-cmd-btn" data-cmd="${esc(c.cmd)}">${esc(tr('st_copy'))}</button>
              </div>
              <div class="st-cmd-desc">${esc(c.desc)}</div>
              <div class="st-cmd-use">${esc(tr('st_use_prefix'))} ${esc(c.use)}</div>
            </div>
          `).join('')}
        </div>
      </article>
    `).join('');

    $$('.copy-cmd-btn', grid).forEach(btn => {
      btn.addEventListener('click', () => {
        navigator.clipboard?.writeText(btn.dataset.cmd);
        btn.textContent = tr('st_copied');
        setTimeout(() => { btn.textContent = tr('st_copy'); }, 1200);
      });
    });

    // Capture framework ops
    const ops = STATE.stData.capture_framework_ops || [];
    const prefixes = ['ALL', 'LVIEW', 'CAP', 'REC', 'MOV', 'IP', 'OTHER'];
    const pillsWrap = $('#capPrefixPills');
    pillsWrap.innerHTML = '';

    prefixes.forEach(p => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `pill-btn${p === STATE.capPrefix ? ' active' : ''}`;
      btn.textContent = p === 'ALL' ? tr('graph_all', { n: ops.length }) : p;
      btn.addEventListener('click', () => {
        STATE.capPrefix = p;
        $$('.pill-btn', pillsWrap).forEach(b => b.classList.remove('active'));
        btn.classList.add('active');
        renderCapOpsGrid();
      });
      pillsWrap.appendChild(btn);
    });

    renderCapOpsGrid();
  }

  function renderCapOpsGrid() {
    if (!STATE.stData) return;
    const ops = STATE.stData.capture_framework_ops || [];
    const q = $('#capOpsSearch').value.trim().toLowerCase();
    const pref = STATE.capPrefix;

    const filtered = ops.filter(op => {
      if (q && !op.toLowerCase().includes(q)) return false;
      if (pref === 'ALL') return true;
      if (pref === 'LVIEW') return op.includes('LVIEW');
      if (pref === 'CAP') return op.includes('CAP_') || op.includes('CAPTURE');
      if (pref === 'REC') return op.includes('RECORD');
      if (pref === 'MOV') return op.includes('MOVING');
      if (pref === 'IP') return op.includes('_IP_') || op.includes('3D');
      return !op.includes('LVIEW') && !op.includes('CAP_') && !op.includes('CAPTURE') && !op.includes('RECORD') && !op.includes('MOVING');
    });

    $('#capOpsGrid').innerHTML = filtered.length
      ? filtered.map(op => `<span class="op-chip">${esc(op)}</span>`).join('')
      : `<span class="muted-sm">${esc(tr('cap_empty'))}</span>`;
  }

  function bindStCommandsEvents() {
    $('#capOpsSearch').addEventListener('input', debounce(renderCapOpsGrid, 120));
  }

  /* =========================================================================
     4. 7HACK SD-BOOT EXTENSION, OOTB MIGRATION, 14 RESEARCH NOTES, 25 ROADMAP & RELEASES
     ========================================================================= */
  function renderSdSetupSection() {
    if (!STATE.featuresData) return;
    const { migration_paths, exploits, roadmap, releases } = STATE.featuresData;

    // A. Migration tabs
    const tabsEl = $('#migrationTabs');
    tabsEl.innerHTML = '';
    migration_paths.forEach((m, idx) => {
      const active = m.id === STATE.activeMigration || (!migration_paths.some(x => x.id === STATE.activeMigration) && idx === 0);
      if (active) STATE.activeMigration = m.id;
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `mig-tab-btn${active ? ' active' : ''}`;
      btn.setAttribute('role', 'tab');
      btn.setAttribute('aria-selected', active ? 'true' : 'false');
      btn.innerHTML = `<span class="mig-id mono">${esc(m.id)}</span><strong>${esc(m.title)}</strong><span class="tag-muted">${esc(m.badge)}</span>`;
      btn.addEventListener('click', () => {
        STATE.activeMigration = m.id;
        $$('.mig-tab-btn', tabsEl).forEach(b => {
          b.classList.remove('active');
          b.setAttribute('aria-selected', 'false');
        });
        btn.classList.add('active');
        btn.setAttribute('aria-selected', 'true');
        renderMigrationDetail(m);
      });
      tabsEl.appendChild(btn);
    });

    const activeMigObj = migration_paths.find(m => m.id === STATE.activeMigration) || migration_paths[0];
    renderMigrationDetail(activeMigObj);

    // B. Exploits filter pills & cards
    const expPills = $('#exploitFilterPills');
    expPills.innerHTML = '';
    const expFilters = [
      { id: 'all', label: tr('exp_f_all', { n: exploits.length }) },
      { id: 'hw', label: tr('exp_f_hw') },
      { id: 'conn', label: tr('exp_f_conn') },
      { id: 'boot', label: tr('exp_f_sec') }
    ];
    expFilters.forEach(f => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `pill-btn${f.id === STATE.exploitFilter ? ' active' : ''}`;
      btn.textContent = f.label;
      btn.addEventListener('click', () => {
        STATE.exploitFilter = f.id;
        $$('.pill-btn', expPills).forEach(b => b.classList.remove('active'));
        btn.classList.add('active');
        renderExploitsGrid(exploits);
      });
      expPills.appendChild(btn);
    });
    renderExploitsGrid(exploits);

    // C. Roadmap wave pills & table
    const wavePills = $('#waveFilterPills');
    wavePills.innerHTML = '';
    ['all', 'W0', 'W1', 'W2', 'W3', 'W4', 'W5'].forEach(w => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `pill-btn${w === STATE.waveFilter ? ' active' : ''}`;
      btn.textContent = w === 'all' ? tr('rm_all') : w;
      btn.addEventListener('click', () => {
        STATE.waveFilter = w;
        $$('.pill-btn', wavePills).forEach(b => b.classList.remove('active'));
        btn.classList.add('active');
        renderRoadmapTable(roadmap);
      });
      wavePills.appendChild(btn);
    });
    renderRoadmapTable(roadmap);

    // D. Releases timeline
    $('#releasesGrid').innerHTML = releases.map(r => `
      <article class="panel release-card">
        <div class="card-head">
          <code class="trial-ver">${esc(r.ver)}</code>
          <span class="badge badge-cyan">${esc(r.scope)}</span>
        </div>
        <ul class="tech-list">
          ${r.items.map(it => `<li>${esc(it)}</li>`).join('')}
        </ul>
      </article>
    `).join('');
  }

  function renderMigrationDetail(m) {
    if (!m) return;
    let riskBadge = 'badge-emerald';
    if (/medium|주의|p10/i.test(m.risk)) riskBadge = 'badge-amber';
    else if (/controlled|통제/i.test(m.risk)) riskBadge = 'badge-cyan';

    $('#migrationDetail').innerHTML = `
      <div class="panel-header-row">
        <div>
          <span class="badge badge-cyan mono">${esc(m.id)} · ${esc(m.badge)}</span>
          <h4 style="margin:6px 0 0; font-size:1.15rem;">${esc(m.title)}</h4>
        </div>
        <span class="badge ${riskBadge}">${esc(tr('mig_risk'))}: ${esc(m.risk)}</span>
      </div>
      <div class="mig-detail-grid">
        <div class="mig-step">
          <span class="meta-label">${esc(tr('mig_detect'))}</span>
          <p>${esc(m.detect)}</p>
        </div>
        <div class="mig-step">
          <span class="meta-label">${esc(tr('mig_ootb'))}</span>
          <p>${esc(m.immediate_ootb)}</p>
        </div>
        <div class="mig-step">
          <span class="meta-label">${esc(tr('mig_target'))}</span>
          <p>${esc(m.persistent_target)}</p>
        </div>
        <div class="mig-step">
          <span class="meta-label">${esc(tr('mig_rollback'))}</span>
          <p>${esc(m.rollback)}</p>
        </div>
      </div>
    `;
  }

  function renderExploitsGrid(exploits) {
    const f = STATE.exploitFilter;
    const list = exploits.filter(ex => f === 'all' || ex.scope === f);

    $('#exploitsGrid').innerHTML = list.map(ex => {
      const impBadge = /crit|핵심/i.test(ex.impact) ? 'badge-crimson'
        : /high|높음|중\/상/i.test(ex.impact) ? 'badge-amber'
        : 'badge-cyan';
      return `
        <article class="panel exploit-card">
          <div class="card-head">
            <span class="mono badge badge-violet">${esc(ex.id)} · ${esc(ex.wave)}</span>
            <div style="display:flex; gap:6px; align-items:center;">
              ${renderEvidenceBadge(ex.evidence)}
              <span class="badge ${impBadge}">${esc(ex.impact)}</span>
            </div>
          </div>
          <h4>${esc(ex.title)}</h4>
          <p>${esc(ex.detail)}</p>
        </article>
      `;
    }).join('');
  }

  function renderRoadmapTable(roadmap) {
    const q = $('#roadmapSearch').value.trim().toLowerCase();
    const wf = STATE.waveFilter;
    const filtered = roadmap.filter(r => {
      if (wf !== 'all' && r.wave !== wf) return false;
      if (q) {
        const hay = `${r.name} ${r.inspired_by} ${r.status} ${r.basis}`.toLowerCase();
        if (!hay.includes(q)) return false;
      }
      return true;
    });

    const renderBar = (val, max = 5) => {
      const pct = Math.min(100, Math.round((val / max) * 100));
      return `
        <div class="rating-bar" title="${esc(tr('rm_out_of_5', { v: val }))}">
          <div class="rating-track"><div class="rating-fill" style="width:${pct}%"></div></div>
          <span class="mono">${val}/5</span>
        </div>
      `;
    };

    $('#roadmapTableBody').innerHTML = filtered.map(r => {
      const delta = r.feasibility_rev - r.feasibility_team;
      const deltaTag = delta > 0 ? `<span class="badge badge-emerald">+${delta}</span>` : '';
      const waveClass = r.wave === 'W0' || r.wave === 'W1' ? 'badge-cyan' :
                        r.wave === 'W2' || r.wave === 'W3' ? 'badge-emerald' : 'badge-violet';
      return `
        <tr>
          <td class="mono num">${r.id}</td>
          <td><strong>${esc(r.name)}</strong><br><span class="tag-muted">${esc(tr('rm_inspired'))} ${esc(r.inspired_by)}</span></td>
          <td><span class="badge ${waveClass}">${esc(r.wave)}</span></td>
          <td class="num">${renderBar(r.value)}</td>
          <td>
            <div class="mono" style="display:flex; align-items:center; gap:6px;">
              <span>${r.feasibility_team} → <strong>${r.feasibility_rev}</strong>/5</span>
              ${deltaTag}
            </div>
          </td>
          <td><span class="tag-muted">${esc(r.status)}</span></td>
          <td class="desc-cell">${esc(r.basis)}</td>
        </tr>
      `;
    }).join('');
  }

  function bindSdSetupEvents() {
    $('#roadmapSearch').addEventListener('input', debounce(() => {
      if (STATE.featuresData) renderRoadmapTable(STATE.featuresData.roadmap);
    }, 120));
  }

  /* =========================================================================
     5. COMPETITOR BENCHMARK NOVEMBER 2026 & CANVAS CHART
     ========================================================================= */
  const CHART_HITBOXES = [];

  function getChartSeries() {
    const isKo = STATE.lang === 'ko';
    return [
      { key: 'stock', label: 'NX1 Stock 1.41', color: '#64748B' },
      { key: 'nxks2', label: 'NX-KS2 2.88', color: '#F59E0B' },
      { key: 'sevenhack', label: '7Hack 2026', color: '#22D3EE' },
      { key: 'metol_nx500', label: 'Metol (NX500)', color: '#10B981' },
      { key: 'flagship_2026', label: isKo ? '2026 플래그십' : 'Flagship 2026', color: '#A78BFA' }
    ];
  }

  function renderCompetitorSection() {
    if (!STATE.compData) return;

    const { reference_bodies, categories_summary, matrix, matrix_categories } = STATE.compData;
    const chartSeries = getChartSeries();

    $('#competitorChartLegend').innerHTML = chartSeries.map(s => `
      <span class="leg-item"><i style="background:${s.color}"></i>${esc(s.label)}</span>
    `).join('');

    drawCompetitorChart(categories_summary);

    $('#refBodiesGrid').innerHTML = reference_bodies.map(b => `
      <div class="panel ref-body-card">
        <h4>${esc(b.brand)}</h4>
        <p>${esc(b.bodies)}</p>
      </div>
    `).join('');

    // Matrix Category Pills using canonical cat_key
    const catKeys = [];
    const seen = new Set();
    matrix.forEach(m => {
      const ck = m.cat_key || m.cat;
      if (!seen.has(ck)) {
        seen.add(ck);
        catKeys.push({
          key: ck,
          label: (matrix_categories && matrix_categories[ck]) || m.cat
        });
      }
    });

    const pillsEl = $('#matrixCatPills');
    pillsEl.innerHTML = '';

    const allBtn = document.createElement('button');
    allBtn.type = 'button';
    allBtn.className = `pill-btn${STATE.compFilter === 'all' ? ' active' : ''}`;
    allBtn.textContent = tr('matrix_all');
    allBtn.addEventListener('click', () => {
      STATE.compFilter = 'all';
      $$('.pill-btn', pillsEl).forEach(b => b.classList.remove('active'));
      allBtn.classList.add('active');
      renderMatrixTable();
    });
    pillsEl.appendChild(allBtn);

    catKeys.forEach(c => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `pill-btn${STATE.compFilter === c.key ? ' active' : ''}`;
      btn.textContent = c.label;
      btn.addEventListener('click', () => {
        STATE.compFilter = c.key;
        $$('.pill-btn', pillsEl).forEach(b => b.classList.remove('active'));
        btn.classList.add('active');
        renderMatrixTable();
      });
      pillsEl.appendChild(btn);
    });

    renderMatrixTable();
  }

  function bindCompetitorEvents() {
    const chartCanvas = $('#competitorChart');
    if (chartCanvas) {
      window.addEventListener('resize', debounce(() => drawCompetitorChart(), 150));

      chartCanvas.addEventListener('mousemove', e => {
        const rect = chartCanvas.getBoundingClientRect();
        const mx = e.clientX - rect.left;
        const my = e.clientY - rect.top;
        const hit = CHART_HITBOXES.find(h => mx >= h.x && mx <= h.x + h.w && my >= h.y && my <= h.y + h.h);
        const tt = $('#chartTooltip');
        if (hit) {
          tt.hidden = false;
          tt.innerHTML = `<strong>${esc(hit.cat)}</strong><div class="mono" style="color:${hit.color}">${esc(hit.series)}: <strong>${hit.val}/100</strong></div>`;
          positionTooltip(tt, mx, my, rect.width, rect.height);
        } else {
          tt.hidden = true;
        }
      });

      chartCanvas.addEventListener('mouseleave', () => {
        $('#chartTooltip').hidden = true;
      });
    }

    const matSearch = $('#matrixSearch');
    if (matSearch) {
      matSearch.addEventListener('input', debounce(renderMatrixTable, 120));
    }
  }

  function renderMatrixTable() {
    if (!STATE.compData) return;
    const { matrix } = STATE.compData;
    const catFilter = STATE.compFilter;
    const q = $('#matrixSearch').value.trim().toLowerCase();

    const filtered = matrix.filter(m => {
      const rowKey = m.cat_key || m.cat;
      if (catFilter !== 'all' && rowKey !== catFilter) return false;
      if (q) {
        const hay = `${m.cat} ${m.feature} ${m.competitors} ${m.sevenhack} ${m.status}`.toLowerCase();
        if (!hay.includes(q)) return false;
      }
      return true;
    });

    $('#matrixTableBody').innerHTML = filtered.map(m => {
      const isCeiling = (m.cat_key || '') === 'hw' || /out of scope|범위 외/i.test(m.status);
      let statusCls = 'badge-violet';
      if (isCeiling) statusCls = 'badge-amber';
      else if (/validated|ready|core|shipped|v0\.8|검증|준비|핵심|탑재/i.test(m.status)) statusCls = 'badge-emerald';
      else if (/unlocked|exploit|해금|익스플로잇/i.test(m.status)) statusCls = 'badge-cyan';

      return `
        <tr>
          <td><span class="badge ${isCeiling ? 'badge-amber' : 'badge-neutral'}">${esc(m.cat)}</span></td>
          <td><strong>${esc(m.feature)}</strong></td>
          <td class="desc-cell">${esc(m.competitors)}</td>
          <td class="desc-cell">${esc(m.stock)}</td>
          <td class="desc-cell">${esc(m.nxks2)}</td>
          <td class="desc-cell" style="color:var(--text-main); font-weight:500;">${esc(m.sevenhack)}</td>
          <td class="desc-cell">${esc(m.metol)}</td>
          <td><span class="badge ${statusCls}">${esc(m.status)}</span></td>
        </tr>
      `;
    }).join('');
  }

  let chartResizeObserver = null;

  function drawCompetitorChart(cats) {
    const data = cats || (STATE.compData && STATE.compData.categories_summary);
    const canvas = $('#competitorChart');
    if (!data || !canvas) return;
    const wrap = canvas.parentElement;
    if (!chartResizeObserver && wrap && typeof ResizeObserver !== 'undefined') {
      chartResizeObserver = new ResizeObserver(() => drawCompetitorChart());
      chartResizeObserver.observe(wrap);
    }
    const rect = wrap.getBoundingClientRect();
    const w = Math.max(300, rect.width);
    const h = Math.max(360, rect.height);
    const dpr = Math.min(window.devicePixelRatio || 1, 2);

    canvas.width = Math.floor(w * dpr);
    canvas.height = Math.floor(h * dpr);
    canvas.style.width = '100%';
    canvas.style.height = '100%';

    const ctx = canvas.getContext('2d');
    const isDark = document.documentElement.getAttribute('data-theme') !== 'light';
    const textMuted = isDark ? '#93A1B5' : '#4C5A6B';
    const textMain = isDark ? '#EEF2F7' : '#141920';
    const gridColor = isDark ? 'rgba(147,161,181,0.12)' : 'rgba(20,25,32,0.1)';
    const chartSeries = getChartSeries();

    ctx.save();
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    const pad = { top: 20, right: 20, bottom: 72, left: 42 };
    const plotW = w - pad.left - pad.right;
    const plotH = h - pad.top - pad.bottom;

    [0, 25, 50, 75, 100].forEach(val => {
      const y = pad.top + plotH - (val / 100) * plotH;
      ctx.strokeStyle = gridColor;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(pad.left, y);
      ctx.lineTo(w - pad.right, y);
      ctx.stroke();

      ctx.fillStyle = textMuted;
      ctx.font = '11px "JetBrains Mono", monospace';
      ctx.textAlign = 'right';
      ctx.textBaseline = 'middle';
      ctx.fillText(String(val), pad.left - 8, y);
    });

    CHART_HITBOXES.length = 0;
    const groupW = plotW / data.length;
    const barGap = 3;
    const groupInnerW = Math.min(groupW * 0.78, 125);
    const barW = Math.max(6, (groupInnerW - barGap * (chartSeries.length - 1)) / chartSeries.length);

    data.forEach((row, gIdx) => {
      const gx = pad.left + gIdx * groupW + (groupW - groupInnerW) / 2;

      chartSeries.forEach((s, sIdx) => {
        const val = row[s.key] || 0;
        const bh = Math.max(2, (val / 100) * plotH);
        const bx = gx + sIdx * (barW + barGap);
        const by = pad.top + plotH - bh;

        ctx.fillStyle = s.color;
        ctx.beginPath();
        roundRectPath(ctx, bx, by, barW, bh, 2);
        ctx.fill();

        CHART_HITBOXES.push({
          x: bx, y: by, w: barW, h: bh,
          cat: row.category, series: s.label, val, color: s.color
        });
      });

      const cx = pad.left + gIdx * groupW + groupW / 2;
      ctx.fillStyle = textMain;
      ctx.font = w < 640 ? '500 10px "IBM Plex Sans", "Noto Sans KR", sans-serif' : '600 11px "IBM Plex Sans", "Noto Sans KR", sans-serif';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'top';
      const words = row.category.split(' ');
      if (words.length >= 2 && w < 860) {
        const half = Math.ceil(words.length / 2);
        ctx.fillText(words.slice(0, half).join(' '), cx, pad.top + plotH + 10);
        ctx.fillText(words.slice(half).join(' '), cx, pad.top + plotH + 25);
      } else {
        ctx.fillText(row.category, cx, pad.top + plotH + 12);
      }
    });

    ctx.restore();
  }
})();
