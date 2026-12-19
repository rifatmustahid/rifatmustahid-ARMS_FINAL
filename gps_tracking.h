
#ifndef GPS_TRACKING_H
#define GPS_TRACKING_H

/*
 * ARMS ESP32 GPS Tracking Module
 *
 * Windows USB serial connection
 * Default port: COM7
 * Baud rate: 115200
 *
 * Supported ESP32 messages:
 *
 * DEVICE:ESP32-A1B2C3D4E5F6
 * GPS:latitude,longitude
 * DATA:latitude,longitude,speed,satellites
 * DATA:latitude,longitude,speed,satellites,hdop
 * SATELLITES:number
 * SPEED_KMPH:number
 * NOFIX
 *
 * Press Q to stop live tracking.
 */

/*
 * Tracking starts only after DEVICE: matches the ESP32 assigned to the
 * registered rickshaw. Returns 1 when Q was pressed, or 0 on an error or
 * rejected device.
 */
int trackRickshaw(const char *rickshawNumber);

#endif
