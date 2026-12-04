#ifndef VRES13_INSTANCE_PROVIDER_H
#define VRES13_INSTANCE_PROVIDER_H

#include <stddef.h>
#include <stdint.h>

#define VRES13_INSTANCE_ENTROPY_SIZE 8U

enum vres13_instance_provider_status {
	VRES13_INSTANCE_PROVIDER_OK = 0,
	VRES13_INSTANCE_PROVIDER_API_ERROR,
	VRES13_INSTANCE_PROVIDER_ZERO,
	VRES13_INSTANCE_PROVIDER_INVALID,
};

typedef int (*vres13_instance_entropy_get_fn)(void *context, uint8_t *bytes,
					       size_t length);

struct vres13_instance_provider_ops {
	void *context;
	vres13_instance_entropy_get_fn get;
};

struct vres13_instance_provider_result {
	enum vres13_instance_provider_status status;
	int api_result;
	uint64_t instance_id;
};

struct vres13_instance_provider_result vres13_instance_provider_request(
	const struct vres13_instance_provider_ops *ops);

#endif
