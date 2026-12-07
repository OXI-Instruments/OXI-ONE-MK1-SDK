/*
 * Default USB product string. oxi_one_add_firmware(<name> ... USB_NAME "<text>")
 * generates a translation unit that defines this symbol strongly, which the
 * linker prefers over this weak definition.
 */
const char *const oxi_one_usb_product __attribute__((weak)) = "OXI ONE Custom";
