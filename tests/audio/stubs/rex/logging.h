#pragma once
#include <cstdio>
#define REXLOG_INFO(fmt, ...) std::printf("[INFO] " fmt "\n", ##__VA_ARGS__)
#define REXLOG_WARN(fmt, ...) std::printf("[WARN] " fmt "\n", ##__VA_ARGS__)
#define REXLOG_ERROR(fmt, ...) std::printf("[ERR ] " fmt "\n", ##__VA_ARGS__)
