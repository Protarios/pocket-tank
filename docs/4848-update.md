# Displaytest 3 für ESP32-4848S040

Nur für den bereits installierten Displaytest 2 auf dem ESP32-4848S040
mit aktivem Slot ota_0. Das Update schreibt nur die App und lässt Modell
und Spielstand im Flash stehen. Kein Erase Flash ausführen. Für diesen Test
nur über USB versorgen. COM5 durch den eigenen Anschluss ersetzen.

Im entpackten Ordner mit esptool 4.x ausführen

    python -m esptool --chip esp32s3 --port COM5 write_flash 0x10000 display-test3.bin

Der Test verwendet 10 MHz Pixeltakt und zwei interne DMA-Puffer mit je 16
Bildzeilen. Nach dem Neustart Startbild und Aquarium mindestens drei Minuten
beobachten. Auf versetzte Zeilen, Helligkeitsschwankungen und Neustarts achten.

Zurück zum vorherigen Displaytest mit 10 Zeilen pro Puffer

    python -m esptool --chip esp32s3 --port COM5 write_flash 0x10000 zurueck-test2.bin

Beide Dateien sind reine App-Images. Adresse 0x0 ist dafür falsch.
