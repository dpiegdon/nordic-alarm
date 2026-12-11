/*
 * NTW v1 Matter-over-Thread firmware.
 */

#include "app_task.h"

#include <zephyr/logging/log.h>

#include <cstdlib>

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

int main()
{
	CHIP_ERROR err = Ntw::AppTask::Run();

	LOG_ERR("Exited with code %" CHIP_ERROR_FORMAT, err.Format());
	return err == CHIP_NO_ERROR ? EXIT_SUCCESS : EXIT_FAILURE;
}
