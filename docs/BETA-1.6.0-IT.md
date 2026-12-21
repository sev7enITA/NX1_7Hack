# 7Hack 1.6.0-beta.1 per Samsung NX1

La Beta 1 pubblica è distribuita come pacchetto SD per **Samsung NX1 con firmware Samsung 1.41**. La 1.5.4 GM resta la versione stabile. Sulla 1.5.4 sono già documentati OTA dalla 1.5.3, menu, scatto fisico, playback e lettura del JPEG dalla SD. [Download Beta 1](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.6.0-beta.1) · [Release GM e collaudo](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.5.4)

## Preparare la prova e ripristinare

1. Copia foto e configurazione del progetto su Mac. Prepara una scheda SD di test già leggibile dalla NX1 e una batteria carica. Conserva la scheda della GM. Leggi le [avvertenze del progetto](../sdcard/AVVERTENZE.txt).
2. Sulla scheda di prova estrai l'archivio SD nella radice e segui la procedura [Quick start](../README.md#quick-start-default-package-modestart). A fotocamera riavviata apri **System → Camera Status** e annota la versione 7Hack.
3. Per sospendere l'avvio di 7Hack, spegni il corpo e usa il [kill switch della SD](../sdcard/RESTORE.txt). Per ripristinare le preferenze Samsung usa la procedura con `7hack-restore` descritta nella stessa guida. Per tornare alla GM usa la scheda GM conservata e verifica versione, menu e playback.
4. Per Web Studio avvia SSH e Web Studio da **System → Remote**, quindi apri il tunnel [descritto nella guida SSH](../sdcard/SSH-NX1.txt). Il browser raggiunge la fotocamera tramite il tunnel. Se interrompi la connessione durante uno scatto, ripristinala e attendi l'esito prima di ripetere il comando.

## Guide, export e scatti

- Sul corpo usa **Shooting → Panorama** per scegliere rapporto e orientamento della fotocamera. In Web Studio scegli la guida e, in verticale, il verso di rotazione dell'anteprima. Usa la stessa proporzione nella live view e nello scatto Samsung per verificare la coincidenza del framing. La rotazione di esportazione deriva dall'EXIF dello scatto.
- Scatta in JPEG o JPEG+RAW. **Export Latest XPan** e **Export Latest 21:9** prendono l'ultimo JPEG originale identificato in DCIM e salvano una copia `PAN_####.JPG` in `DCIM/1017HACK`. Puoi aprirla da **Browse 7Hack Photos**. L'export ricodifica solo la copia e scrive i campi EXIF di orientamento e dimensioni. Il JPEG e l'SRW originali sono letti senza modifica.
- Per uno scatto remoto imposta sulla NX1 lo scatto singolo. In Web Studio indica il formato impostato sul corpo e premi **SCATTA**. La verifica attende un file nuovo con dimensione stabile. Per la coppia attende JPEG e SRW con lo stesso nome base nella stessa cartella. Evita altri scatti durante questa misura. In galleria i file ricevuti prendono il contrassegno JPEG+RAW quando sono presenti entrambi.
- Per misurare lo scatto fisico usa **System → SD Test → Verify Physical JPEG, RAW o Pair** e premi una volta il pulsante dopo che l'operazione risulta in attesa. HDR, stack e raffiche hanno prove dedicate. La misura di stabilità include l'intervallo di osservazione del software.
- Copia la SD sul Mac e genera il [report di sessione](../sdcard/RIVEDI-SESSIONE.txt). `capture.tsv` documenta origine, formato richiesto, errore e file verificati. `panorama.tsv` collega JPEG sorgente e copia. `sd-benchmark.tsv` conserva la diagnostica. Per SRW il report verifica la presenza e l'intestazione TIFF.

## Collaudo richiesto sul corpo

| Prova | Evidenza da raccogliere | Stato |
|---|---|---|
| Guide e export | Riprendi LCD e Web Studio con griglia in 3:2, 16:9 e verticale. Esporta entrambi i rapporti, confronta i bordi con la griglia, apri la copia in playback e verifica EXIF e integrità degli originali. | In attesa della NX1 |
| Scatto fisico e Web Studio | Registra JPEG, SRW, coppia in ritardo, timeout, SD quasi piena e piena, annullamento e ripresa della connessione. Raccogli report, file e percorso SD. | In attesa della NX1 |
| Galleria | Esegui uno scatto e una raffica in JPEG+RAW. Controlla ogni elemento, la relazione tra le coppie e la lista dopo la riconnessione. | In attesa della NX1 |
| Persistenza | Verifica menu, guida selezionata, SSH e Web Studio dopo avvio a freddo, standby, riaccensione, rimozione batteria a macchina spenta con SD inserita e avvio senza SD. Annota per ciascun passaggio la versione e le impostazioni effettivamente presenti. | In attesa della NX1 |
| OTA | Sulla NX1 1.41 con 1.5.4 GM verifica prima `trial` e `confirmed`, poi il rollback con il percorso previsto dal [sistema OTA](OTA-NX1.md). Verifica menu, scatto fisico, JPEG completo, playback e lettura SD prima e dopo. | In attesa del pacchetto di prova firmato e della NX1 |
| Due schede supportate | Ripeti cinque volte le prove descritte sotto, con le stesse impostazioni, e registra ogni errore. | In attesa delle schede |

### Due misure distinte per la SD

In **System → SD Test**, **SD Write Benchmark** esegue il test di scrittura del firmware. Registra il risultato in Mbps, la durata del comando, il filesystem e lo spazio libero. Per la raffica seleziona il formato corretto con una raffica di otto fotogrammi, rilascia S2 e attendi il controllo dei file. Il tempo registrato parte dal rilascio del pulsante e termina dopo la stabilizzazione dei file. Confronta anche il tempo da S2 a file stabile per gli scatti singoli. Tieni costanti otturatore, ISO, dimensione e qualità JPEG, modalità drive e scena. Nel report di prova aggiungi marca, modello, capacità, classe della scheda e versione.

## Appendice e demo

Le griglie sintetiche e i loro derivati sono disponibili nell'appendice della release. Sono verificabili su Mac e con il decoder ARM di 7Hack. Per la demo sul corpo prepara una ripresa continua di circa 30 secondi con griglia, inquadratura della NX1, pressione del pulsante, riproduzione del JPEG panoramico e apertura di `DCIM/1017HACK` sul Mac. Allega l'originale della fotocamera, il derivato, l'eventuale SRW, il report e la versione della build.

Per una segnalazione riporta versione 7Hack e firmware Samsung, modello del corpo, lente, scheda SD, formato, passi, risultato atteso, risultato osservato e i file pertinenti.
