#ifndef PITCREW_H
#define PITCREW_H

#define MAX_DRIVERS 64
#define PLACE_COUNT 16
#define MAX_QUEUE 128
#define MAX_ACTIVITY_LOGS 64
#define LOG_MSG_LEN 128

typedef struct {
    int id;
    int pickup;
    int drop;
} Request;

typedef struct {
    int id;
    int node;
    int busy;
    int trips_completed;
    int last_from;
    int last_to;
} Driver;

typedef struct {
    int id;
    int driver_id;
    int from;
    int to;
    int remaining;
    int manual;
} Ride;

typedef struct {
    int id;
    int tick;
    long long timestamp;
    char category[24];
    char message[LOG_MSG_LEN];
} ActivityLog;

typedef struct {
    int tick;
    int arrivals;
    int assigned;
    int completed;
    int queued;
    int driver_count;
    int active_count;
    int undo_count;
    int log_count;
    int running;
    int surge_percent;
} Stats;

void sim_init(void);
void sim_tick(void);
void sim_step(void);
void sim_start(void);
void sim_pause(void);
void sim_add_driver(void);
void sim_undo(void);
void sim_reset(void);
int sim_request(int pickup, int drop);
int sim_manual_dispatch(int pickup, int drop);
void sim_get_stats(Stats *stats);
int sim_get_drivers(Driver *out, int capacity);
int sim_get_active(Ride *out, int capacity);
int sim_get_history(Ride *out, int capacity);
int sim_get_logs(ActivityLog *out, int capacity);
const char *sim_place(int node);

#endif
