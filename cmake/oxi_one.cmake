find_program(OXI_ONE_PYTHON NAMES python3 python)
# Cached so the functions below also see them in projects that add the SDK with add_subdirectory().
set(OXI_ONE_TOOLS_DIR ${CMAKE_CURRENT_LIST_DIR}/../tools CACHE INTERNAL "")
set(OXI_ONE_UPLOAD_TOOL ${OXI_ONE_TOOLS_DIR}/oxi_one_upload.py CACHE INTERNAL "")
set(OXI_ONE_EXAMPLES_DIR ${CMAKE_CURRENT_LIST_DIR}/../examples CACHE INTERNAL "")

# oxi_one_add_firmware(<name> <sources>... [USB_NAME "<text>"])
#
# Builds <name>.elf linked for the OXI ONE bootloader, plus <name>.bin (what the
# bootloader flashes), <name>.hex (for SWD probes) and <name>.syx (update file).
# Adds a <name>-upload target that sends it to an OXI ONE in bootloader mode.
#
# USB_NAME sets the USB product string the firmware shows to the host (e.g.
# in a MIDI port picker); without it, every firmware shows up as "OXI ONE Custom"
# (bsp/src/usb_name.c). It generates a tiny source file that defines the
# weak default symbol strongly, which the linker then picks over the BSP's.
function(oxi_one_add_firmware name)
    cmake_parse_arguments(OXI_ONE_FW "" "USB_NAME" "" ${ARGN})
    add_executable(${name} ${OXI_ONE_FW_UNPARSED_ARGUMENTS})
    if(DEFINED OXI_ONE_FW_USB_NAME)
        set(usb_name_src ${CMAKE_CURRENT_BINARY_DIR}/${name}_usb_name.c)
        file(WRITE ${usb_name_src} "const char *const oxi_one_usb_product = \"${OXI_ONE_FW_USB_NAME}\";\n")
        target_sources(${name} PRIVATE ${usb_name_src})
    endif()
    set_target_properties(${name} PROPERTIES SUFFIX .elf)
    target_link_libraries(${name} PRIVATE oxi_one_bsp)
    target_link_options(${name} PRIVATE
        -T${OXI_ONE_LINKER_SCRIPT}
        -Wl,-Map=$<TARGET_FILE_DIR:${name}>/${name}.map
        -Wl,--print-memory-usage
        # Force an early search for _sbrk, so the linker pulls the BSP's bounded
        # one (bsp/src/sbrk.c) out of liboxi_one_bsp.a instead of the unbounded one
        # in libnosys.a: libnosys is only reached by the implicit link line
        # after oxi_one_bsp, and by then the linker has already passed over
        # oxi_one_bsp.a once without knowing _sbrk would be needed.
        -Wl,-u,_sbrk
    )
    set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${OXI_ONE_LINKER_SCRIPT})

    set(out $<TARGET_FILE_DIR:${name}>/${name})
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${name}> ${out}.bin
        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${name}> ${out}.hex
        VERBATIM
    )

    if(OXI_ONE_PYTHON)
        add_custom_command(TARGET ${name} POST_BUILD
            COMMAND ${OXI_ONE_PYTHON} ${OXI_ONE_UPLOAD_TOOL} syx ${out}.bin -o ${out}.syx
            VERBATIM
        )
        add_custom_target(${name}-upload
            COMMAND ${OXI_ONE_PYTHON} ${OXI_ONE_UPLOAD_TOOL} upload ${out}.bin
            DEPENDS ${name}
            USES_TERMINAL
            VERBATIM
        )
    endif()
endfunction()

# oxi_one_add_ble_updater(<name> <app>)
#
# Builds <name>, a firmware for the main processor that installs <app> on the
# Bluetooth chip and shows the result. <app> is the nRF52832 application as
# .hex, .bin (starting at 0x26000) or OXI .syx Bluetooth update file. Install
# <name> like any firmware; afterwards press Shift and install your own.
function(oxi_one_add_ble_updater name app)
    if(NOT OXI_ONE_PYTHON)
        message(FATAL_ERROR "oxi_one_add_ble_updater needs Python 3")
    endif()
    get_filename_component(app ${app} ABSOLUTE)
    set(image ${CMAKE_CURRENT_BINARY_DIR}/${name}_ble_image.bin)
    set(asm ${CMAKE_CURRENT_BINARY_DIR}/${name}_ble_image.S)

    add_custom_command(OUTPUT ${image}
        COMMAND ${OXI_ONE_PYTHON} ${OXI_ONE_TOOLS_DIR}/oxi_one_ble_image.py ${app} -o ${image}
        DEPENDS ${app} ${OXI_ONE_TOOLS_DIR}/oxi_one_ble_image.py
        VERBATIM
    )
    file(WRITE ${asm}
        ".section .rodata.ble_image, \"a\"\n"
        ".global ble_image\n.global ble_image_end\n.balign 4\n"
        "ble_image:\n.incbin \"${image}\"\nble_image_end:\n"
    )
    set_source_files_properties(${asm} PROPERTIES OBJECT_DEPENDS ${image})

    oxi_one_add_firmware(${name} ${OXI_ONE_TOOLS_DIR}/ble_updater/main.c ${asm})
    target_include_directories(${name} PRIVATE ${OXI_ONE_EXAMPLES_DIR}/common)
endfunction()
