# Auto Rickshaw Management System (ARMS)

SE 133 · Software Development Capstone Project · Group 01, Section 46 C2  
Daffodil International University · Fall 2026

A driver needs to take a passenger outside the vehicle's registered zone. In ARMS, the driver can request a permit and a warden can check it at the next checkpoint. The same vehicle record connects the driver to charging sessions, bills and fines.

## Run the desktop program

1. On Windows, open ARMS_FINAL.cbp in Code::Blocks with MinGW GCC installed.
2. Select **Build and run** (F9). The program starts in a console.
3. Use the admin panel to set up the demonstration with sample records. The program stores its data locally. Use fictional details and keep database files out of Git.

For a CMake build, run these commands in the project directory with MinGW on your PATH.

    cmake -S . -B build -G "MinGW Makefiles"
    cmake --build build
    .\build\ARMS_FINAL.exe

## Demonstration

Register a vehicle, then use the owner or driver portal to request access to another zone. Check the vehicle at that checkpoint while the request is pending. Approve the request through the union menu and repeat the check for the same vehicle and zone.

## Optional features

- For live GPS tracking, open ARMS_ESP32_GPS_Buzzer.ino in Arduino IDE. Let the IDE create the matching sketch folder if prompted. Check the pin assignments in the sketch before connecting the ESP32.
- The AI menu uses a local Ollama server. See ai_module.c for the model and endpoint.

This is a classroom project. The initial login settings are included in the source for demonstration purposes.
