#include "vres13_zephyr_rng64.h"

#include <zephyr/random/random.h>

static int zephyr_csrand_get(void *context, uint8_t *bytes, size_t length)
{
	(void)context;
	return sys_csrand_get(bytes, length);
}

struct vres13_instance_provider_result vres13_zephyr_rng64_request(void)
{
	const struct vres13_instance_provider_ops ops = {
		.context = NULL,
		.get = zephyr_csrand_get,
	};

	return vres13_instance_provider_request(&ops);
}
