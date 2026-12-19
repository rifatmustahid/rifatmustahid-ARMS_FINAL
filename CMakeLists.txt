cmake_minimum_required(VERSION 3.10)
project(ARMS_FINAL C)

set(CMAKE_C_STANDARD 11)

add_executable(ARMS_FINAL
    main.c
    gps_tracking.c
    gps_tracking.h
    arms_core.c
    admin_module.c
    portal_module.c
    station_module.c
    warden_module.c
    union_module.c
    ai_module.c
)
