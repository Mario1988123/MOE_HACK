/*
 * Magic Lock Screen - ESP32 WiFi Beacon Magic Trick
 * Pantalla de bloqueo realista para trucos de magia con cartas
 *
 * PIN System: PPVV
 * - PP: Palo (01=♥, 02=♠, 03=♣, 04=♦)
 * - VV: Valor (01=A, 02-10=números, 11=J, 12=Q, 13=K)
 * - Si primer dígito es 2: añadir otra carta (ej: 2312 = Q♣ + otra)
 */

#include <WiFi.h>
#include <WebServer.h>
#include "esp_wifi.h"
#include <DNSServer.h>
#include <EEPROM.h>

WebServer server(80);
DNSServer dnsServer;

// Configuración por defecto
const char* AP_SSID = "iPhone";
const char* AP_PASSWORD = "12345678";

// Dominio configurable (guardado en EEPROM)
char DOMINIO[32] = "magic.mazo";
#define EEPROM_SIZE 64
#define DOMAIN_ADDR 0

int numCartas = 1;
bool transmitiendo = false;

// Beacon Packet
uint8_t packet[128] = {
  0x80, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
  0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x01, 0x02, 0x03, 0x04,
  0x05, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x32, 0x00, 0x31, 0x04, 0x00
};

String cartasSeleccionadas[10];
char ssids[50][33];
int totalRedesActivas = 0;

// Caracteres invisibles para variaciones
const char* invisibles[] = {
  "\u200B", "\u200B\u200B", "\u200B\u200B\u200B", "\u200B\u200B\u200B\u200B",
  "\u200B\u200B\u200B\u200B\u200B", "\u200B\u200B\u200B\u200B\u200B\u200B",
  "\u200B\u200B\u200B\u200B\u200B\u200B\u200B", "\u200B\u200B\u200B\u200B\u200B\u200B\u200B\u200B",
  " \u200B", "  \u200B", " \u200B\u200B", "  \u200B\u200B",
  " \u200B\u200B\u200B", "  \u200B\u200B\u200B", " \u200B\u200B\u200B\u200B", "  \u200B\u200B\u200B\u200B",
  "   \u200B", "   \u200B\u200B", "    \u200B", "    \u200B\u200B",
  "\u200B ", "\u200B  ", "\u200B   ", "\u200B    ",
  "\u200B\u200B ", "\u200B\u200B  ", "\u200B\u200B   ", "\u200B\u200B    ",
  "\u200B \u200B", "\u200B  \u200B", " \u200B ", "  \u200B  ",
  " \u200B  \u200B", "  \u200B \u200B", "\u200B \u200B ", "\u200B  \u200B  ",
  "   \u200B   ", "    \u200B    ", "\u200B\u200B\u200B ", "\u200B\u200B\u200B  ",
  " \u200B\u200B\u200B ", "  \u200B\u200B\u200B  ", "\u200B \u200B \u200B", " \u200B \u200B ",
  "  \u200B  \u200B  ", "\u200B   \u200B", "\u200B    \u200B", " \u200B   \u200B ",
  "\u200B\u200B \u200B\u200B", " \u200B\u200B \u200B\u200B "
};

// =================== HTML PRINCIPAL - LOCK SCREEN ===================
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, viewport-fit=cover, user-scalable=no, maximum-scale=1.0">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="Lock">
<link rel="apple-touch-icon" href="/icon.png">
<meta name="mobile-web-app-capable" content="yes">
<meta name="theme-color" content="#000000">
<link rel="manifest" href="/manifest.json">
<title>Lock Screen</title>
<script>if('serviceWorker' in navigator){navigator.serviceWorker.register('/sw.js');}</script>
<style>
* { margin:0; padding:0; box-sizing:border-box; -webkit-tap-highlight-color:transparent; user-select:none; }

html, body {
  width: 100%; height: 100%;
  overflow: hidden;
  background: #000;
  font-family: -apple-system, BlinkMacSystemFont, 'SF Pro Display', 'Helvetica Neue', sans-serif;
}

