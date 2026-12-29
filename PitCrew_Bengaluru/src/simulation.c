#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pitcrew.h"
#include "structures.h"
#include "graph.h"
#include "spatial.h"

static const char *place_names[PLACE_COUNT] = {
    "MG Road", "Indiranagar", "Koramangala",
    "Jayanagar", "Majestic", "Hebbal",
    "Whitefield", "Electronic City", "Yelahanka",
    "HSR Layout", "Marathahalli", "Rajajinagar",
    "Banashankari", "Malleshwaram", "JP Nagar",
    "Bellandur"
};

static Driver drivers[MAX_DRIVERS];
static int driver_count;
static int tick_number;
static int next_request_id;
static int next_ride_id;
static int arrivals;
static int assigned;
static int completed;
static int running;

static RequestQueue pending;
static UndoStack undo;
static ActivityStack activity;
static RideNode *active_rides;
static HistoryNode *history_head;
static HistoryNode *history_tail;

/* A min-heap ranks eligible drivers by their Dijkstra travel cost. */
typedef struct {
    int driver_index;
    int distance;
} Candidate;

static void heap_push(Candidate *heap, int *size, Candidate candidate)
{
    int index = (*size)++;

    while (index > 0) {
        int parent = (index - 1) / 2;
        if (heap[parent].distance <= candidate.distance) {
            break;
        }

        heap[index] = heap[parent];
        index = parent;
    }

    heap[index] = candidate;
}

static Candidate heap_pop(Candidate *heap, int *size)
{
    Candidate result = heap[0];
    Candidate last = heap[--(*size)];
    int index = 0;

    while (index * 2 + 1 < *size) {
        int child = index * 2 + 1;

        if (child + 1 < *size && heap[child + 1].distance < heap[child].distance) {
            child++;
        }
        if (heap[child].distance >= last.distance) {
            break;
        }

        heap[index] = heap[child];
        index = child;
    }

    if (*size > 0) {
        heap[index] = last;
    }

    return result;
}

/* Open-addressed hash table maps driver IDs to array indexes. */
static int driver_hash[257];

static unsigned int hash_driver_id(int id)
{
    return ((unsigned int)id * 2654435761u) % 257u;
}

static void rebuild_driver_hash(void)
{
    memset(driver_hash, 0, sizeof(driver_hash));

    for (int i = 0; i < driver_count; i++) {
        unsigned int slot = hash_driver_id(drivers[i].id);

        while (driver_hash[slot] != 0) {
            slot = (slot + 1u) % 257u;
        }

        driver_hash[slot] = i + 1;
    }
}

static int find_driver_index(int driver_id)
{
    unsigned int slot = hash_driver_id(driver_id);

    for (int attempt = 0; attempt < 257; attempt++) {
        if (driver_hash[slot] == 0) {
            return -1;
        }

        int index = driver_hash[slot] - 1;
        if (drivers[index].id == driver_id) {
            return index;
        }

        slot = (slot + 1u) % 257u;
    }

    return -1;
}

const char *sim_place(int node)
{
    if (node < 0 || node >= PLACE_COUNT) {
        return "Unknown";
    }

    return place_names[node];
}

void sim_reset(void)
{
    queue_clear(&pending);
    stack_clear(&undo);
    activity_clear(&activity);
    list_clear(&active_rides);
    history_clear(&history_head, &history_tail);

    driver_count = 8;
    for (int i = 0; i < driver_count; i++) {
        drivers[i].id = 100 + i;
        drivers[i].node = (i * 2) % PLACE_COUNT;
        drivers[i].busy = 0;
        drivers[i].trips_completed = 0;
        drivers[i].last_from = drivers[i].node;
        drivers[i].last_to = drivers[i].node;
    }

    rebuild_driver_hash();
    tick_number = 0;
    arrivals = 0;
    assigned = 0;
    completed = 0;
    next_request_id = 1;
    next_ride_id = 1;
    running = 0;

    activity_push(&activity, tick_number, "SYSTEM", "Engine initialized with 8 drivers across 16 zones");
}

void sim_init(void)
{
    graph_init();
    sim_reset();
}

void sim_start(void)
{
    if (!running) {
        running = 1;
        activity_push(&activity, tick_number, "SIM", "Automated tick simulation started");
    }
}

