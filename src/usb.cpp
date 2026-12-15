/*
 * USB device, see usb.h.
 */

#include "usb.h"

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/usb/usbd.h>

#include <string.h>

LOG_MODULE_REGISTER(ntw_usb, CONFIG_LOG_DEFAULT_LEVEL);

namespace
{

/* pid.codes test ID: fine on a desk, not for a product. */
constexpr uint16_t kVendorId = 0x1209;
constexpr uint16_t kProductId = 0x0001;
constexpr uint8_t kMaxPower = 50; /* in 2 mA: the board draws well below 100 mA */

/* Longest string: a serial number of 16 hex digits. */
constexpr size_t kMaxString = 20;

char sProduct[kMaxString + 1];
char sSerial[kMaxString + 1];

USBD_DEVICE_DEFINE(sUsbd, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), kVendorId, kProductId);

USBD_DESC_LANG_DEFINE(sLang);
USBD_DESC_MANUFACTURER_DEFINE(sManufacturer, "dpiegdon");
USBD_DESC_CONFIG_DEFINE(sConfigName, "NTW");
USBD_CONFIGURATION_DEFINE(sConfig, 0, kMaxPower, &sConfigName);

/* Like USBD_DESC_STRING_DEFINE, but with a text that is set at run time. */
#define NTW_USB_STRING(name, buffer, usage)                                                                           \
	struct usbd_desc_node name = {                                                                                \
		.str = { .utype = usage, .ascii7 = true },                                                            \
		.ptr = buffer,                                                                                        \
		.bLength = 0,                                                                                         \
		.bDescriptorType = USB_DESC_STRING,                                                                   \
	}

NTW_USB_STRING(sProductNode, sProduct, USBD_DUT_STRING_PRODUCT);
NTW_USB_STRING(sSerialNode, sSerial, USBD_DUT_STRING_SERIAL_NUMBER);

void SetString(struct usbd_desc_node &node, char *buffer, const char *text)
{
	size_t length = 0;

	/* The stack sends 7-bit ASCII only. */
	for (; text[length] != '\0' && length < kMaxString; length++) {
		const char c = text[length];

		buffer[length] = (c > 0x1f && c < 0x7f) ? c : '?';
	}
	buffer[length] = '\0';
	node.bLength = static_cast<uint8_t>(2 + 2 * length);
}

int Start()
{
	int err = usbd_add_descriptor(&sUsbd, &sLang);

	if (err == 0) {
		err = usbd_add_descriptor(&sUsbd, &sManufacturer);
	}
	if (err == 0) {
		err = usbd_add_descriptor(&sUsbd, &sProductNode);
	}
	if (err == 0) {
		err = usbd_add_descriptor(&sUsbd, &sSerialNode);
	}
	if (err == 0) {
		err = usbd_add_configuration(&sUsbd, USBD_SPEED_FS, &sConfig);
	}
	if (err == 0) {
		err = usbd_register_all_classes(&sUsbd, USBD_SPEED_FS, 1, nullptr);
	}
	if (err != 0) {
		return err;
	}

	/* A serial port has two interfaces; tell the host to look at the
	 * interface descriptors for the device class. */
	if (IS_ENABLED(CONFIG_USBD_CDC_ACM_CLASS)) {
		usbd_device_set_code_triple(&sUsbd, USBD_SPEED_FS, USB_BCC_MISCELLANEOUS, 0x02, 0x01);
	} else {
		usbd_device_set_code_triple(&sUsbd, USBD_SPEED_FS, 0, 0, 0);
	}

	err = usbd_init(&sUsbd);
	if (err == 0) {
		err = usbd_enable(&sUsbd);
	}
	return err;
}

} /* namespace */

namespace Ntw::Usb
{

void Init(const char *product, const char *serial)
{
	SetString(sProductNode, sProduct, product);
	SetString(sSerialNode, sSerial, serial);

	const int err = Start();

	if (err != 0) {
		LOG_ERR("USB did not start: %d", err);
	}
}

} /* namespace Ntw::Usb */