/* =================== IPHONE LOCK SCREEN =================== */
.iphone-screen {
  width: 100%; height: 100%;
  background: linear-gradient(180deg, #1a1a2e 0%, #16213e 50%, #0f3460 100%);
  display: flex; flex-direction: column;
  align-items: center;
  padding-top: env(safe-area-inset-top, 50px);
  position: relative;
  display: none;
}

.iphone-screen.active { display: flex; }

.iphone-time {
  font-size: 82px;
  font-weight: 200;
  color: white;
  letter-spacing: -2px;
  margin-top: 30px;
}

.iphone-date {
  font-size: 20px;
  font-weight: 400;
  color: rgba(255,255,255,0.8);
  margin-top: 5px;
}

/* Face ID */
.face-id-container {
  margin-top: 60px;
  width: 50px; height: 50px;
  position: relative;
}

.face-id-icon {
  width: 50px; height: 50px;
  stroke: rgba(255,255,255,0.6);
  stroke-width: 2;
  fill: none;
}

.face-id-scanning {
  position: absolute;
  top: 0; left: 0;
  width: 50px; height: 50px;
  border: 2px solid #30d158;
  border-radius: 12px;
  opacity: 0;
  transform: scale(0.8);
}

.face-id-container.scanning .face-id-scanning {
  animation: faceIdScan 1.5s ease-out forwards;
}

@keyframes faceIdScan {
  0% { opacity: 0; transform: scale(0.8); }
  30% { opacity: 1; transform: scale(1); }
  60% { opacity: 1; transform: scale(1); }
  100% { opacity: 0; transform: scale(1.2); }
}

.face-id-success {
  position: absolute;
  top: 50%; left: 50%;
  transform: translate(-50%, -50%);
  width: 30px; height: 30px;
  opacity: 0;
}

.face-id-container.success .face-id-success {
  animation: checkmarkAppear 0.5s ease-out 0.3s forwards;
}

@keyframes checkmarkAppear {
  0% { opacity: 0; transform: translate(-50%, -50%) scale(0.5); }
  100% { opacity: 1; transform: translate(-50%, -50%) scale(1); }
}

/* Lock Icon */
.lock-icon-container {
  margin-top: 15px;
  width: 24px; height: 30px;
  position: relative;
}

.lock-icon {
  width: 24px; height: 30px;
  fill: rgba(255,255,255,0.6);
  transition: all 0.3s;
}

.lock-icon-container.unlocked .lock-icon {
  fill: #30d158;
}

/* Swipe indicator */
.swipe-indicator {
  position: absolute;
  bottom: 130px;
  left: 50%;
  transform: translateX(-50%);
  color: rgba(255,255,255,0.5);
  font-size: 14px;
  font-weight: 500;
}

/* PIN Pad iPhone */
.pin-container-iphone {
  position: absolute;
  bottom: 0;
  left: 0; right: 0;
  height: 420px;
  background: rgba(0,0,0,0.4);
  backdrop-filter: blur(30px);
  -webkit-backdrop-filter: blur(30px);
  padding: 30px 40px 50px;
  display: flex;
  flex-direction: column;
  align-items: center;
  transform: translateY(100%);
  transition: transform 0.4s cubic-bezier(0.4, 0, 0.2, 1);
}

.pin-container-iphone.visible {
  transform: translateY(0);
}

.pin-title-iphone {
  color: white;
  font-size: 18px;
  font-weight: 400;
  margin-bottom: 15px;
}

.pin-dots-iphone {
  display: flex;
  gap: 18px;
  margin-bottom: 35px;
}

.pin-dot-iphone {
  width: 14px; height: 14px;
  border-radius: 50%;
  border: 2px solid rgba(255,255,255,0.5);
  background: transparent;
  transition: all 0.15s;
}

.pin-dot-iphone.filled {
  background: white;
  border-color: white;
}

.pin-dot-iphone.error {
  border-color: #ff3b30;
  background: #ff3b30;
  animation: shake 0.4s;
}

@keyframes shake {
  0%, 100% { transform: translateX(0); }
  20%, 60% { transform: translateX(-8px); }
  40%, 80% { transform: translateX(8px); }
}

.pin-pad-iphone {
  display: grid;
  grid-template-columns: repeat(3, 80px);
  gap: 18px;
}

.pin-btn-iphone {
  width: 80px; height: 80px;
  border-radius: 50%;
  background: rgba(255,255,255,0.1);
  border: none;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  transition: background 0.1s;
  -webkit-tap-highlight-color: transparent;
}

.pin-btn-iphone:active {
  background: rgba(255,255,255,0.3);
}

.pin-btn-iphone .number {
  color: white;
  font-size: 32px;
  font-weight: 300;
  line-height: 1;
}

.pin-btn-iphone .letters {
  color: rgba(255,255,255,0.5);
  font-size: 10px;
  font-weight: 500;
  letter-spacing: 2px;
  margin-top: 3px;
}

.pin-btn-iphone.empty {
  background: transparent;
  pointer-events: none;
}

.pin-btn-iphone.delete {
  background: transparent;
}

.pin-btn-iphone.delete span {
  color: white;
  font-size: 16px;
}

/* =================== ANDROID LOCK SCREEN =================== */
.android-screen {
  width: 100%; height: 100%;
  background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
  display: flex; flex-direction: column;
  align-items: center;
  position: relative;
  display: none;
}

.android-screen.active { display: flex; }

.android-status-bar {
  width: 100%;
  padding: 10px 20px;
  padding-top: env(safe-area-inset-top, 10px);
  display: flex;
  justify-content: space-between;
  align-items: center;
}

.android-status-icons {
  display: flex;
  gap: 8px;
  align-items: center;
}

.android-status-icons svg {
  width: 18px; height: 18px;
  fill: white;
}

.android-status-time {
  color: white;
  font-size: 14px;
  font-weight: 500;
}

.android-clock {
  margin-top: 80px;
  text-align: center;
}

.android-time {
  font-size: 72px;
  font-weight: 200;
  color: white;
  letter-spacing: -1px;
}

.android-date {
  font-size: 16px;
  color: rgba(255,255,255,0.8);
  margin-top: 8px;
}

/* Fingerprint */
.fingerprint-container {
  margin-top: auto;
  margin-bottom: 40px;
  width: 70px; height: 70px;
  border-radius: 50%;
  background: rgba(255,255,255,0.1);
  display: flex;
  align-items: center;
  justify-content: center;
  position: relative;
}

.fingerprint-icon {
  width: 40px; height: 40px;
  fill: rgba(255,255,255,0.7);
  transition: fill 0.3s;
}

.fingerprint-container.scanning .fingerprint-icon {
  fill: #4fc3f7;
}

.fingerprint-container.success .fingerprint-icon {
  fill: #69f0ae;
}

.fingerprint-ring {
  position: absolute;
  width: 70px; height: 70px;
  border-radius: 50%;
  border: 2px solid transparent;
}

.fingerprint-container.scanning .fingerprint-ring {
  border-color: #4fc3f7;
  animation: fingerprintPulse 1s ease-out infinite;
}

.fingerprint-container.success .fingerprint-ring {
  border-color: #69f0ae;
  animation: none;
}

@keyframes fingerprintPulse {
  0% { transform: scale(1); opacity: 1; }
  100% { transform: scale(1.3); opacity: 0; }
}

.fingerprint-text {
  position: absolute;
  bottom: -30px;
  color: rgba(255,255,255,0.7);
  font-size: 12px;
  white-space: nowrap;
}

/* PIN Pad Android */
.pin-container-android {
  position: absolute;
  bottom: 0;
  left: 0; right: 0;
  background: rgba(0,0,0,0.85);
  padding: 30px 30px 40px;
  display: flex;
  flex-direction: column;
  align-items: center;
  transform: translateY(100%);
  transition: transform 0.3s ease;
}

.pin-container-android.visible {
  transform: translateY(0);
}

.pin-title-android {
  color: white;
  font-size: 16px;
  margin-bottom: 20px;
}

.pin-display-android {
  display: flex;
  gap: 15px;
  margin-bottom: 30px;
}

.pin-digit-android {
  width: 45px; height: 50px;
  border-bottom: 2px solid rgba(255,255,255,0.3);
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 28px;
  color: white;
}

.pin-digit-android.filled::after {
  content: '●';
  font-size: 18px;
}

.pin-digit-android.error {
  border-color: #f44336;
  animation: shake 0.4s;
}

.pin-pad-android {
  display: grid;
  grid-template-columns: repeat(3, 80px);
  gap: 15px;
}

.pin-btn-android {
  width: 80px; height: 60px;
  border-radius: 8px;
  background: rgba(255,255,255,0.1);
  border: none;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  transition: background 0.15s;
}

.pin-btn-android:active {
  background: rgba(255,255,255,0.25);
}

.pin-btn-android .number {
  color: white;
  font-size: 26px;
  font-weight: 400;
}

.pin-btn-android .letters {
  color: rgba(255,255,255,0.5);
  font-size: 9px;
  letter-spacing: 1px;
}

.pin-btn-android.empty {
  background: transparent;
}

.pin-btn-android.delete {
  background: transparent;
}

.pin-btn-android.delete svg {
  width: 28px; height: 28px;
  fill: white;
}

/* =================== MENÚ SECRETO =================== */
.secret-menu {
  position: fixed;
  top: 0; left: 0;
  width: 100%; height: 100%;
  background: rgba(0,0,0,0.95);
  z-index: 1000;
  display: none;
  flex-direction: column;
  padding: 60px 20px 30px;
  overflow-y: auto;
}

.secret-menu.visible { display: flex; }

.menu-header {
  display: flex;
  justify-content: space-between;
  align-items: center;
  margin-bottom: 30px;
}

.menu-title {
  color: #fff;
  font-size: 24px;
  font-weight: 600;
}

.menu-close {
  width: 40px; height: 40px;
  background: rgba(255,255,255,0.1);
  border: none;
  border-radius: 50%;
  color: white;
  font-size: 24px;
  cursor: pointer;
}

.menu-section {
  background: rgba(255,255,255,0.05);
  border-radius: 16px;
  padding: 20px;
  margin-bottom: 20px;
}

.menu-section-title {
  color: #888;
  font-size: 12px;
  text-transform: uppercase;
  letter-spacing: 1px;
  margin-bottom: 15px;
}

.theme-selector {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 15px;
}

.theme-option {
  padding: 20px;
  border-radius: 12px;
  border: 2px solid transparent;
  background: rgba(255,255,255,0.05);
  cursor: pointer;
  text-align: center;
  transition: all 0.2s;
}

.theme-option.active {
  border-color: #007AFF;
  background: rgba(0,122,255,0.1);
}

.theme-option-icon {
  font-size: 40px;
  margin-bottom: 10px;
}

.theme-option-label {
  color: white;
  font-size: 14px;
  font-weight: 500;
}

/* Cards menu in secret menu */
.cards-section {
  margin-top: 10px;
}

.cards-count-selector {
  display: flex;
  gap: 8px;
  flex-wrap: wrap;
  margin-bottom: 20px;
}

.count-btn {
  width: 40px; height: 40px;
  border-radius: 10px;
  border: 2px solid rgba(255,255,255,0.2);
  background: transparent;
  color: white;
  font-size: 16px;
  font-weight: 600;
  cursor: pointer;
}

.count-btn.active {
  background: #007AFF;
  border-color: #007AFF;
}

.suits-row {
  display: grid;
  grid-template-columns: repeat(4, 1fr);
  gap: 10px;
  margin-bottom: 15px;
}

.suit-button {
  height: 60px;
  border-radius: 12px;
  border: 2px solid rgba(255,255,255,0.15);
  background: rgba(255,255,255,0.05);
  font-size: 32px;
  cursor: pointer;
}

.ranks-row {
  display: none;
  grid-template-columns: repeat(7, 1fr);
  gap: 8px;
  margin-bottom: 15px;
}

.ranks-row.visible { display: grid; }

.rank-button {
  height: 45px;
  border-radius: 8px;
  border: 1px solid rgba(255,255,255,0.2);
  background: rgba(255,255,255,0.05);
  color: white;
  font-size: 16px;
  font-weight: 600;
  cursor: pointer;
}

.custom-text-row {
  display: flex;
  gap: 10px;
}

.custom-text-input {
  flex: 1;
  padding: 14px;
  border-radius: 10px;
  border: none;
  background: rgba(255,255,255,0.1);
  color: white;
  font-size: 16px;
}

.custom-text-input::placeholder { color: rgba(255,255,255,0.4); }

.add-custom-btn {
  padding: 0 20px;
  border-radius: 10px;
  border: none;
  background: #007AFF;
  color: white;
  font-weight: 600;
  cursor: pointer;
}

.selected-cards-display {
  background: rgba(255,255,255,0.05);
  border-radius: 12px;
  padding: 15px;
  min-height: 60px;
}

.selected-cards-header {
  display: flex;
  justify-content: space-between;
  align-items: center;
  margin-bottom: 10px;
}

.selected-label {
  color: #888;
  font-size: 12px;
}

.clear-cards-btn {
  background: rgba(255,59,48,0.2);
  border: none;
  border-radius: 6px;
  padding: 6px 12px;
  color: #ff3b30;
  font-size: 12px;
  cursor: pointer;
}

.cards-chips {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}

.card-chip-item {
  display: flex;
  align-items: center;
  gap: 8px;
  background: rgba(255,255,255,0.1);
  border-radius: 8px;
  padding: 8px 12px;
  color: white;
  font-size: 14px;
}

.remove-chip {
  width: 20px; height: 20px;
  border-radius: 50%;
  background: #ff3b30;
  border: none;
  color: white;
  font-size: 14px;
  cursor: pointer;
  display: flex;
  align-items: center;
  justify-content: center;
}

.empty-cards {
  color: rgba(255,255,255,0.4);
  font-size: 14px;
  text-align: center;
  padding: 10px;
}

.action-buttons {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 15px;
  margin-top: 20px;
}

.action-btn {
  padding: 16px;
  border-radius: 12px;
  border: none;
  font-size: 16px;
  font-weight: 600;
  cursor: pointer;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 8px;
}

.start-action-btn {
  background: #34c759;
  color: white;
}

.stop-action-btn {
  background: #ff3b30;
  color: white;
}

/* Domain config */
.domain-config {
  display: flex;
  gap: 10px;
  margin-top: 15px;
}

.domain-input {
  flex: 1;
  padding: 14px;
  border-radius: 10px;
  border: none;
  background: rgba(255,255,255,0.1);
  color: white;
  font-size: 14px;
}

.save-domain-btn {
  padding: 0 20px;
  border-radius: 10px;
  border: none;
  background: #34c759;
  color: white;
  font-weight: 600;
  cursor: pointer;
}

.current-domain {
  color: rgba(255,255,255,0.5);
  font-size: 12px;
  margin-top: 10px;
}

/* Status indicator */
.status-bar-menu {
  background: rgba(52,199,89,0.2);
  border: 1px solid #34c759;
  border-radius: 10px;
  padding: 12px 15px;
  display: flex;
  align-items: center;
  gap: 10px;
  margin-bottom: 20px;
  display: none;
}

.status-bar-menu.active { display: flex; }

.status-dot {
  width: 10px; height: 10px;
  border-radius: 50%;
  background: #34c759;
  animation: pulse 1.5s infinite;
}

@keyframes pulse {
  0%, 100% { opacity: 1; }
  50% { opacity: 0.5; }
}

.status-text-menu {
  color: #34c759;
  font-size: 14px;
  flex: 1;
}

/* Secret trigger area */
.secret-trigger {
  position: fixed;
  top: 0; left: 0;
  width: 80px; height: 80px;
  z-index: 100;
}

/* Fullscreen exit hint */
.fullscreen-hint {
  position: fixed;
  bottom: 20px;
  left: 50%;
  transform: translateX(-50%);
  background: rgba(0,0,0,0.7);
  padding: 8px 16px;
  border-radius: 20px;
  color: rgba(255,255,255,0.6);
  font-size: 11px;
  opacity: 0;
  transition: opacity 0.3s;
  pointer-events: none;
  z-index: 50;
}

.fullscreen-hint.visible {
  opacity: 1;
}

/* Toast */
.toast-notification {
  position: fixed;
  bottom: 40px;
  left: 50%;
  transform: translateX(-50%) translateY(100px);
  background: rgba(0,0,0,0.9);
  border: 1px solid rgba(255,255,255,0.2);
  padding: 14px 24px;
  border-radius: 12px;
  color: white;
  font-weight: 500;
  z-index: 2000;
  opacity: 0;
  transition: all 0.3s;
}

.toast-notification.show {
  transform: translateX(-50%) translateY(0);
  opacity: 1;
}

/* Home indicator */
.home-indicator {
  position: fixed;
  bottom: 8px;
  left: 50%;
  transform: translateX(-50%);
  width: 134px;
  height: 5px;
  background: rgba(255,255,255,0.3);
  border-radius: 3px;
}
</style>
</head>
<body>
  <!-- Secret trigger area (top-left corner) -->
  <div class="secret-trigger" id="secretTrigger"></div>

  <!-- iPhone Lock Screen -->
  <div class="iphone-screen active" id="iphoneScreen">
    <div class="iphone-time" id="iphoneTime">9:41</div>
    <div class="iphone-date" id="iphoneDate">lunes, 15 de diciembre</div>

    <div class="face-id-container" id="faceIdContainer">
      <svg class="face-id-icon" viewBox="0 0 24 24">
        <path d="M6 2C4.9 2 4 2.9 4 4v3H2V4c0-2.2 1.8-4 4-4h3v2H6z"/>
        <path d="M18 2h-3V0h3c2.2 0 4 1.8 4 4v3h-2V4c0-1.1-.9-2-2-2z"/>
        <path d="M18 22c1.1 0 2-.9 2-2v-3h2v3c0 2.2-1.8 4-4 4h-3v-2h3z"/>
        <path d="M6 22h3v2H6c-2.2 0-4-1.8-4-4v-3h2v3c0 1.1.9 2 2 2z"/>
        <circle cx="9" cy="9" r="1"/>
        <circle cx="15" cy="9" r="1"/>
        <path d="M12 14c-2 0-3 1-3 2h6c0-1-1-2-3-2z"/>
      </svg>
      <div class="face-id-scanning"></div>
      <svg class="face-id-success" viewBox="0 0 24 24" fill="#30d158">
        <path d="M9 16.2L4.8 12l-1.4 1.4L9 19 21 7l-1.4-1.4L9 16.2z"/>
      </svg>
    </div>

    <div class="lock-icon-container" id="lockIconContainer">
      <svg class="lock-icon" viewBox="0 0 24 24">
        <path d="M18 10h-1V7c0-2.8-2.2-5-5-5S7 4.2 7 7v3H6c-1.1 0-2 .9-2 2v8c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2v-8c0-1.1-.9-2-2-2zm-6 9c-1.1 0-2-.9-2-2s.9-2 2-2 2 .9 2 2-.9 2-2 2zm3-9H9V7c0-1.7 1.3-3 3-3s3 1.3 3 3v3z"/>
      </svg>
    </div>

    <div class="swipe-indicator">Desliza hacia arriba</div>

    <div class="pin-container-iphone" id="pinContainerIphone">
      <div class="pin-title-iphone">Introduce el código</div>
      <div class="pin-dots-iphone" id="pinDotsIphone">
        <div class="pin-dot-iphone"></div>
        <div class="pin-dot-iphone"></div>
        <div class="pin-dot-iphone"></div>
        <div class="pin-dot-iphone"></div>
      </div>
      <div class="pin-pad-iphone">
        <button class="pin-btn-iphone" onclick="pressKey('1')"><span class="number">1</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('2')"><span class="number">2</span><span class="letters">ABC</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('3')"><span class="number">3</span><span class="letters">DEF</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('4')"><span class="number">4</span><span class="letters">GHI</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('5')"><span class="number">5</span><span class="letters">JKL</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('6')"><span class="number">6</span><span class="letters">MNO</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('7')"><span class="number">7</span><span class="letters">PQRS</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('8')"><span class="number">8</span><span class="letters">TUV</span></button>
        <button class="pin-btn-iphone" onclick="pressKey('9')"><span class="number">9</span><span class="letters">WXYZ</span></button>
        <button class="pin-btn-iphone empty"></button>
        <button class="pin-btn-iphone" onclick="pressKey('0')"><span class="number">0</span></button>
        <button class="pin-btn-iphone delete" onclick="deleteKey()"><span>Borrar</span></button>
      </div>
    </div>
  </div>

  <!-- Android Lock Screen -->
  <div class="android-screen" id="androidScreen">
    <div class="android-status-bar">
      <div class="android-status-time" id="androidStatusTime">9:41</div>
      <div class="android-status-icons">
        <svg viewBox="0 0 24 24"><path d="M12 21.5c5.5 0 10-4.5 10-10h-2c0 4.4-3.6 8-8 8s-8-3.6-8-8 3.6-8 8-8V1.5c-5.5 0-10 4.5-10 10s4.5 10 10 10z"/></svg>
        <svg viewBox="0 0 24 24"><path d="M1 9l2 2c4.97-4.97 13.03-4.97 18 0l2-2C16.93 2.93 7.08 2.93 1 9zm8 8l3 3 3-3c-1.65-1.66-4.34-1.66-6 0zm-4-4l2 2c2.76-2.76 7.24-2.76 10 0l2-2C15.14 9.14 8.87 9.14 5 13z"/></svg>
        <svg viewBox="0 0 24 24"><path d="M15.67 4H14V2h-4v2H8.33C7.6 4 7 4.6 7 5.33v15.33C7 21.4 7.6 22 8.33 22h7.33c.74 0 1.34-.6 1.34-1.33V5.33C17 4.6 16.4 4 15.67 4z"/></svg>
      </div>
    </div>

    <div class="android-clock">
      <div class="android-time" id="androidTime">9:41</div>
      <div class="android-date" id="androidDate">lun, 15 dic</div>
    </div>

    <div class="fingerprint-container" id="fingerprintContainer">
      <svg class="fingerprint-icon" viewBox="0 0 24 24">
        <path d="M17.81 4.47c-.08 0-.16-.02-.23-.06C15.66 3.42 14 3 12.01 3c-1.98 0-3.86.47-5.57 1.41-.24.13-.54.04-.68-.2-.13-.24-.04-.55.2-.68C7.82 2.52 9.86 2 12.01 2c2.13 0 3.99.47 6.03 1.52.25.13.34.43.21.67-.09.18-.26.28-.44.28zM3.5 9.72c-.1 0-.2-.03-.29-.09-.23-.16-.28-.47-.12-.7.99-1.4 2.25-2.5 3.75-3.27C9.98 4.04 14 4.03 17.15 5.65c1.5.77 2.76 1.86 3.75 3.25.16.22.11.54-.12.7-.23.16-.54.11-.7-.12-.9-1.26-2.04-2.25-3.39-2.94-2.87-1.47-6.54-1.47-9.4.01-1.36.7-2.5 1.7-3.4 2.96-.08.14-.23.21-.39.21zm6.25 12.07c-.13 0-.26-.05-.35-.15-.87-.87-1.34-1.43-2.01-2.64-.69-1.23-1.05-2.73-1.05-4.34 0-2.97 2.54-5.39 5.66-5.39s5.66 2.42 5.66 5.39c0 .28-.22.5-.5.5s-.5-.22-.5-.5c0-2.42-2.09-4.39-4.66-4.39-2.57 0-4.66 1.97-4.66 4.39 0 1.44.32 2.77.93 3.85.64 1.15 1.08 1.64 1.85 2.42.19.2.19.51 0 .71-.11.1-.24.15-.37.15zm7.17-1.85c-1.19 0-2.24-.3-3.1-.89-1.49-1.01-2.38-2.65-2.38-4.39 0-.28.22-.5.5-.5s.5.22.5.5c0 1.41.72 2.74 1.94 3.56.71.48 1.54.71 2.54.71.24 0 .64-.03 1.04-.1.27-.05.53.13.58.41.05.27-.13.53-.41.58-.57.11-1.07.12-1.21.12zM14.91 22c-.04 0-.09-.01-.13-.02-1.59-.44-2.63-1.03-3.72-2.1-1.4-1.39-2.17-3.24-2.17-5.22 0-1.62 1.38-2.94 3.08-2.94 1.7 0 3.08 1.32 3.08 2.94 0 1.07.93 1.94 2.08 1.94s2.08-.87 2.08-1.94c0-3.77-3.25-6.83-7.25-6.83-2.84 0-5.44 1.58-6.61 4.03-.39.81-.59 1.76-.59 2.8 0 .78.07 2.01.67 3.61.1.26-.03.55-.29.64-.26.1-.55-.04-.64-.29-.49-1.31-.73-2.61-.73-3.96 0-1.2.23-2.29.68-3.24 1.33-2.79 4.28-4.6 7.51-4.6 4.55 0 8.25 3.51 8.25 7.83 0 1.62-1.38 2.94-3.08 2.94s-3.08-1.32-3.08-2.94c0-1.07-.93-1.94-2.08-1.94s-2.08.87-2.08 1.94c0 1.71.66 3.31 1.87 4.51.95.94 1.86 1.46 3.27 1.85.27.07.42.35.35.61-.05.23-.26.38-.47.38z"/>
      </svg>
      <div class="fingerprint-ring"></div>
      <div class="fingerprint-text">Toca el sensor de huella</div>
    </div>

    <div class="pin-container-android" id="pinContainerAndroid">
      <div class="pin-title-android">Introduce PIN</div>
      <div class="pin-display-android" id="pinDisplayAndroid">
        <div class="pin-digit-android"></div>
        <div class="pin-digit-android"></div>
        <div class="pin-digit-android"></div>
        <div class="pin-digit-android"></div>
      </div>
      <div class="pin-pad-android">
        <button class="pin-btn-android" onclick="pressKey('1')"><span class="number">1</span></button>
        <button class="pin-btn-android" onclick="pressKey('2')"><span class="number">2</span><span class="letters">ABC</span></button>
        <button class="pin-btn-android" onclick="pressKey('3')"><span class="number">3</span><span class="letters">DEF</span></button>
        <button class="pin-btn-android" onclick="pressKey('4')"><span class="number">4</span><span class="letters">GHI</span></button>
        <button class="pin-btn-android" onclick="pressKey('5')"><span class="number">5</span><span class="letters">JKL</span></button>
        <button class="pin-btn-android" onclick="pressKey('6')"><span class="number">6</span><span class="letters">MNO</span></button>
        <button class="pin-btn-android" onclick="pressKey('7')"><span class="number">7</span><span class="letters">PQRS</span></button>
        <button class="pin-btn-android" onclick="pressKey('8')"><span class="number">8</span><span class="letters">TUV</span></button>
        <button class="pin-btn-android" onclick="pressKey('9')"><span class="number">9</span><span class="letters">WXYZ</span></button>
        <button class="pin-btn-android empty"></button>
        <button class="pin-btn-android" onclick="pressKey('0')"><span class="number">0</span></button>
        <button class="pin-btn-android delete" onclick="deleteKey()">
          <svg viewBox="0 0 24 24"><path d="M22 3H7c-.69 0-1.23.35-1.59.88L0 12l5.41 8.11c.36.53.9.89 1.59.89h15c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm-3 12.59L17.59 17 14 13.41 10.41 17 9 15.59 12.59 12 9 8.41 10.41 7 14 10.59 17.59 7 19 8.41 15.41 12 19 15.59z"/></svg>
        </button>
      </div>
    </div>
  </div>

  <!-- Secret Menu -->
  <div class="secret-menu" id="secretMenu">
    <div class="menu-header">
      <div class="menu-title">Configuración</div>
      <button class="menu-close" onclick="closeSecretMenu()">×</button>
    </div>

    <div class="status-bar-menu" id="statusBarMenu">
      <div class="status-dot"></div>
      <div class="status-text-menu" id="statusTextMenu">Transmitiendo...</div>
      <button onclick="stopTransmission()" style="background:#ff3b30;border:none;color:white;padding:8px 16px;border-radius:6px;font-weight:600;cursor:pointer;">STOP</button>
    </div>

    <div class="menu-section">
      <div class="menu-section-title">Aspecto de pantalla</div>
      <div class="theme-selector">
        <div class="theme-option active" id="themeIphone" onclick="setTheme('iphone')">
          <div class="theme-option-icon">📱</div>
          <div class="theme-option-label">iPhone</div>
        </div>
        <div class="theme-option" id="themeAndroid" onclick="setTheme('android')">
          <div class="theme-option-icon">🤖</div>
          <div class="theme-option-label">Android</div>
        </div>
      </div>
    </div>

    <div class="menu-section cards-section">
      <div class="menu-section-title">Modo avanzado - Múltiples cartas</div>

      <div class="cards-count-selector" id="cardsCountSelector"></div>

      <div style="color:#888;font-size:12px;margin-bottom:15px;">
        Seleccionar palo:
      </div>
      <div class="suits-row">
        <button class="suit-button" style="color:#ff2d55;" onclick="chooseSuitMenu('♥')">♥</button>
        <button class="suit-button" style="color:#000;" onclick="chooseSuitMenu('♠')">♠</button>
        <button class="suit-button" style="color:#000;" onclick="chooseSuitMenu('♣')">♣</button>
        <button class="suit-button" style="color:#ff2d55;" onclick="chooseSuitMenu('♦')">♦</button>
      </div>

      <div class="ranks-row" id="ranksRowMenu">
        <button class="rank-button" onclick="chooseRankMenu('A')">A</button>
        <button class="rank-button" onclick="chooseRankMenu('2')">2</button>
        <button class="rank-button" onclick="chooseRankMenu('3')">3</button>
        <button class="rank-button" onclick="chooseRankMenu('4')">4</button>
        <button class="rank-button" onclick="chooseRankMenu('5')">5</button>
        <button class="rank-button" onclick="chooseRankMenu('6')">6</button>
        <button class="rank-button" onclick="chooseRankMenu('7')">7</button>
        <button class="rank-button" onclick="chooseRankMenu('8')">8</button>
        <button class="rank-button" onclick="chooseRankMenu('9')">9</button>
        <button class="rank-button" onclick="chooseRankMenu('10')">10</button>
        <button class="rank-button" onclick="chooseRankMenu('J')">J</button>
        <button class="rank-button" onclick="chooseRankMenu('Q')">Q</button>
        <button class="rank-button" onclick="chooseRankMenu('K')">K</button>
        <button class="rank-button" onclick="chooseRankMenu('🃏')">🃏</button>
      </div>

      <div style="color:#888;font-size:12px;margin:15px 0 10px;">
        O texto personalizado:
      </div>
      <div class="custom-text-row">
        <input type="text" class="custom-text-input" id="customTextMenu" maxlength="32" placeholder="Escribe algo...">
        <button class="add-custom-btn" onclick="addCustomCardMenu()">+</button>
      </div>

      <div class="selected-cards-display" style="margin-top:15px;">
        <div class="selected-cards-header">
          <span class="selected-label">Seleccionadas: <span id="selectedCountMenu">0</span> / <span id="maxCardsMenu">1</span></span>
          <button class="clear-cards-btn" onclick="clearCardsMenu()">Limpiar</button>
        </div>
        <div class="cards-chips" id="cardsChipsMenu">
          <div class="empty-cards">Sin cartas seleccionadas</div>
        </div>
      </div>

      <div class="action-buttons">
        <button class="action-btn start-action-btn" onclick="startAdvancedTransmission()">▶ INICIAR</button>
        <button class="action-btn stop-action-btn" onclick="stopTransmission()">⏹ DETENER</button>
      </div>
    </div>

    <div class="menu-section">
      <div class="menu-section-title">Configuración de dominio</div>
      <div style="color:#888;font-size:12px;margin-bottom:10px;">
        Puedes acceder via 192.168.4.1 o con dominio personalizado:
      </div>
      <div class="domain-config">
        <input type="text" class="domain-input" id="domainInput" placeholder="magic.mazo" maxlength="30">
        <button class="save-domain-btn" onclick="saveDomain()">Guardar</button>
      </div>
      <div class="current-domain" id="currentDomain">Actual: magic.mazo</div>
    </div>

    <div class="menu-section" style="text-align:center;">
      <div style="color:#666;font-size:11px;">
        PIN: PP=Palo (01♥ 02♠ 03♣ 04♦) + VV=Valor (01-13)<br>
        Prefijo 2: añadir más cartas (ej: 2312 = Q♣ + otra)<br><br>
        Triple tap en esquina = abrir menú<br>
        Doble tap en reloj = salir fullscreen
      </div>
    </div>
  </div>

  <div class="fullscreen-hint" id="fullscreenHint">Doble tap en el reloj para salir</div>
  <div class="toast-notification" id="toast"></div>
  <div class="home-indicator"></div>

<script>
// =================== VARIABLES GLOBALES ===================
let currentTheme = localStorage.getItem('theme') || 'iphone';
let pinCode = '';
let isFullscreen = false;
let secretTapCount = 0;
let secretTapTimer = null;

// Advanced menu
let menuCardsCount = 1;
let menuSelectedCards = [];
let menuCurrentSuit = '';

// =================== INICIALIZACIÓN ===================
document.addEventListener('DOMContentLoaded', () => {
  setTheme(currentTheme);
  updateTime();
  setInterval(updateTime, 1000);
  initCardsCountSelector();
  loadCurrentDomain();

  // Secret menu trigger (triple tap on corner)
  document.getElementById('secretTrigger').addEventListener('click', handleSecretTap);

  // Swipe to show PIN (iPhone)
  let touchStartY = 0;
  document.getElementById('iphoneScreen').addEventListener('touchstart', (e) => {
    touchStartY = e.touches[0].clientY;
  });
  document.getElementById('iphoneScreen').addEventListener('touchend', (e) => {
    const touchEndY = e.changedTouches[0].clientY;
    if (touchStartY - touchEndY > 50) {
      showPinPad();
    }
  });

  // Tap fingerprint to show PIN (Android)
  document.getElementById('fingerprintContainer').addEventListener('click', showPinPad);

  // Double tap on clock to exit fullscreen
  let lastClockTap = 0;
  ['iphoneTime', 'androidTime'].forEach(id => {
    document.getElementById(id).addEventListener('click', () => {
      const now = Date.now();
      if (now - lastClockTap < 300) {
        exitFullscreen();
      }
      lastClockTap = now;
    });
  });

  // Auto fullscreen on PWA
  if (window.matchMedia('(display-mode: standalone)').matches) {
    setTimeout(goFullscreen, 500);
  }
});

// =================== TIEMPO ===================
function updateTime() {
  const now = new Date();
  const hours = now.getHours();
  const minutes = now.getMinutes().toString().padStart(2, '0');
  const timeStr = hours + ':' + minutes;

  document.getElementById('iphoneTime').textContent = timeStr;
  document.getElementById('androidTime').textContent = timeStr;
  document.getElementById('androidStatusTime').textContent = timeStr;

  const days = ['domingo','lunes','martes','miércoles','jueves','viernes','sábado'];
  const months = ['enero','febrero','marzo','abril','mayo','junio','julio','agosto','septiembre','octubre','noviembre','diciembre'];
  const shortDays = ['dom','lun','mar','mié','jue','vie','sáb'];
  const shortMonths = ['ene','feb','mar','abr','may','jun','jul','ago','sep','oct','nov','dic'];

  document.getElementById('iphoneDate').textContent =
    days[now.getDay()] + ', ' + now.getDate() + ' de ' + months[now.getMonth()];
  document.getElementById('androidDate').textContent =
    shortDays[now.getDay()] + ', ' + now.getDate() + ' ' + shortMonths[now.getMonth()];
}

// =================== TEMA ===================
function setTheme(theme) {
  currentTheme = theme;
  localStorage.setItem('theme', theme);

  document.getElementById('iphoneScreen').classList.toggle('active', theme === 'iphone');
  document.getElementById('androidScreen').classList.toggle('active', theme === 'android');
  document.getElementById('themeIphone').classList.toggle('active', theme === 'iphone');
  document.getElementById('themeAndroid').classList.toggle('active', theme === 'android');

  // Reset PIN
  pinCode = '';
  updatePinDisplay();
  hidePinPad();
}

// =================== MENÚ SECRETO ===================
function handleSecretTap() {
  secretTapCount++;
  if (secretTapTimer) clearTimeout(secretTapTimer);

  secretTapTimer = setTimeout(() => {
    secretTapCount = 0;
  }, 500);

  if (secretTapCount >= 3) {
    secretTapCount = 0;
    openSecretMenu();
  }
}

function openSecretMenu() {
  document.getElementById('secretMenu').classList.add('visible');
}

function closeSecretMenu() {
  document.getElementById('secretMenu').classList.remove('visible');
}

// =================== PIN PAD ===================
function showPinPad() {
  if (currentTheme === 'iphone') {
    // Face ID animation first
    const faceId = document.getElementById('faceIdContainer');
    faceId.classList.add('scanning');

    setTimeout(() => {
      faceId.classList.remove('scanning');
      document.getElementById('pinContainerIphone').classList.add('visible');
    }, 1500);
  } else {
    // Fingerprint animation
    const fp = document.getElementById('fingerprintContainer');
    fp.classList.add('scanning');

    setTimeout(() => {
      fp.classList.remove('scanning');
      document.getElementById('pinContainerAndroid').classList.add('visible');
    }, 1000);
  }
}

function hidePinPad() {
  document.getElementById('pinContainerIphone').classList.remove('visible');
  document.getElementById('pinContainerAndroid').classList.remove('visible');
}

function pressKey(key) {
  if (pinCode.length >= 4) return;

  pinCode += key;
  updatePinDisplay();

  // Haptic feedback
  if (navigator.vibrate) navigator.vibrate(10);

  if (pinCode.length === 4) {
    processPinCode();
  }
}

function deleteKey() {
  if (pinCode.length > 0) {
    pinCode = pinCode.slice(0, -1);
    updatePinDisplay();
  }
}

function updatePinDisplay() {
  if (currentTheme === 'iphone') {
    const dots = document.querySelectorAll('#pinDotsIphone .pin-dot-iphone');
    dots.forEach((dot, i) => {
      dot.classList.toggle('filled', i < pinCode.length);
      dot.classList.remove('error');
    });
  } else {
    const digits = document.querySelectorAll('#pinDisplayAndroid .pin-digit-android');
    digits.forEach((digit, i) => {
      digit.classList.toggle('filled', i < pinCode.length);
      digit.classList.remove('error');
    });
  }
}

// =================== PROCESAMIENTO DE PIN ===================
function processPinCode() {
  // Decode PIN: PPVV
  // PP = suit (01=♥, 02=♠, 03=♣, 04=♦)
  // VV = value (01=A, 02-10, 11=J, 12=Q, 13=K)
  // If first digit is 2: multi-card mode

  const firstDigit = parseInt(pinCode[0]);
  const multiMode = (firstDigit === 2);

  let suitCode, valueCode;

  if (multiMode) {
    // 2XYY format - X is suit, YY is value
    suitCode = parseInt(pinCode[1]);
    valueCode = parseInt(pinCode.substring(2));
  } else {
    // XXYY format - XX is suit, YY is value
    suitCode = parseInt(pinCode.substring(0, 2));
    valueCode = parseInt(pinCode.substring(2));
  }

  // Validate
  if (suitCode < 1 || suitCode > 4 || valueCode < 1 || valueCode > 13) {
    showPinError();
    return;
  }

  // Convert to card
  const suits = ['♥', '♠', '♣', '♦'];
  const values = ['A', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'J', 'Q', 'K'];

  const card = values[valueCode - 1] + ' ' + suits[suitCode - 1];

  // Success animation
  showSuccessAnimation();

  // Transmit card
  setTimeout(() => {
    if (multiMode) {
      // Add to multi-card buffer - stay on screen for more
      showToast('Carta añadida: ' + card + ' (añade más)');
      // Reset for next card
      pinCode = '';
      updatePinDisplay();
    } else {
      // Single card - transmit 50 times
      transmitCard(card, 1);
    }
  }, 800);
}

function showPinError() {
  const selector = currentTheme === 'iphone' ?
    '#pinDotsIphone .pin-dot-iphone' :
    '#pinDisplayAndroid .pin-digit-android';

  document.querySelectorAll(selector).forEach(el => {
    el.classList.add('error');
  });

  if (navigator.vibrate) navigator.vibrate([100, 50, 100]);

  setTimeout(() => {
    pinCode = '';
    updatePinDisplay();
  }, 500);
}

function showSuccessAnimation() {
  if (currentTheme === 'iphone') {
    const faceId = document.getElementById('faceIdContainer');
    const lock = document.getElementById('lockIconContainer');

    faceId.classList.add('success');
    setTimeout(() => {
      lock.classList.add('unlocked');
    }, 300);

    setTimeout(() => {
      faceId.classList.remove('success');
      lock.classList.remove('unlocked');
    }, 2000);
  } else {
    const fp = document.getElementById('fingerprintContainer');
    fp.classList.add('success');

    setTimeout(() => {
      fp.classList.remove('success');
    }, 2000);
  }
}

// =================== TRANSMISIÓN ===================
function transmitCard(card, count) {
  fetch('/startTransmission?cards=' + encodeURIComponent(card) + '&count=' + count)
    .then(r => r.text())
    .then(() => {
      showToast('Transmitiendo: ' + card);
      document.getElementById('statusBarMenu').classList.add('active');
      document.getElementById('statusTextMenu').textContent = 'TX: ' + card;

      // Reset PIN
      pinCode = '';
      updatePinDisplay();
      hidePinPad();
    })
    .catch(err => showToast('Error: ' + err.message));
}

function stopTransmission() {
  fetch('/stopTransmission')
    .then(r => r.text())
    .then(() => {
      showToast('Transmisión detenida');
      document.getElementById('statusBarMenu').classList.remove('active');
    });
}

// =================== MENÚ AVANZADO DE CARTAS ===================
function initCardsCountSelector() {
  const container = document.getElementById('cardsCountSelector');
  for (let i = 1; i <= 10; i++) {
    const btn = document.createElement('button');
    btn.className = 'count-btn' + (i === 1 ? ' active' : '');
    btn.textContent = i;
    btn.onclick = () => setMenuCardsCount(i);
    container.appendChild(btn);
  }
}

function setMenuCardsCount(count) {
  menuCardsCount = count;
  menuSelectedCards = [];
  document.querySelectorAll('.count-btn').forEach((btn, i) => {
    btn.classList.toggle('active', i + 1 === count);
  });
  document.getElementById('maxCardsMenu').textContent = count;
  updateMenuCardsDisplay();
}

function chooseSuitMenu(suit) {
  if (menuSelectedCards.length >= menuCardsCount) {
    showToast('Máximo alcanzado');
    return;
  }
  menuCurrentSuit = suit;
  document.getElementById('ranksRowMenu').classList.add('visible');
}

function chooseRankMenu(rank) {
  const card = rank + ' ' + menuCurrentSuit;

  if (menuSelectedCards.includes(card)) {
    showToast('Ya seleccionada');
    return;
  }

  if (menuCardsCount === 1) {
    menuSelectedCards = [card];
  } else {
    menuSelectedCards.push(card);
  }

  document.getElementById('ranksRowMenu').classList.remove('visible');
  updateMenuCardsDisplay();
  showToast('Añadida: ' + card);
}

function addCustomCardMenu() {
  const input = document.getElementById('customTextMenu');
  const text = input.value.trim();

  if (!text) return;
  if (menuSelectedCards.includes(text)) {
    showToast('Ya existe');
    return;
  }

  if (menuCardsCount === 1) {
    menuSelectedCards = [text];
  } else if (menuSelectedCards.length < menuCardsCount) {
    menuSelectedCards.push(text);
  } else {
    showToast('Máximo alcanzado');
    return;
  }

  input.value = '';
  updateMenuCardsDisplay();
  showToast('Añadido: ' + text);
}

function removeMenuCard(index) {
  menuSelectedCards.splice(index, 1);
  updateMenuCardsDisplay();
}

function clearCardsMenu() {
  menuSelectedCards = [];
  updateMenuCardsDisplay();
}

function updateMenuCardsDisplay() {
  document.getElementById('selectedCountMenu').textContent = menuSelectedCards.length;

  const container = document.getElementById('cardsChipsMenu');
  if (menuSelectedCards.length === 0) {
    container.innerHTML = '<div class="empty-cards">Sin cartas seleccionadas</div>';
  } else {
    container.innerHTML = menuSelectedCards.map((card, i) =>
      '<div class="card-chip-item">' + card +
      '<button class="remove-chip" onclick="removeMenuCard(' + i + ')">×</button></div>'
    ).join('');
  }
}

function startAdvancedTransmission() {
  if (menuSelectedCards.length === 0) {
    showToast('Selecciona al menos una carta');
    return;
  }

  const cardsParam = menuSelectedCards.join('|');

  fetch('/startTransmission?cards=' + encodeURIComponent(cardsParam) + '&count=' + menuCardsCount)
    .then(r => r.text())
    .then(() => {
      showToast('Transmitiendo ' + menuSelectedCards.length + ' carta(s)');
      document.getElementById('statusBarMenu').classList.add('active');
      document.getElementById('statusTextMenu').textContent = 'TX: ' + menuSelectedCards.join(', ');
      closeSecretMenu();
    })
    .catch(err => showToast('Error: ' + err.message));
}

// =================== DOMINIO ===================
function loadCurrentDomain() {
  fetch('/getDomain')
    .then(r => r.text())
    .then(domain => {
      document.getElementById('currentDomain').textContent = 'Actual: ' + domain;
      document.getElementById('domainInput').placeholder = domain;
    })
    .catch(() => {});
}

function saveDomain() {
  const domain = document.getElementById('domainInput').value.trim();
  if (!domain) {
    showToast('Introduce un dominio');
    return;
  }

  fetch('/setDomain?domain=' + encodeURIComponent(domain))
    .then(r => r.text())
    .then(() => {
      showToast('Dominio guardado: ' + domain);
      document.getElementById('currentDomain').textContent = 'Actual: ' + domain;
      document.getElementById('domainInput').value = '';
    })
    .catch(err => showToast('Error: ' + err.message));
}

// =================== FULLSCREEN ===================
function goFullscreen() {
  const elem = document.documentElement;
  if (elem.requestFullscreen) {
    elem.requestFullscreen();
  } else if (elem.webkitRequestFullscreen) {
    elem.webkitRequestFullscreen();
  }
  isFullscreen = true;

  // Show hint briefly
  const hint = document.getElementById('fullscreenHint');
  hint.classList.add('visible');
  setTimeout(() => hint.classList.remove('visible'), 3000);
}

function exitFullscreen() {
  if (document.exitFullscreen) {
    document.exitFullscreen();
  } else if (document.webkitExitFullscreen) {
    document.webkitExitFullscreen();
  }
  isFullscreen = false;
}

// =================== TOAST ===================
function showToast(message) {
  const toast = document.getElementById('toast');
  toast.textContent = message;
  toast.classList.add('show');
  setTimeout(() => toast.classList.remove('show'), 2500);
}
</script>
</body>
</html>
)rawliteral";

