import requests
from datetime import datetime
from twilio.rest import Client

# --- 1. TWILIO CONFIGURATION ---
TWILIO_SID = 'AC549fda05c76edef947b655089c87f032'
TWILIO_AUTH_TOKEN = 'ae0685794f9354a44498406f5690f4a7'
TWILIO_WHATSAPP_NUMBER = 'whatsapp:+14155238886' 
MY_PHONE_NUMBER = 'whatsapp:+917439322589'

# --- 2. LOCATION CONFIGURATION ---
DEMO_MODE = True 

# Exact coordinates for your demo
DEMO_LAT = 22.95299    
DEMO_LON = 88.37650
DEMO_CITY = "Adisaptagram"
DEMO_REGION = "West Bengal"

def get_location():
    """
    Returns exact hardcoded coordinates for demos, or falls back to IP estimation.
    """
    if DEMO_MODE:
        return DEMO_LAT, DEMO_LON, DEMO_CITY, DEMO_REGION
        
    try:
        response = requests.get('https://ipinfo.io/json', timeout=5)
        data = response.json()
        lat, lon = data.get('loc', '0.0,0.0').split(',')
        city = data.get('city', 'Unknown City')
        region = data.get('region', 'Unknown Region')
        return float(lat), float(lon), city, region
    except Exception as e:
        print(f"Failed to fetch location: {e}")
        return 0.0, 0.0, "Unknown", "Unknown"

# --- 3. NOTIFICATION TRIGGER ---
def trigger_crash_notification(crash_packet):
    print("\nFetching location for emergency alert...")
    lat, lon, city, region = get_location()
    
    # Correct, clickable Google Maps URL format
    maps_link = f"https://www.google.com/maps?q={lat},{lon}"
    
    intensity = crash_packet.get('intensity_g', 0.0)
    tumble = crash_packet.get('tumble_deg', 0.0)
    is_tumble = crash_packet.get('is_tumble', False)
    
    timestamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    impact_type = "Rollover / Severe Tumble" if is_tumble else "Severe Linear Impact"
    
    msg_body = (
        f"🚨 *EMERGENCY: CRASH DETECTED* 🚨\n\n"
        f"A vehicle crash has been detected by the IoT monitoring system.\n\n"
        f"📊 *CRASH DATA*\n"
        f"• *Time:* {timestamp}\n"
        f"• *Type:* {impact_type}\n"
        f"• *Impact Force:* {intensity:.2f}g\n"
        f"• *Rotation Rate:* {tumble:.2f}°/s\n\n"
        f"📍 *LOCATION INFO*\n"
        f"• *Area:* {city}, {region}\n"
        f"• *Maps Link:* {maps_link}\n\n"
        f"Please attempt to contact the driver immediately."
    )
    
    print("Sending WhatsApp alert via Twilio...")
    try:
        client = Client(TWILIO_SID, TWILIO_AUTH_TOKEN)
        message = client.messages.create(
            from_=TWILIO_WHATSAPP_NUMBER,
            body=msg_body,
            to=MY_PHONE_NUMBER
        )
        print(f"✅ Alert sent successfully! (Message SID: {message.sid})")
    except Exception as e:
        print(f"❌ Twilio Error: {e}")