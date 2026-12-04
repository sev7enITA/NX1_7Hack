# 09 · Cross-check: cosa non va (stato al 29-11-2026, v0.5.0-start)

Elenco onesto di tutto ciò che non funziona, che non è verificato o che ho sbagliato, per un controllo incrociato.
Ogni voce indica dove guardare. Le prove sul campo sono in `docs/re-notes/nx1-live-1.41.md` e `docs/re-notes/raw/`.

## A. Critico, stato attuale della tua NX1

| # | Problema | Stato | Dove guardare |
|---|---|---|---|
| A1 | **La partizione di sistema (p10) ha un'incoerenza ext4** dopo l'installazione 0.4.0. Durante la scrittura: `ext4_mb_generate_buddy … 3907 clusters in bitmap, 3908 in gd`. A ogni avvio: `ext4_lookup … deleted inode referenced: 44`. La camera funziona (foto, tasti, touch ok). | **Decisione dell'utente (29-11): nessun riflash.** La camera resta com'è e si verifica 7Hack sul firmware modificato con la modalità `start` (C1), che non scrive mai sul sistema. Il riflash 1.41 resta solo come istruzione in `RESTORE.md` | `raw/dmesg-install-0.4.0.txt`, `raw/diag-0.4.1-hook-ext4.txt`, `docs/08` sez. 0 |
| A2 | **Causa (errore mio di progetto):** a ogni avvio completo la camera ripristina l'immagine di fabbrica, che contiene anche la copia in memoria della struttura della partizione di sistema. Scrivere su p10 da una camera avviata usa metadati vecchi. NX-KS2 aveva già modificato p10, quindi la copia in memoria e il disco non coincidevano più. | Installazione e disinstallazione **bloccate sulla camera** dalla v0.4.2 (restano solo nell'emulatore) | `sdcard/7hack/installer/install-7hack.sh` ("SAFETY STOP") |
| A3 | **7Hack è installato ma non parte mai.** `udevd` non riesce a leggere la regola `99-7hack.rules` (errore A1): niente `7hack-wake`, niente `keyscan`, niente menu, niente splash. | Aggirato dalla modalità `start` (C1): 7Hack parte dal trigger SD, senza la regola udev | `raw/diag-0.4.1-hook-ext4.txt` |
| A4 | Sulla camera restano: `/usr/local/bin/7hack-wake`, `/etc/udev/rules.d/99-7hack.rules`, `bluetoothd` di serie (su p10, rimossi dal reflash); `/opt/usr/7hack` (payload 0.4.0) e `/opt/usr/7hack-disabled/nx-ks` (NX-KS2), entrambi su p14, che il reflash non tocca. | Dopo il reflash: p14 resta, è innocuo | `raw/install-0.4.0-record.txt` |
| A5 | NX-KS2 non è più attivo (spostato da parte, non cancellato). | Voluto, ma senza 7Hack attivo hai perso le funzioni di NX-KS2 | — |

## B. Errori di progetto miei, già corretti o ritirati

| # | Errore | Correzione |
|---|---|---|
| B1 | Hook H2 (servizio systemd): non può partire, perché nell'immagine di fabbrica `multi-user.target` è già raggiunto | Scartato dopo la diagnostica 0.3.0 |
| B2 | Hook H4 (regola udev) con scrittura su p10 "atomica": sicura solo in teoria | Vietata (A2) |
| B3 | Menu su doppio clic di EV: secondo upstream funziona **solo su NX500** | Aggiunto ± + OK (0.4.1), **mai visto funzionare** |
| B4 | Ti avevo detto che bastava spegnere e riaccendere per far scattare il trigger: serve togliere la batteria | README corretto |
| B5 | Tenere sveglia la camera con `st app nx menu powersave off`: ha bloccato il sistema | Disattivato (0.2.9) |
| B6 | `prefman` sulla sezione 1 riavvia la camera e, insieme alla ripresa, ha causato un loop di riavvii | Solo la sezione 0, più la protezione anti-loop (0.2.12) |
| B7 | `usb_online=2` (cavo collegato) non gestito | Corretto (0.2.10) |
| B8 | Istruzione ambigua: "scollega il cavo" (dal Mac invece che dalla camera) | README corretto |

## C. Prossimo passo di progetto (da fare)

