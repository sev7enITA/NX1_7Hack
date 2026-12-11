# Aggiornamento OTA da 7Hack 1.5.3 a 1.5.4 GM

Il pacchetto è destinato a Samsung NX1 con firmware Samsung 1.41 e 7Hack 1.5.3 già configurato per l’OTA. Il manifesto usa il progressivo 15, è firmato RSA-3072 con la chiave attendibile dalla 1.5.3 e scade l’11 dicembre 2027. Per una nuova installazione usa il pacchetto SD e la relativa guida.

1. Leggi `AVVERTENZE.txt`. Estrai il pacchetto OTA sul Mac e apri un Terminale nella cartella estratta. Collega il Mac e la fotocamera alla stessa rete privata e avvia **7Hack → System → Remote → Start SSH**. Usa la chiave SSH e il file degli host verificati già configurati per la tua NX1.
2. Nel primo Terminale avvia il catalogo locale.

   ```sh
   python3 nx1-ota.py serve --feed catalogo --port 48781
   ```

3. Nel secondo Terminale, aperto nella stessa cartella, sostituisci IP e percorso del file degli host con quelli della tua installazione. Se usi una chiave SSH diversa da quella predefinita del client, aggiungi `--identity` al comando nella funzione. Verifica che lo stato riporti la 1.5.3 prima di trasferire il pacchetto.

   ```sh
   IP_NX1=192.168.X.Y
   NX1_HOSTS="$HOME/.ssh/known_hosts"
   ota() {
     python3 nx1-ota.py "$@" --host "$IP_NX1" --known-hosts "$NX1_HOSTS"
   }
   ota status
   ota stage --feed http://127.0.0.1:48781 --trust-key trusted.pem
   ota status
   ```

4. Con la fotocamera inattiva e lo stato `pending`, esegui `ota reboot`. Quando torna disponibile, riattiva Wi-Fi e SSH se necessario e verifica `version=1.5.4` e `stage=trial` con `ota status`. Controlla menu, scatto e salvataggio sulla SD. Conferma da **System → OTA Update → Confirm Trial OTA** oppure con `ota confirm` e verifica `stage=confirmed`.
5. Se la prova richiede il ripristino, usa **System → OTA Update → Schedule OTA Rollback** oppure `ota rollback`, quindi riavvia. Un ulteriore avvio a freddo senza conferma ripristina la versione precedente. Il progressivo 15 resta registrato dopo il rollback e la fotocamera rifiuta il riutilizzo dello stesso aggiornamento.

Il verificatore ARM della 1.5.3 ha accettato questo pacchetto in emulazione. Sono passati attivazione, conferma, ripristino della 1.5.3 e rifiuto del riutilizzo del progressivo. Su una Samsung NX1 con firmware 1.41 abbiamo eseguito l’OTA firmato dalla 1.5.3 alla 1.5.4 GM in prova. Abbiamo verificato il menu 7Hack, lo scatto con il pulsante fisico, la riproduzione e la lettura completa del JPEG da SD. La fotocamera ha poi riportato lo stato `confirmed`.

Per generare il report locale dopo gli scatti, segui `RIVEDI-SESSIONE.txt`.
