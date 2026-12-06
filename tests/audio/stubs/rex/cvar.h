#pragma once
#include <cstdint>
#define REXCVAR_DECLARE(type, name) extern type name##_value
#define REXCVAR_DEFINE_BOOL(name, def, cat, desc) bool name##_value = def
#define REXCVAR_DEFINE_INT32(name, def, cat, desc) int32_t name##_value = def
#define REXCVAR_GET(name) (name##_value)