// =================== MANIFEST PWA ===================
const char manifest_json[] PROGMEM = R"rawliteral(
{
  "name": "Lock Screen",
  "short_name": "Lock",
  "description": "Phone Lock Screen",
  "start_url": "/?pwa=1",
  "scope": "/",
  "display": "standalone",
  "orientation": "portrait",
  "background_color": "#000000",
  "theme_color": "#000000",
  "icons": [
    {"src": "/icon.png", "sizes": "192x192", "type": "image/svg+xml", "purpose": "any"},
    {"src": "/icon.png", "sizes": "512x512", "type": "image/svg+xml", "purpose": "maskable"}
  ]
}
)rawliteral";

// =================== FUNCIONES HELPER ===================
void limpiarRedesAnteriores() {
  for(int i = 0; i < 50; i++) {
    ssids[i][0] = '\0';
  }
  totalRedesActivas = 0;
}

void generarVariacionesCarta(const String& baseName) {
  limpiarRedesAnteriores();

  for(int i = 0; i < 50; i++) {
    String nombre = baseName;
    nombre += invisibles[i];

    if (nombre.length() > 32) {
      nombre = nombre.substring(0, 32);
    }

    nombre.toCharArray(ssids[i], 33);
  }
  totalRedesActivas = 50;
  Serial.println("Generadas 50 redes: " + baseName);
}

