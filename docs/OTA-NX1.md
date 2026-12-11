# Aggiornamenti OTA 7Hack per Samsung NX1 1.41

Prima di aggiornare, leggi le [avvertenze d’uso](../sdcard/AVVERTENZE.txt) e fai un backup dei dati.

La prima installazione usa la SD bootstrap 7Hack con il file pubblico `7hack/payload/ota/trusted.pem`. Lascia quella SD nella NX1. Le release successive arrivano via rete e vengono installate in `/opt/usr/7hack` su p14 durante un avvio a freddo. Il firmware Samsung 1.41, il suo updater e le sue partizioni di sistema restano fuori dal pacchetto OTA.

## Pubblicazione

Conserva la chiave RSA 3072 di firma fuori dalla SD e separata dalla chiave SSH dell'operatore. Il catalogo contiene solo file pubblici. Genera un numero crescente per ogni release e fissa una scadenza per il manifesto.

```sh
python3 tools/nx1-ota.py publish \
  --package build/NX1-7Hack-1.5.3-sdcard.zip \
  --feed dist-ota --sequence 13 --expires YYYY-MM-DD --sign-key /percorso/chiave-firma.pem
```

Per distribuire il catalogo copia `releases/` sul server HTTPS e pubblica `latest.json` per ultimo. Mantieni intatti i percorsi e i file delle release già pubblicate. Per collaudare un catalogo sul Mac usa `python3 tools/nx1-ota.py serve --feed dist-ota`. Il server locale ascolta solo in loopback.

### Canale stabile su Hostinger

La destinazione del catalogo stabile è `https://fabriziodegni.com/NX1/ota/stable/`. Sul sito già ospitato su Hostinger il percorso corrisponde a `public_html/NX1/ota/stable/`. Il client sul Mac scarica i file via HTTPS e li inoltra alla NX1 via SSH sulla rete locale.

1. Prepara la SD bootstrap di produzione con la chiave pubblica di firma. Firma la release sul Mac con la relativa chiave privata, conservata separatamente dalle chiavi di collaudo e da SSH.
2. Completa il collaudo del pacchetto sul gruppo pilota. Registra versione, progressivo e commit del pacchetto approvato. Prima del lancio, verifica il riavvio dal client, il menu e lo scatto sulla NX1.
3. Carica `releases/<progressivo>/manifest`, `signature` e `payload.tar`. Dalla rete pubblica verifica che i tre URL rispondano in HTTPS, con l’origine attesa e senza ritorni a una pagina HTML. Verifica firma e digest dei file scaricati.
4. Pubblica `latest.json` per ultimo e verifica che punti a quella release. L’indice deve essere rivalidato dalla cache. Conserva gli artefatti delle release già pubblicate. Per sospendere le nuove installazioni, ritira l’indice e pulisci la relativa cache. Il ritiro dell’indice non annulla un aggiornamento già ricevuto dalla fotocamera.

## Aggiornamento dalla rete

1. Collega la NX1 alla rete privata e avvia SSH dall'attuale bootstrap. Verifica l'impronta host dalla SD al primo collegamento. Il client OTA usa le chiavi host già registrate.
2. Dal Mac, sostituisci IP e catalogo del seguente esempio. La chiave indicata da `--trust-key` è la copia pubblica della stessa chiave già installata sulla SD.

   ```sh
   python3 tools/nx1-ota.py stage --host IP_NX1 --feed https://esempio.it/nx1/ota \
     --trust-key /percorso/trusted.pem
   ```

3. `status --host IP_NX1` mostra la release in attesa. Quando la fotocamera è inattiva, usa `reboot --host IP_NX1` oppure esegui un avvio a freddo sulla NX1. Dalla beta.11 il comando usa il riavvio nativo del sistema. Dopo il riavvio riattiva il Wi-Fi e SSH se necessario e verifica lo stato prima di ripetere l'operazione.
4. Ricollegati e controlla la versione, l'accesso remoto, il menu e uno scatto. Quando la prova riesce usa `confirm --host IP_NX1` dal Mac **oppure direttamente sulla fotocamera da `System → OTA Update → Confirm Trial OTA`**. Senza conferma, il successivo avvio a freddo carica il precedente payload. Un errore del watcher fa ripristinare il payload precedente. `rollback --host IP_NX1` (o `System → OTA Update → Schedule OTA Rollback` nel menu 7Hack) prenota il ritorno esplicito al successivo avvio a freddo o `reboot`.
5. **System → OTA Update → OTA Update Status** sulla fotocamera e **Web Studio → Sistema → Stato aggiornamenti** mostrano lo stato attivo. Il browser non pubblica, installa o conferma release.

Il client verifica scadenza, firma e integrità del manifesto e del payload. La NX1 verifica di nuovo firma, modello, firmware, numero progressivo, dimensione, checksum e struttura dell'archivio. La protezione dalla ripetizione usa un progressivo persistente, poiché l'orologio fisico può tornare al 2014 dopo un riavvio a freddo. Il primo catalogo è di collaudo privato. HTTPS è richiesto per un catalogo in rete, mentre HTTP in loopback è disponibile per collaudo.

Per collaudare il riavvio aggiornato copia prima la beta.11 sulla SD. La beta.12 è il pacchetto firmato da inviare dal Mac. Se l'avvio si interrompe prima che il candidato prenda il posto della versione corrente, il bootstrap può riprendere l'installazione dal pacchetto già in attesa. Se il candidato era già stato attivato e resta in prova, il successivo avvio a freddo ripristina la versione precedente e conserva il numero progressivo usato. Il comando `rollback` mette in coda il ripristino per l'avvio a freddo e il pacchetto eventualmente in attesa viene scartato in quel passaggio.

Il client controlla periodicamente la risposta del canale SSH. I comandi di gestione hanno un limite di 30 secondi e il trasferimento SSH ha un limite di 180 secondi. Dopo una disconnessione o un timeout, ricollega la NX1 e usa `status` prima di ripetere il comando. Se la porta 2222 rifiuta la connessione, acquisisci `System → Remote → Save Remote Diagnostics`. Il collaudo fisico riguarda anche il riavvio, il menu, lo scatto e il ripristino.
