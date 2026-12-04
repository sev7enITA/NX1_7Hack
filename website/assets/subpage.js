/* ==========================================================================
   Samsung NX1 · 7Hack 2026 — Subpage Controller (About & Credits)
   Shares EN/KO i18n, Dark/Light theme, Mobile nav & Legend popover with app.js
   ========================================================================== */
(function () {
  'use strict';

  const STATE = {
    lang: 'en',
    theme: 'dark'
  };

  const $ = (sel, root = document) => root.querySelector(sel);
  const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));

  function getLangPack(lang) {
    const dict = window.NX1_I18N || {};
    return dict[lang] || dict.en || {};
  }

  function tr(key) {
    const pack = getLangPack(STATE.lang);
    const enPack = getLangPack('en');
    return pack[key] !== undefined ? pack[key] : (enPack[key] !== undefined ? enPack[key] : key);
  }

  function trStrict(key) {
    const pack = getLangPack(STATE.lang);
    if (pack[key] !== undefined) return pack[key];
    const enPack = getLangPack('en');
    return enPack[key] !== undefined ? enPack[key] : null;
  }

  function resolveInitialLang() {
    try {
      const qLang = new URLSearchParams(window.location.search).get('lang');
      if (qLang === 'en' || qLang === 'ko') return qLang;
    } catch (_) {
      // Ignore query parsing failures
    }
    try {
      const saved = localStorage.getItem('nx1_7hack_lang');
      if (saved === 'en' || saved === 'ko') return saved;
    } catch (_) {
      // Ignore storage access failures
    }
    return 'en';
  }

  function updateThemeButton(theme) {
    const icon = $('#themeIcon');
    const lbl = $('#themeLabel');
    if (icon) icon.textContent = theme === 'dark' ? '☀' : '☾';
    if (lbl) lbl.textContent = theme === 'dark' ? tr('theme_light') : tr('theme_dark');
  }

  function applyTheme(theme) {
    STATE.theme = theme === 'light' ? 'light' : 'dark';
    document.documentElement.setAttribute('data-theme', STATE.theme);
    try {
      localStorage.setItem('nx1_7hack_theme', STATE.theme);
    } catch (_) {
      // Ignore storage write errors
    }
    updateThemeButton(STATE.theme);
  }

  function applySubpageI18n() {
    document.documentElement.lang = STATE.lang;
    const titleKey = document.body.dataset.pageTitleKey;
    const descKey = document.body.dataset.pageDescKey;
    const tVal = titleKey ? trStrict(titleKey) : null;
    if (tVal !== null) document.title = tVal;
    const metaDesc = $('meta[name="description"]');
    const dVal = descKey ? trStrict(descKey) : null;
    if (metaDesc && dVal !== null) metaDesc.setAttribute('content', dVal);

    $$('[data-i18n]').forEach(el => {
      const val = trStrict(el.dataset.i18n);
      if (val !== null) el.textContent = val;
    });
    $$('[data-i18n-html]').forEach(el => {
      const val = trStrict(el.dataset.i18nHtml);
      if (val !== null) el.innerHTML = val;
    });
    $$('[data-i18n-aria]').forEach(el => {
      const val = trStrict(el.dataset.i18nAria);
      if (val !== null) el.setAttribute('aria-label', val);
    });

    $$('.lang-btn').forEach(btn => {
      const active = btn.dataset.lang === STATE.lang;
      btn.classList.toggle('active', active);
      btn.setAttribute('aria-pressed', active ? 'true' : 'false');
    });

    updateThemeButton(STATE.theme);
  }

  function initSubpage() {
    STATE.lang = resolveInitialLang();
    let savedTheme = 'dark';
    try {
      savedTheme = localStorage.getItem('nx1_7hack_theme') || 'dark';
    } catch (_) {
      savedTheme = 'dark';
    }
    applyTheme(savedTheme);
    applySubpageI18n();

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

    const themeBtn = $('#themeToggle');
    if (themeBtn) {
      themeBtn.addEventListener('click', () => {
        applyTheme(STATE.theme === 'dark' ? 'light' : 'dark');
      });
    }

    $$('.lang-btn').forEach(btn => {
      btn.addEventListener('click', () => {
        const nextLang = btn.dataset.lang === 'ko' ? 'ko' : 'en';
        if (nextLang === STATE.lang) return;
        STATE.lang = nextLang;
        try {
          localStorage.setItem('nx1_7hack_lang', STATE.lang);
        } catch (_) {
          // Ignore storage errors
        }
        applySubpageI18n();
      });
    });
  }

  document.addEventListener('DOMContentLoaded', initSubpage);
})();
