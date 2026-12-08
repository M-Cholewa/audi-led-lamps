# Audi LED Lamps — sterowanie taśmą WS2814 (ESP32-C6) + aplikacja Android

Projekt rozbudowuje istniejące sterowanie taśmy **WS2814 RGBW (12 V, 30 px)** na
**Seeed XIAO ESP32-C6** o:

- **OTA przez WiFi** — wgrywanie firmware z telefonu (bez kabla),
- **bezpieczny rollback** — jeśli nowy firmware nie wstanie, bootloader wraca do poprzedniego,
- **ustawienia w NVS** — kolor, jasność, prędkość animacji, styl, timeout (zamiast EEPROM),
- **odczyt wersji/daty** firmware z telefonu,
- obsługę **dwóch sterowników** (LEWE / PRAWE) z jednej aplikacji — osobno lub „oba po kolei”.

## Struktura

```
audi_led_lamps/        firmware ESP-IDF 5.5 (target esp32c6)
  main/
    main.c             start: NVS, LED, WiFi AP, HTTP
    led_strip.c/.h     RMT + efekty (sterowane ustawieniami)
    settings.c/.h      ustawienia w NVS (blob + domyślne + mutex)
    wifi_ap.c/.h       SoftAP (SSID AUDI-LED-XXXXXX, IP 192.168.4.1)
    ota.c/.h           esp_ota_* + rollback
    http_server.c/.h   /api/info, /api/settings, /api/ota
android/               aplikacja (Kotlin + Jetpack Compose + OkHttp)
```

## Jak to działa (transport)

Każdy ESP32 uruchamia własny **SoftAP** o nazwie `AUDI-LED-XXXXXX` (6 znaków z MAC),
hasło domyślne **`audi-led123`**, adres **192.168.4.1**. Telefon łączy się bezpośrednio
z danym sterownikiem (Android 10+ robi to automatycznie przez `WifiNetworkSpecifier`)
i rozmawia z nim przez **HTTP/JSON**.

Dwa sterowniki mają **ten sam firmware** — rola (LEWE/PRAWE) to ustawienie w NVS,
które przypisujesz w aplikacji. „Wgraj oba" = apka łączy się z LEWE, wgrywa firmware,
czeka na restart, potem robi to samo z PRAWE.

## Endpointy HTTP (na ESP32)

| Metoda | Ścieżka          | Opis |
|--------|------------------|------|
| GET    | `/api/info`      | wersja/dat‎a firmware, MAC, SSID, partycja, ustawienia |
| GET    | `/api/settings`  | bieżące ustawienia (JSON) |
| PUT    | `/api/settings`  | zapisz ustawienia (JSON), działa od razu |
| POST   | `/api/ota`       | wgraj firmware (binarka w body), potem automatyczny restart |

Przykład `/api/info`:

```json
{
  "app": "audi-led-lamps",
  "device_id": "A4:CF:12:34:56:78",
  "ssid": "AUDI-LED-345678",
  "fw_version": "1.0.0",
  "fw_date": "Jan 15 2025",
  "fw_time": "10:20:30",
  "idf_version": "v5.5.2",
  "running_partition": "ota_0",
  "boot_partition": "ota_0",
  "rollback_available": true,
  "settings": { "role": "LEWE", "brightness": 255, "white": {"r":0,"g":0,"b":0,"w":255}, "signal": {"r":255,"g":32,"b":0}, "signal_speed_ms": 15, "signal_style": 0, "timeout_ms": 1500, "led_count": 30, "ap_password": "audi-led123" }
}
```

## Ustawienia (NVS)

| Klucz JSON        | Zakres | Domyślnie | Opis |
|-------------------|--------|-----------|------|
| `role`            | string | ""        | LEWE / PRAWE |
| `brightness`      | 0–255  | 255       | jasność główna |
| `white.r/g/b/w`   | 0–255  | 0/0/0/255 | kolor spoczynkowy (biel) |
| `signal.r/g/b`    | 0–255  | 255/32/0  | kolor kierunkowskazu (pomarańcz) |
| `signal_speed_ms` | 5–200  | 15        | krok animacji |
| `signal_style`    | 0/1/2  | 0         | 0=wypełnianie, 1=biegnący punkt, 2=miganie |
| `timeout_ms`      | 100–5000 | 1500   | powrót do bieli po braku sygnału |
| `led_count`       | 1–64   | 30        | liczba pikseli |
| `ap_password`     | string | audi-led123 | hasło SoftAP |

