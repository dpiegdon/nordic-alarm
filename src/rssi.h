/*
 * Thread signal strength for the controller.
 *
 * Matter has no attribute for "how well does this Thread device hear the
 * network" that controllers show; they do show the RSSI of the Wi-Fi
 * diagnostics cluster. So the root endpoint carries that cluster with the
 * Thread RSSI in it (and nothing else: the other attributes are null).
 */

#pragma once

namespace Ntw::Rssi
{

/** Before the server starts: installs the diagnostics provider. */
void PreServerInit();

/** After the server started: begins the periodic measurement. */
void PostServerInit();

} /* namespace Ntw::Rssi */
