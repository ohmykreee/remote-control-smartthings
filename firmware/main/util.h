/** Small helpers shared by the protocol parser and UI. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Copy a UTF-8 string, never splitting a multi-byte sequence. */
void utf8_copy(char *dst, size_t dst_size, const char *src);

/** Append to a UTF-8 string with the same guarantee. */
void utf8_append(char *dst, size_t dst_size, const char *src);

/** Extract `"key":"value"` from a flat JSON string without parsing it. */
bool json_extract_string(const char *json, const char *key, char *out, size_t out_size);

/** Milliseconds since boot. */
int64_t now_ms(void);
