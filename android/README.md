# Android Companion APK — Smart Restaurant Ecosystem

This directory contains the native Android WebView wrapper project for **Smart Restaurant Ecosystem** (Bundals × New LJ Hackathon).

## Features
- **Works Offline Immediately:** Launches into an embedded Smart Restaurant Ecosystem mobile preview (`assets/offline/index.html`) styled with the Warm Cream (`#F6F0E8`), Cocoa Brown (`#6B432E`), and Honey Gold (`#D49B54`) design system.
- **Connects to Live Platform:** Tap **Connect Server** to point to your deployed Vercel URL or local LAN dev server (e.g., `http://192.168.1.5:3000`). The URL is persisted in `SharedPreferences`.
- **AR & Camera Ready:** Requests camera permission for QR workflows and natively intercepts `intent://` URLs so Google `<model-viewer>` AR Scene Viewer opens cleanly on supported Android phones.

## Prebuilt Downloadable APK
- Project release file: `../releases/smart-restaurant-ecosystem.apk`
- Web download route: `/downloads/smart-restaurant-ecosystem.apk` (served from `../public/downloads/smart-restaurant-ecosystem.apk`)

## Rebuild the APK
From PowerShell on Windows (requires Android SDK + Android Studio JBR):
```powershell
powershell -ExecutionPolicy Bypass -File .\android\build-apk.ps1
```
