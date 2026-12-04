# Guida Rapida Utente — Samsung NX1 · 7Hack v1.3.4

Questa guida spiega in modo pratico come aprire 7Hack, usare il pulsante di aiuto in-camera **`? GUIDE`**, leggere i log su SD e sfruttare correttamente ogni funzione verificata sulla fotocamera reale.

---

## 1. Come aprire 7Hack & usare la Guida Interattiva (`? GUIDE`)
- **Aprire il menu:** tieni premuto **`+/-` (EV) + `OK`**, oppure premi **`+/-` 2 volte**, oppure fai **swipe dall'alto verso il basso** dal bordo superiore del touchscreen LCD, oppure **tap a 2 dita**.
- **Muoversi nel menu a 3 colonne:** usa il **D-Pad (Su/Giù/Destra/Sinistra)**, una **qualsiasi delle 3 ghiere** (anteriore/posteriore/comando) o il **touchscreen** (trascina verticalmente nella colonna 3 per scorrere le voci oltre la pagina 1).
- **Aiuto contestuale in-camera (`? GUIDE`):** posizionati su qualsiasi funzione del menu e tocca **`? GUIDE`** nella barra inferiore oppure premi fisicamente **`DEL`**, **`FN`** o **`AEL`**. Si aprirà una finestra con la spiegazione precisa di **cosa fa**, **come si usa passo-passo** e **dove salva i file**. Premi `OK`, `MENU` o tocca un punto qualsiasi dello schermo per chiudere l'aiuto e restare nel menu.
- **Schermo pulito:** all'accensione compare solo un banner di 4 secondi. L'eventuale pulsante flottante `7Hack` in alto a destra resta disattivato per non disturbare lo scatto (puoi riattivarlo temporaneamente da `Display & HUD > Show 7Hack Button`).

---

## 2. Shooting — Super-Resolution, JPEG Quality & Cattura Computazionale
- **Super-Res (`56MP 1.4x`, `112MP 2.0x`, `28MP Clean Stack`):**
  - *Come funziona:* scatta una raffica rapida di 4 foto e sfrutta il micro-tremolio fisiologico naturale della mano per ricostruire dettagli sub-pixel (ricampionamento bilineare + maschera di contrasto USM) e ridurre il rumore (con protezione anti-scia *Ghost Guard*).
  - *Come usarla:* **impugna la camera normalmente a mano libera** (non agitare apposta la mano ed evita un treppiede rigido per 56/112 MP) con formato **JPG** o **RAW+JPG** (non solo RAW) e premi `OK`. I file vengono salvati in `DCIM/1017HACK/SR560001.JPG` / `SR110001.JPG` (`9072×5108` verificato su NX1 reale).
  - *Super-Res Last 4 JPGs:* fonde gli ultimi 4 JPEG già presenti su SD senza scattare di nuovo.
- **JPEG Quality (`Comp: None / Low / Med / High`):**
  - `None` = **Q100 4:4:4** (zero sottocampionamento croma) + `RAW+SuperFine` in camera;
  - `Low` (default) = **Q96 4:4:4** + `SuperFine`; `Med` = **Q88 4:2:2** + `Fine`; `High` = **Q75 4:2:0** + `Normal`.
  - `Re-Enc Last` permette di ricomprimere l'ultimo JPEG scattato salvando una copia in `DCIM/1017HACK/JPG_*.jpg`.
