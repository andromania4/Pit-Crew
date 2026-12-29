#ifndef GRAPH_H
#define GRAPH_H
#include "pitcrew.h"

#define GRAPH_INF 100000000

void graph_init(void);
int graph_shortest_path(int start, int end, int *path, int *path_len);
void graph_shortest_distances(int start, int out_dist[PLACE_COUNT]);

#endif
