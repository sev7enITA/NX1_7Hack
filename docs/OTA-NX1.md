# Aggiornamenti OTA 7Hack per Samsung NX1 1.41

La prima installazione usa la SD bootstrap 7Hack con il file pubblico `7hack/payload/ota/trusted.pem`. Lascia quella SD nella NX1. Le release successive arrivano via rete e vengono installate in `/opt/usr/7hack` su p14 durante un avvio a freddo. Il firmware Samsung 1.41, il suo updater e le sue partizioni di sistema restano fuori dal pacchetto OTA.

## Pubblicazione

Conserva la chiave RSA 3072 di firma fuori dalla SD e separata dalla chiave SSH dell'operatore. Il catalogo contiene solo file pubblici. Genera un numero crescente per ogni release e fissa una scadenza per il manifesto.

```sh
python3 tools/nx1-ota.py publish \
  --package build/NX1-7Hack-1.5.2-beta.8-sdcard.zip \
  --feed dist-ota --sequence 8 --expires YYYY-MM-DD --sign-key /percorso/chiave-firma.pem
```

Per distribuire il catalogo copia `releases/` sul server HTTPS e pubblica `latest.json` per ultimo. Mantieni intatti i percorsi e i file delle release già pubblicate. Per collaudare un catalogo sul Mac usa `python3 tools/nx1-ota.py serve --feed dist-ota`. Il server locale ascolta solo in loopback.

## Aggiornamento dalla rete

1. Collega la NX1 alla rete privata e avvia SSH dall'attuale bootstrap. Verifica l'impronta host dalla SD al primo collegamento. Il client OTA usa le chiavi host già registrate.
2. Dal Mac, sostituisci IP e catalogo del seguente esempio. La chiave indicata da `--trust-key` è la copia pubblica della stessa chiave già installata sulla SD.

   ```sh
   python3 tools/nx1-ota.py stage --host IP_NX1 --feed https://esempio.it/nx1/ota \
     --trust-key /percorso/trusted.pem
   ```

3. `status --host IP_NX1` mostra la release in attesa. Quando la fotocamera è inattiva, usa `reboot --host IP_NX1` oppure esegui un avvio a freddo sulla NX1. La richiesta di riavvio è esplicita.
4. Ricollegati e controlla la versione, l'accesso remoto, il menu e uno scatto. Quando la prova riesce usa `confirm --host IP_NX1`. Senza conferma, il successivo avvio a freddo carica il precedente payload. Un errore del watcher fa ripristinare il payload precedente. `rollback --host IP_NX1` prenota il ritorno esplicito, seguito da `reboot`.
5. **Web Studio → Sistema → Stato aggiornamenti** mostra lo stato. Il browser non pubblica, installa o conferma release.

Il client verifica scadenza, firma e integrità del manifesto e del payload. La NX1 verifica di nuovo firma, modello, firmware, numero progressivo, dimensione, checksum e struttura dell'archivio. La protezione dalla ripetizione usa un progressivo persistente, poiché l'orologio fisico può tornare al 2014 dopo un riavvio a freddo. Il primo catalogo è di collaudo privato. HTTPS è richiesto per un catalogo in rete, mentre HTTP in loopback è disponibile per collaudo.

La beta richiede una NX1 raggiungibile via SSH e la scheda bootstrap con la chiave corretta. Se la porta 2222 rifiuta ancora la connessione, acquisisci `System → Remote → Save Remote Diagnostics` dalla NX1. Il trasporto SSH e un aggiornamento simulato non sostituiscono il collaudo di riavvio, ripristino e scatto su un corpo fisico.