- **ETTR Highlight Lock:** legge il margine delle alte luci sul Live View (95% IRE) e calcola lo shift EV consigliato in stop (modalità esposimetrica *advisory*; imposta l'EV suggerito dalla ghiera prima dello scatto).
- **Motion-Trap Shutter:** memorizza lo sfondo dell'area centrale e scatta in automatico non appena entra un soggetto in movimento (ideale su treppiede per fauna/porta).
- **Pre-Capture (10 LV) & Flush Pre-Capture Now:** mantiene in RAM gli ultimi 10 fotogrammi Live View pronti al salvataggio istantaneo in `DCIM/1017HACK/` tramite `Flush Pre-Capture Now`.
- **Live Composite / Live ND / Live GND / Astro Stack / Focus Merge:** fondono in-camera scatti già effettuati in `DCIM` scrivendo il risultato in `DCIM/1017HACK/`. Per Astro Stack usa `Set Last as Dark Frame` su uno scatto a tappo chiuso per generare `7hack/recipes/dark_master.jpg`.

---

## 3. Display & HUD — Ghost Overlay (Onion-Skin) & Scopes
- **Ghost Align (`Ghost: Full`, `Pano Right ->`, `Pano Left <-`, `Pano Down v`, `Off`):**
  - *Ghost Full (38% Ref):* congela la scena attuale in sovraimpressione trasparente al 38% con mirino e angoli. Scatta la Foto 1, attiva `Ghost Full` prima di muovere camera o soggetto, poi riallinea perfettamente la Foto 2 (doppia esposizione, stop-motion, before/after, macro).
  - *Ghost Pano Right / Left / Down (45%):* copia il **30% del bordo** appena inquadrato sul lato opposto dello schermo. Scatta il Frame 1, attiva ad esempio `Pano Right ->`, ruota la camera verso destra finché il nuovo paesaggio combacia col fantasma a sinistra, scatta il Frame 2. Ottieni veri mosaici/panorami ottici da **60–100+ MP** senza cuciture sbagliate!
- **Scopes (`Waveform`, `RGB Parade`, `False Color`, `Zebra+Peaking`, `Histogram`):** analizzatori video ed esposimetrici dal vivo (funzionano su **LCD posteriore attivo**, non in EVF).
- **Guides (`Cinema 2.39`, `Vertical 9:16`):** linee guida click-through sovrapposte senza bloccare i comandi Samsung.

---

## 4. Focus & AF — Focus Pro, Trappola & Rack Cinema
- **Precision CDAF Lock / Portrait Eye-Zone AF:** supera le tolleranze grossolane del PDAF con una scansione motorizzata a 2 stadi + blocco parabolico sul picco massimo di nitidezza (centro o terzo superiore per occhi/ritratti).
- **Focus Trap Catch-AF:** calcola la soglia di nitidezza e aspetta fermo finché il soggetto entra nel piano di fuoco, scattando all'istante.
- **Live Dual Peaking HUD:** peaking ottico bicolore (ciano sui contorni, magenta sul piano esatto di massima nitidezza) + barra di nitidezza live in basso.
- **A/B Memory, Cinema Rack Ease (`2.5s / 5s`) & Smart A->B Auto-Stack (`7 / 11` piani):**
  1. Metti a fuoco il primo soggetto -> `Set Focus Point A`.
  2. Metti a fuoco il secondo punto (più lontano) -> `Set Focus Point B`.
  3. Lancia `Cinema Rack Ease` per un passaggio di fuoco fluido con accelerazione S-Curve in video, oppure `Smart A->B Auto-Stack` per scattare e fondere automaticamente 7 o 11 piani di profondità di campo!

---

## 5. Look & Color — 14 LUT LUMIX Real Time & Fujifilm + Ricette `.7hr`
- **Develop (28MP JPEG):** applica una LUT 3D 17³ (`LUMIX BlockBuster-S`, `Smoky`, `Bloom`, `Backlight-N`, `Nisebeni`, `L.ClassicNeo`, `L.Monochrome D`, `Fuji Classic Chrome`, `Classic Neg`, `Velvia`, `Eterna`, `Nostalgic Neg`, `Reala Ace`, `Acros`) all'ultimo scatto salvando il JPEG elaborato in `DCIM/1017HACK/LUT_*.jpg`.
- **Live LUT (Real-Time LCD Preview):** mostra la LUT in tempo reale sul display posteriore mentre inquadri (scegli `Live LUT: OFF` per disattivare).
- **`.7hr Recipes`:** profili testuali portatili (`Recipe Slots 1..6` salvano anche la configurazione binaria completa della camera).

---

## 6. Movie & Cine, Connect & System
- **Video Bitrate (`4K Master 200M`, `FHD 120p 180M`, `NX-KS2 160M`, `Stock`)**: applicati in RAM (nessuna modifica permanente). Esegui prima `SD Write Benchmark` per verificare la velocità reale della tua scheda SD.
- **Stealth REC (`+/- + AEL`):** spegne LCD ed EVF e avvia/ferma la registrazione video in modo discreto.
- **Web Remote v2 (`mlan0` Wi-Fi & USB RNDIS `192.168.77.1:8080`):** live view sul telefono/PC, scatto, Touch-AF, metering ETTR e **GPS Geotagging EXIF non distruttivo**. Credenziali di servizio predefinite: utente **`7hack`**, password **`sev7en@lab`** (personalizzabile via `7hack/webremote_pass.txt` su SD).
- **Telnet Live (`CONN > Telnet Shell > Telnet Now + IP`, porta `23`):** password di servizio predefinita **`sev7en@lab`** (personalizzabile via `7hack/telnet_pass.txt` su SD). Ogni azione dal menu registra l'esito completo in `SD/7hack/logs/trace.log` (`actions.log` sugli errori).
- **Sicurezza (`Arm SD Kill Switch` / `System`):** crea il file `7hack-off` su SD per sospendere 7Hack al riavvio successivo senza toccare la memoria interna (`p10` resta sempre in sola lettura).