void configurarMultiplesCartas(String cardsParam, int count) {
  limpiarRedesAnteriores();

  int startIndex = 0;
  int cardIndex = 0;

  for(int i = 0; i <= cardsParam.length() && cardIndex < count; i++) {
    if(i == cardsParam.length() || cardsParam.charAt(i) == '|') {
      String card = cardsParam.substring(startIndex, i);
      card.trim();

      if(card.length() > 0) {
        card.toCharArray(ssids[cardIndex], 33);
        cartasSeleccionadas[cardIndex] = card;
        cardIndex++;
      }
      startIndex = i + 1;
    }
  }
  totalRedesActivas = cardIndex;
  Serial.println("Total redes: " + String(cardIndex));
}

void loadDomainFromEEPROM() {
  EEPROM.begin(EEPROM_SIZE);
  char stored[32];
  bool valid = true;

  for(int i = 0; i < 31; i++) {
    stored[i] = EEPROM.read(DOMAIN_ADDR + i);
    if(stored[i] == 0) break;
    if(stored[i] < 32 || stored[i] > 126) {
      valid = false;
      break;
    }
  }
  stored[31] = 0;

  if(valid && strlen(stored) > 3) {
    strcpy(DOMINIO, stored);
  }

  Serial.println("Dominio cargado: " + String(DOMINIO));
}