## Budowa firmware

Wymagania: **ESP-IDF 5.5.2** (masz je zainstalowane — używane jest
`C:\Users\name\esp\v5.5.2\esp-idf`).

```powershell
# w katalogu audi_led_lamps
idf.py set-target esp32c6   # tylko przy pierwszym razie
idf.py build
idf.py -p COMx flash       # pierwszy raz przez USB
```

**Ważne zmiany względem poprzedniego kodu:**

- Partycje zmienione na **two OTA** (`factory` + `ota_0` + `ota_1`, po 1 MB) — flash 4 MB.
- Włączony **rollback**: `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`.
- Wersja firmware = `1.0.0` (ustawiana w `CMakeLists.txt`); data/godzina dodawana
  automatycznie z czasu kompilacji.

> Po pierwszym wgraniu (USB) każda kolejna aktualizacja idzie już przez aplikację (OTA).
> Binarka do OTA to `build/audi_led_lamps.bin`.

**Pierwsze uruchomienie nowego firmware:** jeśli miałeś stary firmware (pojedyncza
partycja), nowy układ partycji wymaga pełnego wgrania (bootloader + tablica partycji +
aplikacja): `idf.py -p COMx flash` (to wgra wszystko) albo `idf.py -p COMx erase-flash flash`.

## Budowa aplikacji Android

Wymagania: **Android Studio** (JDK 17 + SDK + Gradle). Twój Java 8 jest za stary —
Android Studio dostarcza właściwy JDK.

1. Otwórz katalog `android/` w Android Studio (File → Open).
2. Poczekaj na synchronizację Gradle (przy braku wrappera Android Studio zaproponuje
   jego utworzenie / pobranie Gradle 8.7).
3. Uruchom na telefonie z Androidem 10+ (minSdk 26; na Androidzie 8–9 łączenie z AP
   trzeba zrobić ręcznie w ustawieniach telefonu).

**Używanie aplikacji:**

1. Przyznaj uprawnienie lokalizacji (potrzebne do skanowania WiFi).
2. „Skanuj" — zobaczysz sieci `AUDI-LED-XXXXXX`.
3. Przypisz rolę **LEWE** i **PRAWE**.
4. „Połącz" → podgląd wersji/daty firmware i edycja ustawień (jasność, kolory,
   prędkość, styl, timeout). „Zapisz" wysyła do NVS i działa od razu.
5. Aktualizacja firmware: wybierz plik `.bin` (pojedyncze urządzenie) albo przypisz
   LEWE/PRAWE i użyj „Wybierz firmware" w sekcji „Aktualizacja obu sterowników"
   (wgra po kolei z paskiem postępu).

## Bezpieczeństwo OTA / rollback

1. Aplikacja wysyła binarkę na `POST /api/ota`; ESP32 zapisuje ją do **nieaktywnej**
   partycji (`esp_ota_write`), waliduje i ustawia ją jako startową.
2. ESP32 restartuje się (po ~1,5 s od wysłania „OK").
3. Nowy firmware po starcie wywołuje `esp_ota_mark_app_valid_cancel_rollback()`.
   Jeśli **nie** uda mu się wystartować (np. crash/pętla resetów), bootloader sam
   wraca do poprzedniej partycji (rollback).
4. Aplikacja po restarcie ponownie odczytuje `/api/info` i pokazuje nową wersję/datę.

## Połączenia (przypomnienie)

- Taśma WS2814 zasilana **osobno z 12 V**, **wspólna masa** z ESP32.
- **12 V NIE podłączaj do GPIO**.
- Dane taśmy: **D7 = GPIO17** (RMT).
- Sygnał kierunkowskazu (transoptor, PNP 3,3 V): **D9 = GPIO20** (HIGH = aktywny).

## Notatki

- Domyślne hasło SoftAP to `audi-led123`; da się je zmienić w ustawieniach, ale wtedy
  zmień je też w aplikacji (stała `DEFAULT_PASSWORD` w `MainViewModel.kt`), bo inaczej
  telefon nie połączy się ponownie.
- Dwa sterowniki mają ten sam firmware — nie trzeba kompilować dwóch wariantów.