| # | Cosa |
|---|---|
| C1 | **Fatto in 0.5.0, da verificare sulla camera: `MODE=start`** (`sdcard/7hack/start.sh`). A ogni avvio completo con la SD inserita: aggiorna il payload in `/opt/usr/7hack` (solo partizione utente), avvia `init` (keyscan + splash), scrive `logs/start-*.txt` sulla SD con `start_result=OK` se keyscan gira. Trigger lasciato armato; `7hack-off` sulla SD = non parte niente. 86/86 test in emulazione. Progetto originale: payload in `/opt/usr/7hack`, montata dopo il ripristino, quindi sicura. Avvio a ogni accensione completa con il trigger SD già verificato (`info.tg` → `7h.sh` → `/opt/usr/7hack/init`). Si chiude `dfmsd` e `keyscan` resta attivo anche dopo spegnimenti e accensioni normali (la camera va in sospensione, non riparte da zero). Da verificare. |
| C2 | Form B, un vero firmware 7Hack `nx1.bin` (versione visibile nel menu Samsung): servirebbe anche un'immagine di avvio **rigenerata** (`/etc/snapshot`), mai un rootfs modificato sotto l'immagine Samsung. È ricerca. |

## D. Non verificato o ancora sconosciuto

| # | Cosa | Note |
|---|---|---|
| D1 | L'aggiornamento 1.41 → 1.41 dal menu della camera è accettato? | Non verrà provato sulla tua camera (decisione 29-11). `RESTORE.md` si basa su questo. La versione viene confrontata campo per campo: uguale dovrebbe passare. Mai provato |
| D2 | Perché la camera si spegne da sola dopo circa 40 s di letture e scritture intense | Watchdog sospetto. Aggirato con letture rallentate e ripresa |
| D3 | Cosa vuol dire `APPPREF_POWER_SAVE=1`: è rimasto 1 anche dopo che lo avevi cambiato | Probabilmente non è la durata |
| D4 | Il trigger SD a volte non scatta (es. 17:23→17:43) pur armato | Dipende da come si avvia; nessun registro |
| D5 | Il menu DEV (`nx_dev.adj`, metodo di Vasile) sulla 1.41 | La fonte dice "not for current firmwares" |
| D6 | Il menu `mod_gui` e `keyscan` avviati da `/opt/usr` non sono mai stati visti funzionare sulla tua camera: è il primo test della 0.5.0 (± + OK, splash) | Il `keyscan` di upstream ha comportamenti interni (cambio AF, percorsi `/opt/usr/devel/scripts`): da leggere in `vendor/src/keyscan.c` |
| D7 | Livello batteria: non c'è `/sys/class/power_supply`. Il kernel stampa `Battery event … 82`, ancora da decodificare | — |
| D8 | Analisi di boot0 per la combinazione di recovery della NX1 | Non fatta |
| D9 | Domande per i tuoi team (`docs/07-team-questions.md`) | Non ancora inviate |

## E. Prodotto rispetto all'obiettivo 2026

| # | Cosa |
|---|---|
| E1 | Quasi tutte le funzioni W1–W5 dell'analisi di mercato **non esistono ancora**: nel menu sono voci "coming soon" con descrizione e Wave |
| E2 | Funzionano davvero solo il backup (validato) e la diagnostica. Gli strumenti di Otto (focus stack/buttons, popup) esistono ma non sono mai partiti dal menu sulla camera |
| E3 | Splash solo testuale; uno splash con immagine richiede la toolchain EFL/glibc 2.13 (Wave 1) |

## F. Licenze e repository

| # | Cosa |
|---|---|
| F1 | Repository solo locale, nessun push |
| F2 | Gli strumenti GPLv3 di ottokiksmaler (`mod_gui`, `keyscan`, popup, focus_*) vengono distribuiti nel pacchetto SD: i sorgenti sono in `vendor/src`, ma `vendor/` è scaricato da `tools/vendor.sh` e non è nel repository. Per pubblicare servono il sorgente o un link con la versione esatta |
| F3 | Nessun file Samsung nel repository (firmware ed estrazioni sono in `build/` e `firmware/`, esclusi da git) |

## G. Effetto a lungo termine dell'errore ext4 (A1), da tenere d'occhio

