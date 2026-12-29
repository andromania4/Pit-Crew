#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pitcrew.h"

static void print_state(void)
{
    Stats stats;
    Driver drivers[MAX_DRIVERS];
    Ride active[128];
    Ride history[128];
    ActivityLog logs[MAX_ACTIVITY_LOGS];
    int driver_count;
    int active_count;
    int history_count;
    int log_count;

    sim_get_stats(&stats);
    driver_count = sim_get_drivers(drivers, MAX_DRIVERS);
    active_count = sim_get_active(active, 128);
    history_count = sim_get_history(history, 128);
    log_count = sim_get_logs(logs, MAX_ACTIVITY_LOGS);

    printf("{\"stats\":{\"tick\":%d,\"arrivals\":%d,\"assigned\":%d,\"completed\":%d,\"queued\":%d,\"drivers\":%d,\"active\":%d,\"undo\":%d,\"logs\":%d,\"running\":%s,\"surgePercent\":%d},",
        stats.tick, stats.arrivals, stats.assigned, stats.completed,
        stats.queued, stats.driver_count, stats.active_count,
        stats.undo_count, stats.log_count,
        stats.running ? "true" : "false", stats.surge_percent);

    printf("\"drivers\":[");
    for (int i = 0; i < driver_count; i++) {
        printf("%s{\"id\":%d,\"node\":%d,\"place\":\"%s\",\"busy\":%s,\"trips\":%d,\"lastFrom\":%d,\"lastTo\":%d}",
            i ? "," : "", drivers[i].id, drivers[i].node,
            sim_place(drivers[i].node), drivers[i].busy ? "true" : "false",
            drivers[i].trips_completed, drivers[i].last_from, drivers[i].last_to);
    }

    printf("],\"activeRides\":[");
    for (int i = 0; i < active_count; i++) {
        printf("%s{\"id\":%d,\"driver\":%d,\"from\":%d,\"to\":%d,\"remaining\":%d}",
            i ? "," : "", active[i].id, active[i].driver_id,
            active[i].from, active[i].to, active[i].remaining);
    }

    printf("],\"history\":[");
    for (int i = 0; i < history_count && i < 20; i++) {
        printf("%s{\"id\":%d,\"driver\":%d,\"from\":%d,\"to\":%d,\"manual\":%s}",
            i ? "," : "", history[i].id, history[i].driver_id,
            history[i].from, history[i].to, history[i].manual ? "true" : "false");
    }

    printf("],\"logs\":[");
    for (int i = 0; i < log_count; i++) {
        printf("%s{\"id\":%d,\"tick\":%d,\"timestamp\":%lld,\"category\":\"%s\",\"message\":\"%s\"}",
            i ? "," : "", logs[i].id, logs[i].tick, logs[i].timestamp, logs[i].category, logs[i].message);
    }
    printf("]}\n");
    fflush(stdout);
}

static int read_number(const char *line, const char *key, int fallback)
{
    const char *value = strstr(line, key);
    if (value == NULL) {
        return fallback;
    }
    value = strchr(value, ':');
    if (value == NULL) {
        return fallback;
    }
    return atoi(value + 1);
}

int main(void)
{
    char line[1024];
    unsigned int seed = 42;

    srand(seed);
    sim_init();
    print_state();

    while (fgets(line, sizeof(line), stdin) != NULL) {
        if (strstr(line, "\"action\":\"start\"") != NULL) {
            sim_start();
        } else if (strstr(line, "\"action\":\"pause\"") != NULL) {
            sim_pause();
        } else if (strstr(line, "\"action\":\"tick\"") != NULL) {
            sim_start();
            sim_tick();
        } else if (strstr(line, "\"action\":\"add\"") != NULL) {
            sim_add_driver();
        } else if (strstr(line, "\"action\":\"undo\"") != NULL) {
            sim_undo();
        } else if (strstr(line, "\"action\":\"reset\"") != NULL) {
            sim_reset();
        } else if (strstr(line, "\"action\":\"request\"") != NULL) {
            int pickup = read_number(line, "\"pickup\"", -1);
            int drop = read_number(line, "\"drop\"", -1);
            sim_manual_dispatch(pickup, drop);
        }
        print_state();
    }

    return 0;
}
