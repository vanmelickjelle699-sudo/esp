# Startscherm-firmware voor de ESP32-2432S028 ("CYD", 2,8 inch touchscreen)

Dit is de omgezette versie van je HTML-startscherm. Het draait zelf op het bord, zonder browser:
slaapstand met ASCII-oog, startscherm met iconen en klok, bestuurscentrum (omhoog vegen),
schermtoetsenbord, draaien (liggend/staand) en negen apps: Klok + timer, Agenda, Weer,
Rekenmachine, Notities, Taken, Meten (stopwatch, teller, licht), Assistent (Claude) en Instellingen.

## Wat je nodig hebt
- De ESP32-2432S028 en een USB-kabel (een kabel die ook data doet, niet alleen laden)
- Een computer met VS Code en de extensie PlatformIO IDE (gratis)

## Installeren vanuit je browser op de Mac (geen programma's nodig)
Het BIN-bestand wordt automatisch voor je gebouwd door GitHub (gratis) en daarna geflasht met ESP Web Tools.

1. Maak een gratis account op https://github.com en klik op **New repository** (naam bijvoorbeeld `cyd-startscherm`, kies Private of Public).
2. Pak deze map uit. Open `include/secrets.h` en vul je wifi in (mag ook later op het scherm).
   Let op: bij een publieke repository kan iedereen die gegevens lezen. Kies dan **Private**, en laat de API-sleutel leeg.
3. Klik in de nieuwe repository op **uploading an existing file** en sleep de **inhoud** van de map `esp32-cyd-firmware` erin
   (inclusief de verborgen map `.github`; sleep in Finder met Cmd+Shift+. om verborgen mappen te zien). Klik **Commit changes**.
4. Ga naar **Settings > Pages** en zet **Source** op **GitHub Actions**.
5. Ga naar het tabblad **Actions**. Het bouwen duurt ongeveer 5 tot 10 minuten. Wacht op een groen vinkje.
   Staat er een rood kruis, open de melding en stuur me de laatste regels tekst.
6. Open daarna de pagina `https://JOUWNAAM.github.io/cyd-startscherm/` in **Chrome of Edge**, sluit het bord aan en klik op **Install**.
   Kies de seriële poort van het bord (meestal `usbserial` of `wchusbserial`).
7. Wordt het scherm wit/zwart of zijn de kleuren raar? Installeer dan Variant B.

Alternatief als je zelf wilt bouwen: installeer VS Code met de extensie PlatformIO IDE, open de map en klik op **Upload**.

## Bediening
- Tik op een icoon om een app te openen, de pijl linksboven gaat terug.
- **Omhoog vegen** vanaf de onderrand opent het bestuurscentrum: vliegtuigmodus, wifi, staand/liggend, nachtmodus, helderheid, slapen.
- Tik in een tekstveld voor het schermtoetsenbord.
- Na de ingestelde tijd gaat het scherm vanzelf naar de slaapstand.
- De timer en agenda-herinneringen laten ook een melding en piep horen als het scherm slaapt.

## Als er iets niet klopt
| Probleem | Oplossing |
| --- | --- |
| Upload lukt niet / poort niet gevonden | Installeer de CH340-driver, probeer een andere USB-kabel, houd tijdens het uploaden de BOOT-knop ingedrukt |
| Scherm blijft wit of zwart | Installeer Variant B (ST7789). Helpt dat niet, stuur me foto's van voor- en achterkant |
| Kleuren zijn omgekeerd | Verander in `platformio.ini` bij Variant B `-DTFT_INVERSION_OFF=1` in `-DTFT_INVERSION_ON=1` (of andersom) |
| Aanraking zit verkeerd of gespiegeld | Pas bovenin `src/main.cpp` de vier `TOUCH_`-waarden aan, of wissel `TOUCH_X_MIN` en `TOUCH_X_MAX` om (idem voor Y) |
| Geen tijd, weer of Assistent | Controleer de wifi bij Instellingen. Tijd en weer komen via internet |
| Weinig opslag voor notities | Notities, taken en agenda krijgen elk circa 4000 tekens opslagruimte |

## Beperkingen
- Het bord heeft geen GPS, microfoon of Bluetooth-internet die hier gebruikt worden. Daarom ontbreken Kaart, Nieuws, GPS en de geluidsmeter. In Meten zit daarvoor de lichtsensor van het bord.
- Het scherm kan alleen gewone letters tonen (geen accenten) en geen graden-teken. Antwoorden van de Assistent worden daarom omgezet naar gewone letters.
- De slaapstand toont een eenvoudig ASCII-oog, geen Saturnus-animatie.
- Agenda toont maandnamen in het Engels in de kalenderkop.