void sim_pause(void)
{
    if (running) {
        running = 0;
        activity_push(&activity, tick_number, "SIM", "Automated tick simulation paused");
    }
}

int sim_request(int pickup, int drop)
{
    if (pickup < 0 || pickup >= PLACE_COUNT ||
        drop < 0 || drop >= PLACE_COUNT || pickup == drop) {
        return 0;
    }

    if (pending.size >= MAX_QUEUE) {
        return 0;
    }

    Request request = { next_request_id, pickup, drop };
    if (!queue_push(&pending, request)) {
        return 0;
    }

    next_request_id++;
    arrivals++;
    return 1;
}

static int compute_ride_ticks(int trip_meters)
{
    /* ~5 km of road distance per simulation tick, bounded to [1, 10]. */
    int ticks = (trip_meters + 4999) / 5000;
    if (ticks < 1) {
        return 1;
    }
    if (ticks > 10) {
        return 10;
    }
    return ticks;
}

static int select_best_driver(int pickup, int *out_distance)
{
    int nearby_ids[MAX_DRIVERS];
    int nearby_count = 0;
    int dist_to_pickup[PLACE_COUNT];

    if (out_distance != NULL) {
        *out_distance = GRAPH_INF;
    }

    /* Quadtree returns all available drivers ordered nearest-quadrant first
     * without Euclidean pruning; Dijkstra ranks them strictly by road path. */
    spatial_nearby(drivers, driver_count, pickup, nearby_ids, &nearby_count);
    graph_shortest_distances(pickup, dist_to_pickup);

    Candidate candidates[MAX_DRIVERS];
    int candidate_count = 0;

    for (int i = 0; i < nearby_count; i++) {
        int driver_index = nearby_ids[i];
        int distance = dist_to_pickup[drivers[driver_index].node];

        if (distance < GRAPH_INF) {
            Candidate candidate = { driver_index, distance };
            heap_push(candidates, &candidate_count, candidate);
        }
    }

    if (candidate_count == 0) {
        return -1;
    }

    Candidate best = heap_pop(candidates, &candidate_count);
    if (out_distance != NULL) {
        *out_distance = best.distance;
    }
    return best.driver_index;
}

/*
 * Executes a manual ride immediately WITHOUT starting or advancing the
 * automated tick simulation. Selects the driver with shortest road-network
 * path distance to pickup, computes the pickup->drop shortest path, moves
 * the driver to the destination, updates history (doubly linked list), pushes
 * undo metadata, and logs the event to the LIFO ActivityStack.
 */
int sim_manual_dispatch(int pickup, int drop)
{
    char msg[LOG_MSG_LEN];
    int path[PLACE_COUNT];
    int path_length = 0;
    int trip_dist;
    int pickup_dist = GRAPH_INF;

    if (pickup < 0 || pickup >= PLACE_COUNT ||
        drop < 0 || drop >= PLACE_COUNT || pickup == drop) {
        return 0;
    }

    trip_dist = graph_shortest_path(pickup, drop, path, &path_length);
    if (trip_dist >= GRAPH_INF) {
        return 0;
    }

    int best_index = select_best_driver(pickup, &pickup_dist);
    if (best_index < 0 || drivers[best_index].busy) {
        /* No free driver right now: queue it in FIFO RequestQueue. */
        if (sim_request(pickup, drop)) {
            snprintf(msg, sizeof(msg),
                "Manual %s -> %s queued (%.1fkm, FIFO)",
                sim_place(pickup), sim_place(drop), trip_dist / 1000.0);
            activity_push(&activity, tick_number, "MANUAL", msg);
            return 1;
        }
        return 0;
    }

    Driver *driver = &drivers[best_index];
    int ride_id = next_ride_id++;
    int prev_node = driver->node;
    int prev_last_from = driver->last_from;
    int prev_last_to = driver->last_to;
    int hops = path_length > 1 ? path_length - 1 : 0;

    arrivals++;
    assigned++;
    completed++;
    driver->node = drop;
    driver->busy = 0;
    driver->trips_completed++;
    driver->last_from = pickup;
    driver->last_to = drop;

    Ride ride = { ride_id, driver->id, pickup, drop, 0, 1 };
    history_add(&history_head, &history_tail, ride);
    stack_push(&undo, ride_id, driver->id, prev_node, prev_last_from, prev_last_to);

    snprintf(msg, sizeof(msg),
        "Manual #%d: D%d %s->%s (%.1fkm, +%0.1fkm, %dh)",
        ride_id, driver->id, sim_place(pickup), sim_place(drop),
        trip_dist / 1000.0, pickup_dist / 1000.0, hops);
    activity_push(&activity, tick_number, "MANUAL", msg);

    return 1;
}

