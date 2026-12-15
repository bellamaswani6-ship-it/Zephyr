#ifndef SIM_LOG_H
#define SIM_LOG_H
#include <stdarg.h>
#include <stdio.h>
#define LOG_LEVEL_INF 3
void sim_log(const char *lvl, const char *mod, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#define LOG_MODULE_REGISTER(name, lvl) static const char *const sim_mod __attribute__((unused)) = #name
#define LOG_ERR(...) sim_log("ERR", sim_mod, __VA_ARGS__)
#define LOG_WRN(...) sim_log("WRN", sim_mod, __VA_ARGS__)
#define LOG_INF(...) sim_log("INF", sim_mod, __VA_ARGS__)
#define LOG_DBG(...) do { if (0) sim_log("DBG", sim_mod, __VA_ARGS__); } while (0)
#endif
