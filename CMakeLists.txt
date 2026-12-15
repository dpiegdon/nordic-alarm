#
# NTW v1 Matter-over-Thread firmware
#

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(matter-ntw)

# Enable GNU STD support.
include(${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/config/nrfconnect/app/enable-gnu-std.cmake)

# Reuse the Matter glue code that ships with the nRF Connect SDK samples
# (stack bring-up, app task queue). The board/LED/button part of it is tied
# to Nordic development kits and is replaced by the code in src/.
set(MATTER_COMMONS_SRC_DIR ${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/src)

target_include_directories(app PRIVATE ${MATTER_COMMONS_SRC_DIR})

target_sources(app PRIVATE
  ${MATTER_COMMONS_SRC_DIR}/app/task_executor.cpp
  ${MATTER_COMMONS_SRC_DIR}/app/matter_init.cpp
  ${MATTER_COMMONS_SRC_DIR}/app/matter_event_handler.cpp
  ${MATTER_COMMONS_SRC_DIR}/clusters/cluster_init.cpp
)
zephyr_linker_sources(SECTIONS ${MATTER_COMMONS_SRC_DIR}/clusters/cluster_init.ld)

if(CONFIG_NCS_SAMPLE_MATTER_WATCHDOG)
  target_sources(app PRIVATE ${MATTER_COMMONS_SRC_DIR}/watchdog/watchdog.cpp)
endif()

if(CONFIG_NCS_SAMPLE_MATTER_SETTINGS_SHELL)
  target_sources(app PRIVATE
    ${MATTER_COMMONS_SRC_DIR}/persistent_storage/persistent_storage_shell.cpp)
endif()

# Data model (ZAP) of the selected board variant
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/data_model.cmake)
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/zap_helpers.cmake)
ncs_get_zap_parent_dir(ZAP_PARENT_DIR)

target_include_directories(app PRIVATE
  src
  ${ZAP_PARENT_DIR}
)

target_sources(app PRIVATE
  src/main.cpp
  src/app_task.cpp
  src/buttons.cpp
  src/buttons/btn_fsm.c
  src/buttons/debounce.c
  src/clock.cpp
  src/identity.cpp
  src/identity_derive.c
  src/labels.cpp
  src/leds.cpp
  src/mode_options.cpp
  src/rssi.cpp
  src/sensor.cpp
  src/tz_fallback.c
  src/zcl_callbacks.cpp
)

if(CONFIG_NTW_DISPLAY)
  target_sources(app PRIVATE
    src/display.cpp
    src/ui/fb.c
    src/ui/font_small.c
    src/ui/seg7.c
    src/ui/text.c
    src/ui/ui.c
    src/ui/ui_qr.c
    src/third_party/qrcodegen/qrcodegen.c
  )
  # Two always-true comparisons in upstream asserts
  set_source_files_properties(src/third_party/qrcodegen/qrcodegen.c
    PROPERTIES COMPILE_OPTIONS "-Wno-type-limits")
endif()

if(CONFIG_NTW_USB)
  target_sources(app PRIVATE src/usb.cpp)
endif()

if(CONFIG_NTW_MOTION)
  target_sources(app PRIVATE
    src/motion.cpp
    src/motion/motion_detect.c
    src/mpu9250.cpp
    src/presence.cpp
    src/display_modes.cpp
  )
endif()

ncs_configure_data_model()
