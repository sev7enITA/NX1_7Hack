# Ricerca per 7Hack 1.6.0

## Riduzione rumore video

Il manuale NX1 documenta High ISO NR e Long Term NR nella sezione foto. L'annuncio Samsung sulle funzioni video descrive ISO, gamma, livelli di luminanza e commutazione AF/MF. L'elenco storico dei comandi `st` menziona NR nel percorso di acquisizione e una voce sotto il display. Queste fonti non dimostrano che un livello NR configurabile raggiunga il file video registrato su NX1 1.41. [Manuale Samsung NX1](https://electric.garden/samsung-a3l/digital-camera-nx1) · [Samsung Newsroom](https://news.samsung.com/global/samsung-camera-nx1-firmware-update)

Sul corpo identifica prima un controllo leggibile e ripristinabile. Registra clip alternate A/B in 4K e FHD con ISO, esposizione, bitrate, bilanciamento del bianco, gamma, stabilizzazione, lente e illuminazione fissi. Inquadra insieme zona uniforme, trama fine e soggetto in moto. Confronta deviazione temporale nella zona uniforme, risposta ai bordi e durata delle scie. Verifica audio, durata e decodifica di ogni clip e ripeti A dopo il ripristino. Serve un effetto ripetibile nei file registrati prima di proporre un comando nel menu.

## Riduzione rumore foto

`tools/denoise-study.py` è un prototipo offline con NumPy e Pillow. Allinea le traslazioni al primo JPEG, rifiuta i frame poco correlati o poco nitidi e limita la fusione nei punti che divergono dal riferimento. Produce un nuovo JPEG e scrive tempo, memoria, spostamenti, soglia e frame effettivamente usati. La baseline è il comando già incluso `7h-stack superres 1.0`.

Su due raffiche sintetiche da sei JPEG di 960 × 640, il prototipo ha scartato il fotogramma mosso in entrambe le scene. Gli errori sotto sono RMSE in livelli RGB a 8 bit rispetto alla stessa scena senza rumore. I crop al 100%, gli input e i log accompagnano l'appendice della build.

| Regione | 28 MP Clean 1× | Prototipo |
|---|---:|---:|
| Superficie uniforme, scena statica | 8,16 | 5,98 |
| Trama fine, scena statica | 13,37 | 6,18 |
| Superficie uniforme, scena mista | 8,24 | 6,00 |
| Trama fine, scena mista | 13,40 | 6,07 |
| Soggetto in moto, scena mista | 12,00 | 10,43 |

Il prototipo ha impiegato circa 0,7 s e 110 MiB di memoria di picco sul campione. La baseline ARM in QEMU ha impiegato 2,45–2,60 s e 34 MiB di memoria di picco del processo. Esecuzione nativa del prototipo ed emulazione della baseline sono condizioni diverse. Il test sintetico lascia aperti prestazioni su 28 MP, dettaglio reale, allineamento subpixel, ghosting e comportamento ad alti ISO sulla NX1.

Per il confronto reale acquisisci raffiche ad alti ISO su una mira statica e su una scena mista con un soggetto in moto mantenendo invariati ISO, esposizione, messa a fuoco e sviluppo JPEG. Esporta crop al 100% di zone uniformi, trame e soggetto, registrando dettaglio, ghosting, tempi e memoria. [NXConnect per NX500](https://github.com/Katsiy/NXConnectForNX500/releases/tag/v1.1.0)

## Colore e autofocus

- Colore. Misura il tempo tra selezione LUT e anteprima disponibile sullo stesso JPEG. Sviluppa la copia, porta anteprima e JPEG sulla stessa risoluzione e confronta. Registra anche eventuali differenze tra simulazione live e sviluppo del JPEG.
- Volto e occhi. Confronta l'AF Samsung, la regione alta a contrasto di 7Hack e l'eventuale prototipo di riconoscimento su volti e distanze variabili. Registra tempo di aggancio, bersaglio corretto, falsi agganci e tempo di riacquisizione dopo un'occultazione. Le funzioni riportate su NX500 richiedono un esperimento separato sulla NX1. [Metol](https://github.com/WApaperplane/NX500-metol/releases/tag/v1.15.12) · [Reframe](https://github.com/quadrawood/nx500-reframe)

## Altri corpi e componenti esterni

NX500 1.12, clean HDMI su NX300 e NX mini richiedono corpi e collaudatori dedicati. Prima di importare codice o binari, verifica revisione, licenza, attribuzione, ABI e modello. Per il confronto delle schede SD conserva anche il metodo e le condizioni del benchmark di ciascuna fonte. [NX1-OpenFW](https://github.com/XiaKK0430/nx1-openfw/releases/tag/v1.43-r128)
