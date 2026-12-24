# Displaytest für ESP32-4848S040

Nur für die bereits installierte erste Version aus Pocket-Tank-4848S040.zip
mit aktivem Slot ota_0. Das Update schreibt nur die App und lässt Modell
und Spielstand im Flash stehen. Kein Erase Flash ausführen. Für diesen Test
nur über USB versorgen. COM5 durch den eigenen Anschluss ersetzen.

Im entpackten Ordner mit esptool 4.x ausführen

    python -m esptool --chip esp32s3 --port COM5 write_flash 0x10000 display-test.bin

Der Test verwendet 10 MHz Pixeltakt und zwei interne DMA-Puffer mit je zehn
Bildzeilen. Nach dem Neustart Startbild und Aquarium mindestens eine Minute
beobachten. Auf versetzte Zeilen, Helligkeitsschwankungen und Neustarts achten.

Zurück zur ersten Version

    python -m esptool --chip esp32s3 --port COM5 write_flash 0x10000 zurueck.bin

Beide Dateien sind reine App-Images. Adresse 0x0 ist dafür falsch.
