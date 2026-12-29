#include <stddef.h>
#include "graph.h"

static int roads[PLACE_COUNT][PLACE_COUNT];

void graph_init(void)
{
    /*
     * Realistic Bengaluru road-corridor graph between the 16 service zones.
     * Edge weights are estimated driving road distances in meters
     * (offline approximation aligned with major Bengaluru corridors;
     * unrealistic cross-city direct shortcuts have been removed).
     *
     * Zone IDs:
     *  0 MG Road        1 Indiranagar    2 Koramangala    3 Jayanagar
     *  4 Majestic       5 Hebbal         6 Whitefield     7 Electronic City
     *  8 Yelahanka      9 HSR Layout    10 Marathahalli  11 Rajajinagar
     * 12 Banashankari  13 Malleshwaram  14 JP Nagar      15 Bellandur
     */
    static const int edges[][3] = {
        /* Central core */
        {0, 1, 4900},    /* MG Road <-> Indiranagar (Old Madras Rd / 100ft Rd) */
        {0, 2, 6500},    /* MG Road <-> Koramangala (Richmond / Hosur Rd) */
        {0, 3, 7400},    /* MG Road <-> Jayanagar (Lalbagh / Ashoka Pillar) */
        {0, 4, 5200},    /* MG Road <-> Majestic (Cubbon Park / KG Rd) */
        {0, 5, 9200},    /* MG Road <-> Hebbal (Palace Rd / Bellary Rd) */
        {0, 13, 7500},   /* MG Road <-> Malleshwaram (Sankey Rd) */

        /* West / North-West / North */
        {4, 11, 4200},   /* Majestic <-> Rajajinagar (Dr Rajkumar Rd) */
        {4, 13, 4500},   /* Majestic <-> Malleshwaram (Seshadripuram) */
        {4, 3, 7800},    /* Majestic <-> Jayanagar (JC Rd / Minerva) */
        {4, 12, 8200},   /* Majestic <-> Banashankari (Mysore Rd / Bull Temple) */
        {11, 13, 2100},  /* Rajajinagar <-> Malleshwaram (Chord Rd) */
        {11, 5, 8600},   /* Rajajinagar <-> Hebbal (ORR / Yeshwanthpur) */
        {13, 5, 6200},   /* Malleshwaram <-> Hebbal (CV Raman Rd / Mekhri Circle) */
        {5, 8, 9200},    /* Hebbal <-> Yelahanka (Bellary Rd / NH44) */

        /* East / Outer Ring Road */
        {1, 2, 6800},    /* Indiranagar <-> Koramangala (Inner Ring Rd) */
        {1, 10, 8800},   /* Indiranagar <-> Marathahalli (Old Airport Rd) */
        {10, 6, 8200},   /* Marathahalli <-> Whitefield (ITPL / Kundalahalli) */
        {10, 15, 5800},  /* Marathahalli <-> Bellandur (ORR) */
        {15, 6, 11800},  /* Bellandur <-> Whitefield (Panathur / Varthur Rd) */
        {15, 2, 7600},   /* Bellandur <-> Koramangala (Sarjapur Rd / ORR) */
        {15, 9, 6400},   /* Bellandur <-> HSR Layout (ORR) */
        {5, 10, 16800},  /* Hebbal <-> Marathahalli (North/East ORR via KR Puram) */
        {1, 5, 11500},   /* Indiranagar <-> Hebbal (Banaswadi / ORR) */

        /* South / Hosur Rd corridor */
        {2, 3, 5400},    /* Koramangala <-> Jayanagar (Bannerghatta / Dairy Circle) */
        {2, 9, 4400},    /* Koramangala <-> HSR Layout (27th Main / Hosur Rd) */
        {3, 12, 6800},   /* Jayanagar <-> Banashankari (ORR / 9th Block) */
        {3, 14, 3400},   /* Jayanagar <-> JP Nagar (11th Main / 4th Block) */
        {12, 14, 5900},  /* Banashankari <-> JP Nagar (Kanakapura Rd / ORR) */
        {14, 9, 8600},   /* JP Nagar <-> HSR Layout (BTM / Silk Board ORR) */
        {9, 7, 11400},   /* HSR Layout <-> Electronic City (Hosur Rd / Elevated Expwy) */
        {15, 7, 14200},  /* Bellandur <-> Electronic City (Hosa Rd / Kudlu) */
        {14, 7, 15800}   /* JP Nagar <-> Electronic City (Bannerghatta / NICE Rd) */
    };

    for (int i = 0; i < PLACE_COUNT; i++) {
        for (int j = 0; j < PLACE_COUNT; j++) {
            roads[i][j] = 0;
        }
    }

    for (int i = 0; i < (int)(sizeof(edges) / sizeof(edges[0])); i++) {
        int from = edges[i][0];
        int to = edges[i][1];
        int cost = edges[i][2];
        roads[from][to] = cost;
        roads[to][from] = cost;
    }
}

static void run_dijkstra(int start, int distance[PLACE_COUNT], int previous[PLACE_COUNT])
{
    int visited[PLACE_COUNT] = {0};

    for (int i = 0; i < PLACE_COUNT; i++) {
        distance[i] = GRAPH_INF;
        if (previous != NULL) {
            previous[i] = -1;
        }
    }

    if (start < 0 || start >= PLACE_COUNT) {
        return;
    }

    distance[start] = 0;

    for (int step = 0; step < PLACE_COUNT; step++) {
        int current = -1;

        for (int i = 0; i < PLACE_COUNT; i++) {
            if (!visited[i] && (current == -1 || distance[i] < distance[current])) {
                current = i;
            }
        }

        if (current == -1 || distance[current] >= GRAPH_INF) {
            break;
        }

        visited[current] = 1;
        for (int next = 0; next < PLACE_COUNT; next++) {
            int cost = roads[current][next];
            if (cost <= 0 || visited[next]) {
                continue;
            }

            int candidate = distance[current] + cost;
            if (candidate < distance[next]) {
                distance[next] = candidate;
                if (previous != NULL) {
                    previous[next] = current;
                }
            }
        }
    }
}

void graph_shortest_distances(int start, int out_dist[PLACE_COUNT])
{
    run_dijkstra(start, out_dist, NULL);
}

int graph_shortest_path(int start, int end, int *path, int *path_len)
{
    int distance[PLACE_COUNT];
    int previous[PLACE_COUNT];
    int reverse_path[PLACE_COUNT];
    int path_count = 0;

    if (path_len != NULL) {
        *path_len = 0;
    }

    if (start < 0 || start >= PLACE_COUNT || end < 0 || end >= PLACE_COUNT) {
        return GRAPH_INF;
    }

    run_dijkstra(start, distance, previous);

    if (distance[end] >= GRAPH_INF) {
        return GRAPH_INF;
    }

    for (int node = end; node != -1 && path_count < PLACE_COUNT; node = previous[node]) {
        reverse_path[path_count++] = node;
    }

    if (path_len != NULL) {
        *path_len = path_count;
    }

    if (path != NULL) {
        for (int i = 0; i < path_count; i++) {
            path[i] = reverse_path[path_count - i - 1];
        }
    }

    return distance[end];
}
