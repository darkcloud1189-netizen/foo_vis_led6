# foo_vis_led6 - Spettro LED multicanale per foobar2000

Analizzatore di spettro e V-meter a LED fino a 6 canali (FL, FR, FC, LFE, SL/BL, SR/BR).

## Funzioni
- Spettro da 10 Hz a 30 kHz con 36, 72, 144 o 288 barre
- Canali a scelta, più un canale TOT che li riunisce tutti
- Vista in righe, a griglia o sovrapposta
- V-meter di picco: 6 canali, solo generale (TOT) o entrambi
- Scala da -50 a +6 dB e diciture delle frequenze
- Colori personalizzabili fino a 3 sfumature
- Balistica, finestra Hann o Blackman-Harris, ponderazione K
- Le frequenze oltre il limite del brano sono segnate come non disponibili

## Requisiti
- Windows
- foobar2000 2.0 o successivo (32 o 64 bit)
- Columns UI supportato (non ancora provato)

## Installazione
1. In **Actions** apri l'ultima compilazione riuscita e scarica `foo_vis_led6`.
2. Rinomina il file in `foo_vis_led6.fb2k-component`, senza estrarlo.
3. Aprilo con foobar2000 e riavvia.
4. Attiva la modifica del layout e aggiungi **Spettro LED 6 canali**.

Tutte le opzioni si trovano nel menu del tasto destro sul pannello.
