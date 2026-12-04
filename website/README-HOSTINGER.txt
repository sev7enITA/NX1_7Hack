Samsung NX1 · 7Hack 2026 — Hostinger Deployment Guide (EN / 한국어)
=======================================================================

[ENGLISH]
1. UPLOAD VIA HOSTINGER hPanel (recommended):
   - Log in to Hostinger hPanel -> Websites -> Manage -> File Manager.
   - Open `public_html/` (or any subfolder, e.g. `public_html/nx1/`).
   - Upload `website-hostinger.zip` and extract it there.
   - Confirm the folder contains:
     * index.html
     * about.html  (Author page: Fabrizio Degni)
     * credits.html (Open-source repositories, pioneers & community acknowledgements)
     * .htaccess   (enables GZIP/Brotli for ~2.4 MB firmware-files.json -> ~320 KB over the wire)
     * assets/     (hero-nx1.png, ui-help-guide.png, ui-ghost-pano.png, ui-superres.png, ui-focus.png, ui-lumix.png, ui-peaking.png, styles.css, i18n.js, app.js, subpage.js)
     * data/en/    (English datasets, default)
     * data/ko/    (Korean datasets, switchable via topbar)
   - Delete `website-hostinger.zip` after extracting.

2. LOCAL PREVIEW BEFORE UPLOAD:
   - Do NOT open `index.html` via double-click (`file://`): browsers block `fetch('./data/...')` via CORS.
   - Run a local HTTP server from `website/`:
       cd website && python3 -m http.server 8080
   - Open http://localhost:8080 (or http://localhost:8080/?lang=ko for Korean).

3. LEGAL & PRIVACY NOTICE:
   - This static site contains and redistributes ZERO Samsung proprietary binaries (`NX1.bin` or extracted images).
   - Personal paired Bluetooth/Wi-Fi strings inside `prefman.json` are redacted.


[한국어]
1. HOSTINGER hPanel 업로드 방법 (권장):
   - Hostinger hPanel -> 웹사이트 -> 관리 -> 파일 관리자(File Manager)로 이동합니다.
   - `public_html/` (또는 `public_html/nx1/` 등 원하는 하위 폴더)로 들어갑니다.
   - `website-hostinger.zip` 파일을 업로드한 뒤 해당 위치에 압축 해제(Extract)합니다.
   - 다음 파일/폴더가 있는지 확인합니다:
     * index.html
     * about.html  (제작자 소개: Fabrizio Degni)
     * credits.html (오픈소스 저장소, 선구자 및 커뮤니티 크레딧)
     * .htaccess   (~2.4 MB firmware-files.json을 ~320 KB로 전송하는 GZIP/Brotli 설정 포함)
     * assets/     (hero-nx1.png, ui-help-guide.png, ui-ghost-pano.png, ui-superres.png, ui-focus.png, ui-lumix.png, ui-peaking.png, styles.css, i18n.js, app.js, subpage.js)
     * data/en/    (영문 데이터셋, 기본값)
     * data/ko/    (한국어 데이터셋, 상단 바에서 즉시 전환 가능)
   - 압축 해제 후 `website-hostinger.zip` 파일을 삭제합니다.

2. 업로드 전 로컬 미리보기:
   - `index.html`을 더블 클릭(`file://`)으로 열면 브라우저 CORS 정책으로 `fetch('./data/...')`가 차단됩니다.
   - `website/` 폴더에서 로컬 HTTP 서버를 실행하세요:
       cd website && python3 -m http.server 8080
   - 브라우저에서 http://localhost:8080 (한국어는 ?lang=ko)로 접속합니다.
