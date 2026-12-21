// Copy this file to secrets.h (same folder) and fill in your own values.
// secrets.h is listed in .gitignore and must never be committed.
#pragma once

// ---------------- WiFi ----------------
#define WIFI_SSID     "your-wifi-ssid"
#define WIFI_PASSWORD "your-wifi-password"

// ---------------- Twilio WhatsApp ----------------
#define TWILIO_ACCOUNT_SID   "ACxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
#define TWILIO_AUTH_TOKEN    "your-twilio-auth-token"
#define TWILIO_WHATSAPP_FROM "whatsapp:+14155238886"   // Twilio sandbox number
#define TWILIO_WHATSAPP_TO   "whatsapp:+<countrycode><number>"

// ---------------- Telegram ----------------
#define TELEGRAM_BOT_TOKEN "123456789:your-telegram-bot-token"
#define TELEGRAM_CHAT_ID   "your-chat-id"