| # | Cosa |
|---|---|
| G1 | Senza riflash l'incoerenza su p10 resta. La modalità `start` non scrive su p10, quindi non la peggiora. Il sistema monta p10 in sola lettura: non dovrebbe propagarsi, ma la diagnostica (`MODE=diag`) va ripetuta ogni tanto per controllare i messaggi `EXT4-fs error` |
| G2 | I due file 7Hack su p10 (`7hack-wake`, `99-7hack.rules`) restano lì inattivi: non si possono togliere senza scrivere su p10 |

## H. 0.6.0 "fundamenta": correzioni P0 dall'assessment (`../assessment/ASSESSMENT-7Hack.md`)

Tutte provate in emulazione (97/97), **nessuna ancora provata sulla camera**.

| Assessment | Correzione | File |
|---|---|---|
| 4.4a splash doppio | `init` non esegue più `auto/`: lo fa già `keyscan` (avvio e risveglio). Lo splash compare una volta per avvio completo (`/tmp/7hack-splash.done`) | `payload/init`, `scripts/splash.sh` |
| 4.4b keyscan doppi | `init` ferma ogni altro `keyscan` (NX-KS2, live SD) prima di avviare il suo | `payload/init` |
| 4.4c crash su EVF | menu e popup forzano il LCD (`st app disp lcd`) e rimettono `auto` alla fine | `scripts/env.sh`, `EV_OK.sh` |
| 4.4d/e tasto EV | tolto `EV_EV.sh` (doppio clic EV disattivato su NX1); testo corretto: «Menu: hold +/- and press OK» | `payload/scripts`, `boot.sh` |
| 4.4f DEV menu | tolte le voci `nx_dev.adj` (non funziona su 1.41) | `system.cfg` |
| 4.4g AF lasciato in MF | `bracket-focus` salva `AFMODE` e lo rimette; se non riesce a leggerlo lo dice a schermo | `src/mods/7h-ctl.c`, `focus_bracket.sh` |
| 4.4i USB | `start` non parte con il cavo collegato e lo dice a schermo | `start.sh` |
| 4.4j testo | «7Hack 0.6.0 active», non più «custom firmware» | `splash.sh` |
| 4.3 telnet | mai più shell di root senza password: `telnetd -l tlogin.sh` chiede la password 7Hack (SHA-256 con sale in `/opt/usr/7hack/state/telnet.pw`, impostata dal menu Connect). Senza password telnet non parte | `tlogin.sh`, `telnet_*.sh` |
| 7.1 diagnostica | watchdog, swap/zram, log del bootloader (causa dell'ultimo avvio), batteria (`st bat`, `st micom bat`, vconf, sysfs), `df /` contro `dumpe2fs -h` di p10, errori ext4, governor | `diag.sh` |
| 7.2 installer | batteria da `st bat get_soc` (blocca sotto 30 %); priorità I/O e CPU minime; heartbeat con swap e watchdog. **Il watchdog non viene toccato** finché la prova 2 non dice quale dei due spegne la camera | `installer/install.sh` |
| 4.6 licenze | gli strumenti di ottokiksmaler sono **AGPL-3.0** (non GPLv3): corretto `CREDITS`/`README`; il pacchetto SD include testo della licenza e sorgenti | `LICENSES/`, `Makefile` |
| — | aggiornare il payload conserva le scelte dell'utente (`auto/`) e la password telnet | `start.sh` |
| — | il pacchetto non include più file nascosti (una cartella `.mimosa` di un altro strumento era finita nel payload sorgente) | `Makefile` |

**Ancora aperto dopo la 0.6.0**: menu in camera al posto del file `MODE` (P1), stati S0–S3 (P1), giornale delle
preferenze (P1), voci «coming soon» (35 su 85), avvio a ogni accensione senza la SD 7Hack (L1b, dopo la prova di
recovery), firmware `nx1.bin` 7Hack (L2, ricerca).

## I. 0.7.0: tutte le voci del menu sono reali (nessun «coming soon»)

Provato in emulazione (106/106). **Sulla camera non è ancora stato visto nulla di questo**: ogni voce è da verificare.

| Area | Novità 0.7.0 |
|---|---|
| Accesso al menu | pulsante **7Hack** sullo schermo (come il [NX-KS] di NX-KS2, `onscreen_key` upstream); **swipe dal bordo alto** verso il basso; **± due volte**; **± tenuto + OK**. Nuovo programma nostro `7h-keys` (C statico) al posto di `keyscan`: corregge il bug NX1 (una pressione di ± valeva come «EV_EV») |
| Mod attive di default | pulsante 7Hack, splash, nessun limite di registrazione video (`0x306d`), scatto senza obiettivo (`0x3071`). Valori originali salvati in `state/prefs.orig`, togliendo la spunta tornano |
| Mod attivabili | tasti camcorder (otturatore = REC), AF sul pulsante AF-ON, niente spegnimento automatico, screenshot Samsung, ricetta 1 all'accensione, telnet con password, LED |
| Foto | timer bulb, HDR (bracketing AE della camera a raffiche), intervallometro, time-lapse avanzato con smoothing EV (upstream `mod_lapse`), focus bracketing e stacking |
| Video | registrazione stealth (anche ± + AEL), clip a raffica, calcolatore angolo otturatore, rack focus A→B, video pulito |
| Messa a fuoco | memoria infinito (astro), punti A e B, rack focus |
| Look | ricette a 6 posti (preferenze sezione 0 con `prefman save_file/load_file`) |
| Connessione | **web remote** dal browser del telefono (foto, video, orologio dal telefono, stato; password), upload FTP delle foto nuove, telnet con password |
| Stato | batteria, contatore scatti e accensioni |

Tolte dal menu e spostate nella `ROADMAP` (servono ricerca): profili bitrate, linee di inquadratura, scopes, LUT,
ND/composite/astro stack, ETTR, starry AF, pre-capture, silent shutter, wake-lapse, SFTP, geotag.

Limite noto da verificare: dopo un avvio con la batteria appena rimessa lo schermo può restare nero finché non si
spegne e riaccende una volta con l'interruttore (visto in 0.6.0).

## J. 0.7.1: file `._*` del Mac (30-11-2026)

- **Prova 0.6.0 sulla camera (log `start-20140101-231514.txt`)**: payload 0.4.0-menu → 0.6.0 installato in
  `/opt/usr/7hack`, programma dei tasti in esecuzione, `start_result=OK`. L'avvio da SD senza scritture su p10 funziona.
- Copiando la cartella `7hack` con il Finder il Mac crea un file `._<nome>` per ogni file (129 sulla SD del 30-11).
  Non venivano eseguiti (i pattern `*.sh` e `glob()` saltano i nomi che iniziano con il punto), ma finivano copiati
  nella memoria della camera. Dalla 0.7.1 `boot.sh` (modalità start, copia in RAM) e l'installer li cancellano prima
  della copia in `/opt/usr/7hack`. Test: 109/109 in emulazione (2 nuovi).

## K. 0.8.0: perché la 0.7.1 «non partiva» e i gesti touch (30-11-2026, revisione estera)

**Nessuna prova su camera**: tutto quanto segue è verificato solo in emulazione (bash reale della camera e binari ARM
sotto qemu). Sul campo resta da provare ogni punto.

| # | Problema | Cosa si è visto | Correzione |
|---|---|---|---|
| K1 | **Su una camera aggiornata da una versione precedente il pulsante 7Hack non compare.** Al primo avvio della 0.7.x su un corpo con la 0.6.0 (il caso della camera di riferimento), `start.sh` cancellava dal nuovo payload i mod attivi di default e ripristinava solo quelli della versione installata: con la 0.6.0 solo lo splash. Il pulsante non veniva mai attivato; tasti e gesti restavano l'unica via per il menu | Riprodotto in emulazione | `scripts/defaults` elenca i mod di default (pulsante, splash); `start.sh` li attiva a ogni avvio a meno che l'utente li abbia spenti dal menu (scelta registrata in `state/mods.off` da `off_<mod>.sh`) |
| K2 | I mod dell'utente ricopiati durante un aggiornamento perdevano il permesso di esecuzione: il menu li mostrava spenti mentre giravano | Riprodotto in emulazione | `chmod 0755` sulle copie |
| K3 | Nessun riscontro a schermo: se qualcosa falliva la camera sembrava semplicemente «stock» | — | Ogni passo è scritto sull'OSD di fabbrica (testo verde di `dfmsd`, funziona senza EFL e con qualsiasi display) e sulla SD (`7hack/logs/start-*.txt`, `7h-keys-status.txt`); pacchetto incompleto → messaggio + `boot-error.txt` |
| K4 | Uscita dalla factory mode con SIGTERM; l'installer validato sul campo usa SIGKILL + 2 s | — | `killall -KILL dfmsd; sleep 2` |
| K5 | «Schermo nero» dopo l'avvio freddo (visto in 0.6.0): sospetto la commutazione di display (`st app disp lcd`/`auto`) fatta dal popup di avvio | Non provato | Nessuna commutazione nel percorso d'avvio; `env.sh` commuta sul retro schermo solo se l'EVF è davvero il monitor (come NX-KS2); lo splash non commuta mai; il pulsante è disegnato solo se il retro schermo è il monitor |
| K6 | `7h-keys`: thread (pthread in un binario statico glibc 2.36 su kernel 3.5: mai provato sulla camera), nessun gesto a due dita, gli script di `auto/` in ordine alfabetico (prima `prefman`, poi il pulsante) | — | Riscritto senza thread; swipe dal bordo alto (y < 25, > 120 px, < 1 s), **tap con due dita**; `auto/order` (pulsante e splash per primi); timeout 30 s per script di `auto/`; riapre i device se spariscono; file di stato e log di debug (`state/keys.debug`) |
| K7 | Mod che scrivono preferenze Samsung (rec limit, scatto senza obiettivo) attivi di default dal 0.7.0: `prefman set` non è mai stato provato su questa camera dal team | — | Non più attivi di default: si attivano dal menu (Mods) |

Come aprire il menu dalla 0.8.0: swipe dall'alto verso il basso sul touch, pulsante **7Hack**, tap con due dita,
± due volte, ± tenuto + OK. Display > **Clean view** nasconde il pulsante (i gesti restano). `tools/copy-to-sd.sh`
copia il pacchetto sulla scheda senza i file `._*` del Finder.

Test in emulazione: 129/129 (`tests/installer/run.sh`, bash reale della camera e binari ARM sotto qemu) + 5/5
(`tests/test_slpfw.py`) = 134. In più un percorso completo con il pacchetto reale (`7h.sh` → `boot.sh` →
`start.sh` → `init` → `7h-keys`): `start_result=OK`, programma in esecuzione alla fine.

Strumento firmware: in `tools/slpfw.py` i nomi dei file (dall'intestazione del firmware e da `manifest.json`) sono
ridotti al solo nome e confinati alla cartella di destinazione (`under()`); sul firmware di serie 1.41 verifica CRC e
round-trip identico come prima.

## L. 0.8.0: ciò che la camera reale già dice (30-11-2026, controllo incrociato)

Nessuna prova nuova sulla camera. Sono fatti letti dove la camera reale ha già lasciato traccia: i registri letti
dalla SD della camera di riferimento (`diag-20140101-061829.txt`, `install.log` del backup 0.2.11), i file di NX-KS2
salvati nel backup del corpo, il rootfs 1.41 (letto con `debugfs`, senza montarlo) e il kernel NX1 pubblicato da
Samsung (linux-3.5). Valgono per fw 1.41.

| # | Fatto | Da dove | Conseguenza sulla 0.8.0 |
|---|---|---|---|
| L1 | **I codici dei tasti sono quelli giusti per NX1.** `/dev/event1` (tastiera ADC) ha esattamente i codici usati da 7h-keys: 96 OK, 72/80/75/77 frecce, 83 DEL, 93 METERING, **150 EV**, 156 AEL, 172 FN, 183 PB, 184 AF, 185 WB, 186 ISO, 188 AF-ON. `/dev/event0` (GPIO): 149, 151, 193, 215, 125/126 S1/S2. Il 173 (EV di NX500) non c'è | `/proc/bus/input/devices` nel diag | Il bug di keyscan (1.1 dell'assessment) era reale su questo corpo; la tabella di `7h-keys.c` non va cambiata |
| L2 | **Touch = `/dev/event2`, Melfas MMS100s, protocollo MT B** (SLOT, TRACKING_ID, POSITION_X/Y, TOUCH_MAJOR, PRESSURE). A runtime il driver non emette né ABS_X/ABS_Y né BTN_TOUCH, anche se li dichiara. Coordinate **0..720 × 0..480**; nessun ribaltamento (le funzioni di flip non sono mai chiamate) | diag + `mms100s_ts.c`, `board-d5_nx1.c` | y < 25 è il bordo alto di 480 linee |
| L3 | **Con l'HDMI collegato** il driver sposta ogni tocco in uno schermo virtuale 1280×720 sotto y = 480, e l'intervallo riportato dal device diventa 0..1280 × 0..1200 e non torna più indietro | `mms100s_ts.c` (`set_ts_hdmi_info`), `drime5_hdmi.c` | `7h-keys` non usa più l'intervallo riportato per normalizzare (dopo un collegamento HDMI le soglie sarebbero state sbagliate) e riporta quei tocchi nello spazio 720×480: swipe riconosciuto anche in HDMI (test) |
| L4 | **Il touch passa da X.org** (Xorg + enlightenment + `di-camera-app`): `/etc/X11/xorg.conf.d/input.conf` usa il driver `evdevmultitouch` per il touch e `evdev` per le tastiere. La costante di EVIOCGRAB non compare in `evdevmultitouch_drv.so`, `evdev_drv.so` né in `/usr/bin/Xorg` | `ps` nel diag; rootfs 1.41 | Nessun grab esclusivo: un secondo lettore riceve tutti gli eventi, come fa il keyscan di NX-KS2 su questa stessa camera. **Da confermare** con il contatore `touchframes` di `7h-keys-status.txt` |
| L5 | I processi partiti dal trigger SD nascono nel cgroup `di-camera-app.service`. L'installer ne esce prima di lavorare (`cgroup after: 1:name=systemd:/`, visto in campo), `7hack-wake` fa altrettanto, ma `payload/init` no | `install.log` del backup; `install.sh` (cgroup), `7hack-wake.c` | **`7h-keys` esce dal cgroup al suo avvio** (solo runtime): se systemd ferma o riavvia il servizio dell'app, il demone non muore con lei |
| L6 | Il controllo «il monitor è il retro schermo» di 7Hack (`st cap capdtm getusr MONITOROUT` contiene `LCD`) è identico a quello che NX-KS2 usa su questa camera | `nx-ks/auto/a_init.sh`, `nx-ks/EV_OK.sh` (backup del corpo) | Pulsante e popup partono solo a retro schermo attivo, come NX-KS2 |
| L7 | Con `MODE=start` **NX-KS2 resta installato**: il suo `init.sh` (gancio a bluetoothd) avvia il suo keyscan su `/dev/event0` e `/dev/event1` e il suo pulsante [NX-KS]. `payload/init` ferma quel keyscan | `nx-ks/init.sh` | Le combinazioni di tasti rispondono solo 7Hack; il pulsante [NX-KS] resta e apre il menu di NX-KS2 |

Resta da provare sulla camera: ogni punto della tabella K, più il verso dell'asse y del touch (se uno swipe fisico
dall'alto verso il basso appare nel log di debug come valori che crescono), l'assenza di grab (L4), il pulsante e il
menu sullo stack X.org della camera. Per leggerlo senza telnet: menu → Mods → *Input debug log* (acceso: ogni evento
grezzo di tasti e touch va in `/tmp/7h-keys.log`; spento: il log è copiato sulla SD in `7hack-logs/<data>-input/`), oppure
System → *Save logs to SD* (stato del programma, log, device di input, cgroup dei processi 7Hack).

## M. 0.9.0: le voci «stato dell'arte 2026» (30-11-2026)

Domanda: se le funzioni «stato dell'arte 2026» (3D-LUT hardware, istogramma live e pre-capture di libcapture, scopes,
bitrate, HUD EFL nativo `7h-hud`, firmware `nx1.bin` «Forma B») sono nella build. Risposta: nella 0.8.0 nessuna. Nella
0.9.0 una è implementata e una ha lo strumento pronto; le altre quattro non sono realizzabili oggi senza camera.

