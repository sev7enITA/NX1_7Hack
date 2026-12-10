# Guida Rapida Utente — Samsung NX1 · 7Hack v1.5.1

**Guida del pacchetto sperimentale v1.5.1.** I nomi tra apici identificano le voci presenti in quel menu. Le prove su NX1 riportate dal progetto coprono alcune funzioni fino alla v1.4.1. La verifica fisica della v1.5.1 è pendente. Se usi questa versione, leggi prima la [procedura di disattivazione](../RESTORE.md).

La voce Super-Res allinea, fonde e ricampiona JPEG. Le dimensioni dipendono dagli originali. Eye-Zone indica un'area fissa in alto per l'AF a contrasto. ETTR propone all'operatore una regolazione. Prima di affidarti a Stop Active Job, tieni presente che il pacchetto può interrompere Bulb prima del normale rilascio del pulsante di scatto. La beta in preparazione è destinata a prove su corpo.

---

## 1. Come aprire 7Hack & usare la Guida Interattiva (`? GUIDE`)
- **Aprire il menu:** tieni premuto **`+/-` (EV) + `OK`**, oppure premi **`+/-` 2 volte**, oppure fai **swipe dall'alto verso il basso** dal bordo superiore del touchscreen LCD, oppure **tap a 2 dita**.
- **Muoversi nel menu a 3 colonne:** usa il **D-Pad (Su/Giù/Destra/Sinistra)**, una **qualsiasi delle 3 ghiere** (anteriore/posteriore/comando) o il **touchscreen** (trascina verticalmente nella colonna 3 per scorrere le voci oltre la pagina 1).
- **Aiuto contestuale in-camera (`? GUIDE`):** posizionati su qualsiasi funzione del menu e tocca **`? GUIDE`** nella barra inferiore oppure premi fisicamente **`DEL`**, **`FN`** o **`AEL`**. Si aprirà una finestra con la spiegazione precisa di **cosa fa**, **come si usa passo-passo** e **dove salva i file**. Premi `OK`, `MENU` o tocca un punto qualsiasi dello schermo per chiudere l'aiuto e restare nel menu.
- **Stato avanzamento (`7HACK BUSY`) & Stop Job (`Stop Active Job`):** mentre è in corso uno scatto o una fusione (Super-Res, Focus Stack, LUT, Bulb, HDR, Intervalometro), una barra sottile in alto mostra funzione, fase e secondi trascorsi (toccala per nasconderla senza fermare il job). Puoi comunque riaprire il menu 7Hack in qualsiasi momento (vedrai lo stato anche in basso) ed eseguire **`Stop Active Job`** in `Shooting > Super-Res` o `System > Status & Log` per interrompere l'operazione.
- **Schermo pulito:** all'accensione compare solo un banner di 4 secondi. L'eventuale pulsante flottante `7Hack` in alto a destra resta disattivato per non disturbare lo scatto (puoi riattivarlo temporaneamente da `Display & HUD > Show 7Hack Button`).

---

## 2. Shooting — Super-Resolution, JPEG Quality & Cattura Computazionale
- **Super-Res (`56MP 1.4x`, `112MP 2.0x`, `28MP Clean Stack`):**
  - *Come funziona:* scatta una raffica rapida di 4 foto e stima le traslazioni tra i JPEG, li allinea e li ingrandisce (ricampionamento bilineare + maschera di contrasto USM) e ridurre il rumore (con protezione anti-scia *Ghost Guard*).
  - *Come usarla:* mantieni stabile l’inquadratura con formato **JPG** o **RAW+JPG** (non solo RAW) e premi `OK`. I file vengono salvati in `DCIM/1017HACK/SR560001.JPG` / `SR110001.JPG` (`9072×5108` verificato su NX1 reale).
  - *Super-Res Last 4 JPGs:* fonde gli ultimi 4 JPEG già presenti su SD senza scattare di nuovo.
- **Trigger Armato (`S2`) & Countdown 5 secondi (`Trigger: Shutter S2` / `Trigger: 5s Countdown`):**
  - Selezionando Super-Resolution, Smart Stack A->B, Focus Bracket, HDR, Bulb Timer o Intervalometro la camera **non scatta più subito**: si arma lasciando libero l'autofocus nativo a mezza corsa (`S1`) e avvia la sequenza solo quando premi fisicamente lo scatto **`S2`** (premi `MENU`, `PB` o `DEL` per annullare con zero scatti).
  - In alternativa, imposta `Trigger: 5s Countdown` in `Shooting > Super-Res` per avere un conto alla rovescia **`5..4..3..2..1`** a schermo prima dello scatto.
- **File Browser & Image Viewer (`File Browser & Viewer`):**
  - Accessibile da `Shooting > Super-Res`, `Look & Color > Live LUT` e `System > Status & Log`.
  - Esplora **`7HACK`** (`DCIM/1017HACK`, ricette, log), **`DCIM`** e **`ALL SD`** inclusi **file e cartelle nascosti (`.*`)**, ordinati di default **dallo scatto più recente** e filtrabili (`ALL`, `IMG`, `SR`, `LUT`, `VID`, `TXT`, `HID`).
  - Supporta anteprima JPEG veloce con **zoom `2x`**, estrazione anteprima da **`.SRW` RAW**, lettura log/testo ed eliminazione protetta da conferma.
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
- **7Hack Web Studio v3 (`CONN > Web Remote > Start Web Studio v3` / `Web Studio at Boot`, porta `:8080`):**
  - Interfaccia web completa Mobile + Desktop 100% offline servita direttamente dalla fotocamera via Wi-Fi (`http://<IP_CAMERA>:8080`) o USB RNDIS (`http://192.168.77.1:8080`). Credenziali di servizio predefinite: utente **`7hack`**, password **`sev7en@lab`** (personalizzabile via `7hack/webremote_pass.txt` su SD).
  - Include **Live View + overlay Canvas** (Guide, Istogramma RGB/Luma, Zebra, Edge Peaking), Tap-to-AF, **Virtual NX1 Keypad**, controlli completi per Scatto/Super-Res/Stack/Bulb/HDR/Intervalometro, **Focus Pro & Rack Cinema**, 17 LUT + ricette `.7hr`, Bitrate/HUD, **Galleria & File Browser + Lightbox** (inclusi file nascosti, download ed eliminazione), **Sync Orologio RTC da browser**, GPS EXIF, telemetria, Hardware Self-Test, log e pulsante **STOP** per i job in corso.
- **Telnet Live (`CONN > Telnet Shell > Telnet Now + IP`, porta `23`):** password di servizio predefinita **`sev7en@lab`** (personalizzabile via `7hack/telnet_pass.txt` su SD). Ogni azione dal menu registra l'esito completo in `SD/7hack/logs/trace.log` (`actions.log` sugli errori).
- **Sicurezza (`Arm SD Kill Switch` / `System`):** crea il file `7hack-off` su SD per sospendere 7Hack al riavvio successivo senza toccare la memoria interna (`p10` resta sempre in sola lettura).
