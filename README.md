# Smart Wrist-Rest HMI (Web Dashboard + ESP32 Firmware)

Sistem *Smart Wrist-Rest* pencegah & pereda *Carpal Tunnel Syndrome* (CTS) berbasis sensor tekanan (RFP602 / FSR-402) dan terapi pijat getar ritmik (ERM 1027) dengan integrasi langsung **ESP32 ↔ Web Serial API**.

## Struktur Repository
- `index.html`, `style.css`, `script.js`, `exercise-art.js` — Web Dashboard (mendukung **Web Serial API** `115200` baud + Mode Demo cadangan).
- `firmware/smart_wrist_rest.ino` — Firmware ESP32 DevKit V1 (30-Pin) dengan mode `SIMULATION` (`1` untuk Cirkit/Wokwi, `0` untuk hardware nyata).

## Cara Menjalankan
1. **Upload Firmware:** Buka `firmware/smart_wrist_rest.ino` di Arduino IDE, sesuaikan `#define SIMULATION 0` untuk alat fisik, lalu upload ke ESP32.
2. **Jalankan Web Dashboard:**
   - Buka lewat **Google Chrome / Microsoft Edge** (via `https://` GitHub Pages / Netlify / Vercel, atau `http://localhost` Live Server).
   - Pastikan Serial Monitor Arduino IDE sudah ditutup.
   - Klik **Connect to Smart Wrist** → pilih port COM ESP32 → klik **Start**.
3. **Kalibrasi Nol:** Klik tombol **Calibrate** saat tangan tidak menekan bantalan untuk me-reset titik nol (`TARE`).

## Format Data Serial (`115200` baud)
- **ESP32 → Web:** `{"l":1514,"r":1792,"pl":50,"pr":59,"sl":12.4,"sr":45.8,"st":"ACTIVE","pwm":0}`
- **Web → ESP32:** `TARE`, `MASSAGE`, `STOP` (diakhiri `\n`)
