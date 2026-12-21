# Esiti 7Hack 1.6.0-beta.1

Base di lavoro `223e721`, successiva al tag `v1.5.4`, in un checkout locale dedicato. Il pacchetto di test contiene i binari ARM e gli script 7Hack. Il firmware Samsung 1.41 fornisce le librerie della NX1 usate per la build e per l'emulazione e resta una dipendenza del corpo. La guida di prova contiene installazione, ripristino e criteri per il collaudo sul corpo. [Release 1.5.4 GM](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.5.4)

| Prova | Risultato osservato |
|---|---|
| Ritaglio panoramico ARM | 48 combinazioni di rapporto, proporzioni sorgente e orientamento EXIF. Geometria centrata, dimensioni e orientamento EXIF coerenti, JPEG decodificabili e apertura in playback 7Hack emulato. |
| Pubblicazione della copia sulla SD di prova | Due export producono nomi distinti. Un errore di scrittura simulato e un annullamento lasciano soltanto le copie complete. JPEG e SRW sorgente identici byte per byte. |
| Scatto remoto in fixture | Coppia attesa anche con SRW in ritardo. Richiesta ripetuta con lo stesso identificativo senza un secondo S2. RAW mancante, JPEG troncato e SD piena diagnosticati. |
| Diagnostica SD in fixture | Misura di scrittura del firmware simulata e raffica di due JPEG dopo eventi S2. Throughput e tempo dal rilascio del pulsante a file stabili compaiono come misure distinte. |
| Web Studio | Chrome desktop e viewport da 390 px con camera simulata. Guida XPan verticale, sessione di scatto ripresa dopo disconnessione, galleria con JPEG+SRW singoli e JPEG aperto in anteprima. |
| OTA ARM | Il pacchetto della build, firmato con una chiave temporanea di test, è stato accettato dal verificatore ARM. Provati stato trial, conferma, copia dello stato, rollback esplicito, rollback automatico e rifiuto del riuso del progressivo. Il catalogo è rimasto locale. |
| Report | L'HTML della sessione sintetica mostra sorgente, copie panoramiche, scatto remoto, coppia incompleta, annullamento, errore di scrittura e diagnostica SD. |
| Suite storica | La prova legacy di installazione si arresta su una directory `sdcard/7hack/bin` assente nella fixture da checkout pulito. Lo stesso errore è riprodotto sul tag GM. |

Restano da svolgere sulla NX1 1.41 le prove di inquadratura e playback, persistenza, scatto fisico e remoto, due schede SD e OTA con la configurazione reale. La demo video prevista dalla RFC richiede una ripresa continua del corpo. L'appendice contiene immagini sintetiche, derivati, screenshot e risultati di laboratorio. [Guida e matrice hardware](BETA-1.6.0-IT.md) · [Ricerca su rumore, colore e AF](RICERCA-1.6.0-IT.md)