| Voce | Stato nella 0.9.0 | Perché / cosa manca |
|---|---|---|
| **Bitrate** | **Implementata, non provata sulla camera**: menu → Video → *Higher video bitrate, RAM only* (spento) | La libreria video di serie del fw 1.41 (`libmmutil_movie.so.0.0.0`, dentro `di-camera-app`) limita il bitrate in `mm_util_movie_video_bit_rate()` con cinque costanti: 80 / 60 Mbps (qualità Pro) e 50 / 37 / 25 Mbps (HQ). `bitrate.sh` riscrive quelle cinque istruzioni nella copia in RAM, negli stessi punti e con gli stessi byte che NX-KS2 usa su questa stessa camera e firmware (160 / 180 / 90 / 90 / 90, letti dal suo backup), con `poker` di upstream. Prima di scrivere controlla che nei cinque punti ci siano le istruzioni di serie o già una costante sua: se trova altro non tocca nulla. Nulla è scritto nella memoria della camera: dopo un avvio a freddo tornano i valori Samsung. È un tetto che l'encoder può usare: calore e velocità della scheda sono del fruitore. **Non verificato**: che le cinque costanti corrispondano alle modalità indicate (i nomi sono quelli di NX-KS2), la stabilità a 160–180 Mbps, la scheda |
| **HUD EFL nativo (`7h-hud`)** | **Strumento di compilazione pronto, programma no** | Fino alla 0.8 un programma nostro collegato alle librerie EFL della camera non si poteva fare: i file di avvio di Debian chiedono GLIBC_2.34, la camera ha 2.13. Ora c'è: `make DYNAMIC=1 build/dyn/<nome>` collega un programma nostro alle librerie di serie (glibc 2.13, EFL 1.7.99) con un codice di avvio nostro (`toolchain/crt0-dyn.S`), hard-float come gli strumenti upstream. Prova in emulazione con il caricatore della camera: `src/dyn/efl-probe.c` parte, entra in `libelementary` e si ferma solo perché non c'è un server X (`Cannot connect to X11 display`). **Manca**: le intestazioni EFL 1.7.99 (non sono nel rootfs: dal sorgente o dichiarate a mano), il programma `7h-hud` vero e proprio, ogni prova su camera (le finestre EFL col mirino attivo crashano: serve lo stesso controllo retro schermo di pulsante e popup) |
| **Scopes** (waveform, parata RGB, false color) e **istogramma live** | **Non implementati** | Nessun comando `st` restituisce un istogramma o dei pixel (controllato sull'albero `st` completo). I dati esistono solo dentro il processo della camera: `GET_HISTOGRAM`, `GET_LV_FD_WORK_ADDR` di `libcapture-fw-prod.so` (assessment §5.3) oppure `get_display_screen()` di `libsystem-tools.so`. Serve il reversing delle strutture dati, la lettura da fuori dal processo (`/proc/<pid>/mem`) o un aggancio dentro, un overlay EFL (riga sopra) e la prova su camera della stabilità |
| **3D-LUT hardware (SRAM)** | **Non implementata** | Dell'assessment v1.1 vale tutto il «non verificato»: il motore esiste (`rom.bin`, `libudd5.so`: `d5_ep_3dl_load_lut`, `d5_ep_3dl_save_lut`, `d5_ep_3dlut_op_init`), ma non è stabilito che sia una LUT di colore, né chi la genera, né il formato. Senza camera manca anche la prova minima: leggere la LUT corrente con quelle API |
| **Pre-capture** (anello di frame prima dello scatto) | **Non implementata** | Ricerca (Wave 5): serve un anello di frame nel processo di cattura prima dello scatto, dentro `di-camera-app`/libcapture. Oggi non c'è nessun punto d'appoggio verificato |
| **Firmware `nx1.bin` (Forma B)** | **Non costruito, di proposito** | Il piano del team la mette dopo le prove su un corpo donatore (`docs/05`, `docs/07`); `docs/08` §0 mostra che un rootfs modificato senza snapshot rigenerato lascia la camera incerta; la camera di riferimento non va riflashata (decisione del proprietario). `tools/slpfw.py` sa già ricreare il file (round-trip identico sul 1.41), ma nessun file modificato è mai stato flashato: costruirne uno ora vorrebbe dire consegnare un firmware mai provato |

Per andare avanti, a rischio crescente: (1) la 0.9.0 sulla camera: pulsante, menu, gesti, poi il mod bitrate; (2) le
intestazioni EFL 1.7.99 e un `7h-hud` minimo (pillola che si nasconde, menu), provato col mirino attivo; (3) la lettura
dei dati del live view e dell'istogramma da fuori dal processo; (4) LUT e pre-capture; (5) la Forma B solo su un corpo
donatore.
