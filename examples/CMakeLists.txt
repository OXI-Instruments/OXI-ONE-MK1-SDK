oxi_one_add_firmware(hello hello/main.c)

oxi_one_add_firmware(pads pads/main.c)

oxi_one_add_firmware(display display/main.c)
target_include_directories(display PRIVATE common)

oxi_one_add_firmware(midi midi/main.c)
target_include_directories(midi PRIVATE common)

oxi_one_add_firmware(storage storage/main.c)

oxi_one_add_firmware(cv_keyboard cv_keyboard/main.c)
target_include_directories(cv_keyboard PRIVATE common)

oxi_one_add_firmware(clock clock/main.c)
target_include_directories(clock PRIVATE common)

oxi_one_add_firmware(ble_midi ble_midi/main.c ble_midi/ble_midi.c)
target_include_directories(ble_midi PRIVATE common)

# The Bluetooth chip's side of ble_midi needs Nordic's nRF5 SDK 16.0.0 and
# GNU make, see ble_midi/README.md. Without the SDK only the main-processor
# part is built.
set(NRF5_SDK_ROOT "" CACHE PATH "nRF5 SDK 16.0.0, for the ble_midi example")
if(NRF5_SDK_ROOT)
    set(nrf_out ${CMAKE_CURRENT_BINARY_DIR}/ble_midi_nrf)
    file(GLOB nrf_sources ${CMAKE_CURRENT_SOURCE_DIR}/ble_midi/nrf/*)
    add_custom_command(OUTPUT ${nrf_out}/ble_midi_nrf.hex
        COMMAND make -C ${CMAKE_CURRENT_SOURCE_DIR}/ble_midi/nrf SDK_ROOT=${NRF5_SDK_ROOT} OUTPUT_DIRECTORY=${nrf_out}
        DEPENDS ${nrf_sources}
        VERBATIM
    )
    oxi_one_add_ble_updater(ble_midi_nrf ${nrf_out}/ble_midi_nrf.hex)
endif()
