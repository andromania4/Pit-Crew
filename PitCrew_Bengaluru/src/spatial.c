#include <stdlib.h>
#include "spatial.h"

#define QUADTREE_CAPACITY 4
#define QUADTREE_MAX_DEPTH 6
#define QUADTREE_POOL_SIZE 512

/*
 * Normalized map coordinates derived directly from the 16 Bengaluru service
 * zone lat/lon bounds in frontend/app.js.
 */
static const double place_x[PLACE_COUNT] = {
    0.295, 0.463, 0.382, 0.231, 0.121, 0.247, 1.000, 0.641,
    0.244, 0.453, 0.741, 0.031, 0.000, 0.086, 0.191, 0.637
};

static const double place_y[PLACE_COUNT] = {
    0.520, 0.531, 0.365, 0.326, 0.525, 0.751, 0.498, 0.000,
    1.000, 0.275, 0.457, 0.607, 0.328, 0.626, 0.255, 0.330
};

typedef struct QuadNode {
    double min_x;
    double max_x;
    double min_y;
    double max_y;
    int driver_indexes[MAX_DRIVERS];
    int driver_count;
    struct QuadNode *children[4];
} QuadNode;

static QuadNode node_pool[QUADTREE_POOL_SIZE];
static int pool_used;

static QuadNode *create_node(double min_x, double max_x, double min_y, double max_y)
{
    if (pool_used >= QUADTREE_POOL_SIZE) {
        return NULL;
    }

    QuadNode *node = &node_pool[pool_used++];
    node->min_x = min_x;
    node->max_x = max_x;
    node->min_y = min_y;
    node->max_y = max_y;
    node->driver_count = 0;

    for (int i = 0; i < 4; i++) {
        node->children[i] = NULL;
    }

    return node;
}

static int find_quadrant(const QuadNode *node, double x, double y)
{
    double middle_x = (node->min_x + node->max_x) / 2.0;
    double middle_y = (node->min_y + node->max_y) / 2.0;
    int east = x >= middle_x;
    int north = y >= middle_y;

    return (north ? 0 : 2) + (east ? 1 : 0);
}

static int subdivide(QuadNode *node)
{
    double middle_x = (node->min_x + node->max_x) / 2.0;
    double middle_y = (node->min_y + node->max_y) / 2.0;

    node->children[0] = create_node(node->min_x, middle_x, middle_y, node->max_y);
    node->children[1] = create_node(middle_x, node->max_x, middle_y, node->max_y);
    node->children[2] = create_node(node->min_x, middle_x, node->min_y, middle_y);
    node->children[3] = create_node(middle_x, node->max_x, node->min_y, middle_y);

    return node->children[0] != NULL && node->children[1] != NULL &&
           node->children[2] != NULL && node->children[3] != NULL;
}

static void insert_driver(QuadNode *node, const Driver *drivers, int driver_index, int depth)
{
    if (node == NULL) {
        return;
    }

    if (node->driver_count < QUADTREE_CAPACITY || depth >= QUADTREE_MAX_DEPTH) {
        node->driver_indexes[node->driver_count++] = driver_index;
        return;
    }

    if (node->children[0] == NULL && !subdivide(node)) {
        node->driver_indexes[node->driver_count++] = driver_index;
        return;
    }

    int old_indexes[QUADTREE_CAPACITY];
    int old_count = node->driver_count;
    for (int i = 0; i < old_count; i++) {
        old_indexes[i] = node->driver_indexes[i];
    }
    node->driver_count = 0;

    for (int i = 0; i < old_count; i++) {
        int old_index = old_indexes[i];
        int old_node = drivers[old_index].node;
        int quadrant = find_quadrant(node, place_x[old_node], place_y[old_node]);
        insert_driver(node->children[quadrant], drivers, old_index, depth + 1);
    }

    int place = drivers[driver_index].node;
    int quadrant = find_quadrant(node, place_x[place], place_y[place]);
    insert_driver(node->children[quadrant], drivers, driver_index, depth + 1);
}

static void collect_drivers(
    const QuadNode *node,
    double target_x,
    double target_y,
    int *out,
    int *count
)
{
    if (node == NULL) {
        return;
    }

    for (int i = 0; i < node->driver_count; i++) {
        out[(*count)++] = node->driver_indexes[i];
    }

    /* Visit the quadrant nearest to the target first, without Euclidean pruning,
     * so Dijkstra always ranks every available driver by true road-path distance. */
    int primary = find_quadrant(node, target_x, target_y);
    collect_drivers(node->children[primary], target_x, target_y, out, count);
    for (int i = 0; i < 4; i++) {
        if (i != primary) {
            collect_drivers(node->children[i], target_x, target_y, out, count);
        }
    }
}

void spatial_nearby(Driver *drivers, int count, int target, int *out, int *found)
{
    pool_used = 0;
    *found = 0;

    if (drivers == NULL || out == NULL || target < 0 || target >= PLACE_COUNT) {
        return;
    }

    QuadNode *root = create_node(0.0, 1.0, 0.0, 1.0);
    if (root == NULL) {
        return;
    }

    for (int i = 0; i < count; i++) {
        if (!drivers[i].busy && drivers[i].node >= 0 && drivers[i].node < PLACE_COUNT) {
            insert_driver(root, drivers, i, 0);
        }
    }

    collect_drivers(root, place_x[target], place_y[target], out, found);
}
