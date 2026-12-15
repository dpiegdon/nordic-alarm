/*
 * USB device (optional, CONFIG_NTW_USB).
 *
 * The board shows up on a host with its short ID as product name and, while
 * it is unpaired, its Matter manual pairing code as serial number, so the
 * code of a board without a display can be read with "lsusb -v". A paired
 * board reports its serial number instead.
 *
 * Functions such as a serial port come from the USB classes enabled in the
 * build (see debug/).
 */

#pragma once

namespace Ntw::Usb
{

/** Start the USB device. The strings are copied. */
void Init(const char *product, const char *serial);

} /* namespace Ntw::Usb */