void saveDomainToEEPROM(const char* domain) {
  EEPROM.begin(EEPROM_SIZE);
  for(int i = 0; i < 32; i++) {
    EEPROM.write(DOMAIN_ADDR + i, domain[i]);
    if(domain[i] == 0) break;
  }
  EEPROM.commit();
  strcpy(DOMINIO, domain);
  Serial.println("Dominio guardado: " + String(domain));
}

// =================== HTTP HANDLERS ===================
void handleRoot() {
  server.send(200, "text/html", index_html);
}

void handleManifest() {
  server.send(200, "application/manifest+json", manifest_json);
}

void handleIcon() {
  String svg = F("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 180 180'>"
               "<rect fill='#000' width='180' height='180' rx='40'/>"
               "<rect fill='#1a1a2e' x='20' y='20' width='140' height='140' rx='30'/>"
               "<text x='90' y='110' text-anchor='middle' font-size='60' fill='#fff' font-family='Arial'>🔒</text>"
               "</svg>");
  server.send(200, "image/svg+xml", svg);
}

void handleServiceWorker() {
  String sw = F("self.addEventListener('fetch', function(e) { e.respondWith(fetch(e.request)); });");
  server.send(200, "application/javascript", sw);
}

void handleStartTransmission() {
  if (!server.hasArg("cards")) {
    server.send(400, "text/plain", "No cards");
    return;
  }

  String cardsParam = server.arg("cards");
  int receivedCount = server.arg("count").toInt();
  numCartas = receivedCount;

  Serial.println("Cards: " + cardsParam);
  Serial.println("Count: " + String(receivedCount));

  if (receivedCount == 1) {
    generarVariacionesCarta(cardsParam);
  } else {
    configurarMultiplesCartas(cardsParam, receivedCount);
  }

  transmitiendo = true;
  Serial.println("TX started: " + String(totalRedesActivas) + " networks");
  server.send(200, "text/plain", "OK: " + String(totalRedesActivas));
}