void sim_add_driver(void)
{
    char msg[LOG_MSG_LEN];
    if (driver_count >= MAX_DRIVERS) {
        return;
    }

    drivers[driver_count].id = 100 + driver_count;
    drivers[driver_count].node = rand() % PLACE_COUNT;
    drivers[driver_count].busy = 0;
    drivers[driver_count].trips_completed = 0;
    drivers[driver_count].last_from = drivers[driver_count].node;
    drivers[driver_count].last_to = drivers[driver_count].node;

    snprintf(msg, sizeof(msg), "Added Driver D%d at %s (Hash + Quadtree)",
        drivers[driver_count].id, sim_place(drivers[driver_count].node));
    driver_count++;
    rebuild_driver_hash();
    activity_push(&activity, tick_number, "FLEET", msg);
}

static void generate_automatic_requests(void)
{
    int generated = rand() % 4;

    for (int i = 0; i < generated && pending.size < MAX_QUEUE; i++) {
        int pickup = rand() % PLACE_COUNT;
        int drop = rand() % PLACE_COUNT;

        while (drop == pickup) {
            drop = rand() % PLACE_COUNT;
        }

        sim_request(pickup, drop);
    }
}

static void dispatch_one_request(void)
{
    char msg[LOG_MSG_LEN];
    Request request;
    int pickup_dist = GRAPH_INF;
    int trip_dist;
    int path_length = 0;

    if (!queue_peek(&pending, &request)) {
        return;
    }

    int best_index = select_best_driver(request.pickup, &pickup_dist);
    if (best_index < 0 || drivers[best_index].busy) {
        /* Preserve true FIFO order: leave the request at the front of the queue. */
        return;
    }

    queue_pop(&pending, &request);

    trip_dist = graph_shortest_path(request.pickup, request.drop, NULL, &path_length);
    if (trip_dist >= GRAPH_INF) {
        return;
    }

    Driver *driver = &drivers[best_index];
    int ride_id = next_ride_id++;
    int duration = compute_ride_ticks(trip_dist);

    stack_push(&undo, ride_id, driver->id, driver->node, driver->last_from, driver->last_to);
    driver->busy = 1;
    driver->last_from = request.pickup;
    driver->last_to = request.drop;

    Ride ride = { ride_id, driver->id, request.pickup, request.drop, duration, 0 };
    list_add(&active_rides, ride);
    assigned++;

    snprintf(msg, sizeof(msg),
        "Auto #%d: D%d %s->%s (%.1fkm, +%0.1fkm, %dt)",
        ride_id, driver->id, sim_place(request.pickup), sim_place(request.drop),
        trip_dist / 1000.0, pickup_dist / 1000.0, duration);
    activity_push(&activity, tick_number, "DISPATCH", msg);
}

static void progress_active_rides(void)
{
    char msg[LOG_MSG_LEN];
    RideNode **link = &active_rides;

    while (*link != NULL) {
        RideNode *ride_node = *link;
        ride_node->value.remaining--;

        if (ride_node->value.remaining <= 0) {
            int driver_index = find_driver_index(ride_node->value.driver_id);

            if (driver_index >= 0) {
                drivers[driver_index].node = ride_node->value.to;
                drivers[driver_index].busy = 0;
                drivers[driver_index].trips_completed++;
            }

            history_add(&history_head, &history_tail, ride_node->value);
            stack_remove_ride(&undo, ride_node->value.id);
            completed++;

            snprintf(msg, sizeof(msg), "Ride #%d completed by D%d at %s",
                ride_node->value.id, ride_node->value.driver_id,
                sim_place(ride_node->value.to));
            activity_push(&activity, tick_number, "COMPLETE", msg);

            *link = ride_node->next;
            free(ride_node);
        } else {
            link = &ride_node->next;
        }
    }
}

