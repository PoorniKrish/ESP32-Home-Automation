## ESP32 Dual GPIO Web Server
This project implements a simple ESP32-based web server to control two outputs — an LED (GPIO2) and another device/relay (GPIO4) — via a browser-based interface. It uses the ESP32’s Access Point mode to create its own Wi-Fi network, allowing direct device control without needing an external router.

### Key Features
* Access Point (AP) Wi-Fi: The ESP32 runs in AP mode, broadcasting its own SSID and allowing direct connections from phones, tablets, or computers without extra networking hardware.
* Web-Based Control Panel: The built-in web server serves a simple HTML page with ON/OFF buttons for each GPIO.
Control LED on GPIO2 (active HIGH).
Control device/relay on GPIO4 (active LOW).
Display current ON/OFF state for each pin.

* Responsive Button Interface: Uses minimal CSS styling for clear ON (green) and OFF (gray) buttons, easily accessible from mobile devices.
* Instant Response: HTTP requests directly toggle GPIO states without delays.

### Configuration
Before uploading the code, adjust these settings in the sketch:
* Wi-Fi Credentials: Update ssid and password for the ESP32’s Access Point.
* GPIO Pins: Ensure ledPin02 and ledPin04 match your connected devices.
* Output Logic: Note that GPIO2 uses HIGH for ON, while GPIO4 uses LOW for ON (inverted logic).
Once uploaded, connect to the ESP32’s Wi-Fi network, open its IP address in a browser, and start controlling the devices instantly.