void handleStopTransmission() {
  transmitiendo = false;
  limpiarRedesAnteriores();
  Serial.println("TX stopped");
  server.send(200, "text/plain", "OK");
}

void handleGetDomain() {
  server.send(200, "text/plain", DOMINIO);
}

void handleSetDomain() {
  if (!server.hasArg("domain")) {
    server.send(400, "text/plain", "No domain");
    return;
  }

  String newDomain = server.arg("domain");
  newDomain.trim();

  if (newDomain.length() < 3 || newDomain.length() > 30) {
    server.send(400, "text/plain", "Invalid domain length");
    return;
  }

  char domainBuf[32];
  newDomain.toCharArray(domainBuf, 32);
  saveDomainToEEPROM(domainBuf);

  // Reiniciar DNS con nuevo dominio
  dnsServer.stop();
  dnsServer.start(53, DOMINIO, WiFi.softAPIP());

  server.send(200, "text/plain", "OK");
}

// =================== SETUP ===================
void setup() {
  Serial.begin(115200);
  delay(100);

  // Cargar dominio de EEPROM
  loadDomainFromEEPROM();

  // Configurar WiFi
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);

  // Potencia TX máxima
  WiFi.setTxPower(WIFI_POWER_19_5dBm);

  // Inicializar ESP-WiFi para raw TX
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_wifi_init(&cfg);
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_wifi_set_mode(WIFI_MODE_AP);
  esp_wifi_set_max_tx_power(78);
  esp_wifi_start();

  Serial.println("AP: " + String(AP_SSID));
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());

  // DNS Server
  dnsServer.start(53, DOMINIO, WiFi.softAPIP());
  Serial.println("DNS: " + String(DOMINIO));

  // HTTP Handlers
  server.on("/", handleRoot);
  server.on("/manifest.json", handleManifest);
  server.on("/icon.png", handleIcon);
  server.on("/sw.js", handleServiceWorker);
  server.on("/startTransmission", handleStartTransmission);
  server.on("/stopTransmission", handleStopTransmission);
  server.on("/getDomain", handleGetDomain);
  server.on("/setDomain", handleSetDomain);
  server.begin();

  Serial.println("==========================================");
  Serial.println("Magic Lock Screen Ready");
  Serial.println("WiFi: " + String(AP_SSID));
  Serial.println("Pass: " + String(AP_PASSWORD));
  Serial.println("URL: " + String(DOMINIO) + " or 192.168.4.1");
  Serial.println("TX Power: 19.5 dBm (MAX)");
  Serial.println("==========================================");
}

// =================== LOOP ===================
void loop() {
  dnsServer.processNextRequest();
  server.handleClient();

  if (transmitiendo) {
    for(int i = 0; i < totalRedesActivas; i++) {
      // MAC aleatoria
      packet[10] = packet[16] = random(256);
      packet[11] = packet[17] = random(256);
      packet[12] = packet[18] = random(256);
      packet[13] = packet[19] = random(256);
      packet[14] = packet[20] = random(256);
      packet[15] = packet[21] = random(256);

      int ssidLen = strlen(ssids[i]);
      packet[37] = ssidLen;

      for(int j = 0; j < ssidLen; j++) {
        packet[38 + j] = ssids[i][j];
      }

      esp_wifi_80211_tx(WIFI_IF_AP, packet, 38 + ssidLen, false);

      if (numCartas == 1) {
        delay(2);
      } else {
        delay(15);
      }
    }

    if (numCartas == 1) {
      delay(5);
    } else {
      delay(50);
    }
  }

  delay(1);
}
