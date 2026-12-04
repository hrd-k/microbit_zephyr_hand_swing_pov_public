#include "vres13_instance_provider.h"

struct vres13_instance_provider_result vres13_instance_provider_request(
	const struct vres13_instance_provider_ops *ops)
{
	struct vres13_instance_provider_result result = {
		.status = VRES13_INSTANCE_PROVIDER_INVALID,
		.api_result = 0,
		.instance_id = 0U,
	};
	uint8_t bytes[VRES13_INSTANCE_ENTROPY_SIZE];
	uint64_t decoded = 0U;
	size_t i;

	if (ops == NULL || ops->get == NULL) {
		return result;
	}

	/* The provider contract is exactly one request for exactly eight bytes. */
	result.api_result = ops->get(ops->context, bytes, sizeof(bytes));
	if (result.api_result != 0) {
		result.status = VRES13_INSTANCE_PROVIDER_API_ERROR;
		return result;
	}

	/* The wire-to-integer mapping is explicit and host-endian independent. */
	for (i = 0U; i < sizeof(bytes); ++i) {
		decoded = (decoded << 8) | bytes[i];
	}
	if (decoded == 0U) {
		result.status = VRES13_INSTANCE_PROVIDER_ZERO;
		return result;
	}

	result.status = VRES13_INSTANCE_PROVIDER_OK;
	result.instance_id = decoded;
	return result;
}
