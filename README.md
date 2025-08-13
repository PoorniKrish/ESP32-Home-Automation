### ESP32 Smart Device with Deep Sleep and Web Control 💡

This project provides a comprehensive solution for controlling a two-channel smart device (an LED and a relay) using an ESP32. It features a responsive web interface for control, an automatic time-based schedule, and an intelligent deep sleep mode for maximizing energy efficiency.

***

### Key Features

* *Dual-Mode WiFi (AP & STA)*: The ESP32 operates in both Access Point (AP) and Station (STA) modes simultaneously. This allows you to connect the device to your home WiFi network (STA) for remote access while also providing a direct, local network (AP) for easy initial setup or in areas without a router.
* *Web-Based Control Panel*: A simple, mobile-friendly web interface is hosted directly on the ESP32. You can access it from any browser to:
    * Manually turn the LED and Relay *ON* or *OFF*.
    * Set timed durations for each device.
    * View the current status of each output (ON/OFF) and its active mode (MANUAL, TIMER, or AUTO).
* *NTP-Synced Time & Scheduling*: The device automatically syncs with an NTP server to get accurate time. It uses this time to run a predefined automatic schedule, turning the devices ON and OFF at specific hours and minutes.
* *Intelligent Deep Sleep*: This is the core power-saving feature. The device is configured to enter a low-power deep sleep mode during a specific time window. This function is designed with a critical priority rule:
    * *User actions always take precedence.* Any manual control or timer setting will prevent the device from entering deep sleep.
    * Once all user-initiated tasks are complete, the device will revert to its automatic schedule and, if the time is right, enter deep sleep to save power.

***

### Configuration

Before uploading the code, you must update the configuration constants at the beginning of the sketch:

* *WiFi Credentials*: Set your WiFi network's SSID and password for both STA and AP modes.
* *GPIO Pins*: Define the pin numbers for your LED and RELAY connections.
* *Time Schedules*: Configure the SCHED_ON and SCHED_OFF times for the automatic schedule.
* *Deep Sleep Window*: Define the SLEEP_START and SLEEP_END times during which the device should enter deep sleep.