void sim_step(void)
{
    tick_number++;
    generate_automatic_requests();
    dispatch_one_request();
    progress_active_rides();
}

void sim_tick(void)
{
    if (!running) {
        return;
    }

    sim_step();
}

void sim_undo(void)
{
    char msg[LOG_MSG_LEN];
    int ride_id;
    int driver_id;
    int old_node;
    int old_last_from;
    int old_last_to;

    while (stack_pop(&undo, &ride_id, &driver_id, &old_node, &old_last_from, &old_last_to)) {
        RideNode **link = &active_rides;
        int ride_found = 0;
        int was_completed = 0;

        while (*link != NULL) {
            if ((*link)->value.id == ride_id) {
                RideNode *removed = *link;
                *link = removed->next;
                free(removed);
                ride_found = 1;
                break;
            }
            link = &(*link)->next;
        }

        if (!ride_found) {
            /* Locate the completed manual ride anywhere in the doubly linked history list. */
            if (history_remove_ride(&history_head, &history_tail, ride_id, NULL)) {
                ride_found = 1;
                was_completed = 1;
                if (completed > 0) {
                    completed--;
                }
            }
        }

        if (!ride_found) {
            /* Stale undo entry; continue to next entry on the stack. */
            continue;
        }

        if (assigned > 0) {
            assigned--;
        }

        int driver_index = find_driver_index(driver_id);
        if (driver_index >= 0) {
            if (was_completed && drivers[driver_index].trips_completed > 0) {
                drivers[driver_index].trips_completed--;
            }

            /* Only rewind driver position/status if not currently on another active ride. */
            if (!was_completed || !drivers[driver_index].busy) {
                drivers[driver_index].node = old_node;
                drivers[driver_index].busy = 0;
                drivers[driver_index].last_from = old_last_from;
                drivers[driver_index].last_to = old_last_to;
                snprintf(msg, sizeof(msg), "Undo ride #%d: D%d restored to %s (UndoStack)",
                    ride_id, driver_id, sim_place(old_node));
            } else {
                snprintf(msg, sizeof(msg), "Undo ride #%d removed (D%d busy on another ride)",
                    ride_id, driver_id);
            }
        } else {
            snprintf(msg, sizeof(msg), "Undo ride #%d removed (UndoStack)", ride_id);
        }

        activity_push(&activity, tick_number, "UNDO", msg);
        return;
    }
}

void sim_get_stats(Stats *stats)
{
    memset(stats, 0, sizeof(*stats));
    stats->tick = tick_number;
    stats->arrivals = arrivals;
    stats->assigned = assigned;
    stats->completed = completed;
    stats->queued = pending.size;
    stats->driver_count = driver_count;
    stats->undo_count = undo.size;
    stats->log_count = activity.size;
    stats->running = running;

    for (RideNode *ride = active_rides; ride != NULL; ride = ride->next) {
        stats->active_count++;
    }

    int available_drivers = driver_count - stats->active_count;
    if (available_drivers < 1) {
        available_drivers = 1;
    }

    int demand_pressure = pending.size + stats->active_count;
    stats->surge_percent = 100 + (demand_pressure * 25 / available_drivers);
    if (stats->surge_percent > 200) {
        stats->surge_percent = 200;
    }
}

int sim_get_drivers(Driver *out, int capacity)
{
    int count = driver_count < capacity ? driver_count : capacity;
    memcpy(out, drivers, (size_t)count * sizeof(*out));
    return count;
}

int sim_get_active(Ride *out, int capacity)
{
    int count = 0;

    for (RideNode *ride = active_rides; ride != NULL && count < capacity; ride = ride->next) {
        out[count++] = ride->value;
    }

    return count;
}

int sim_get_history(Ride *out, int capacity)
{
    int count = 0;

    for (HistoryNode *ride = history_head; ride != NULL && count < capacity; ride = ride->next) {
        out[count++] = ride->value;
    }

    return count;
}

int sim_get_logs(ActivityLog *out, int capacity)
{
    return activity_collect(&activity, out, capacity);
}
