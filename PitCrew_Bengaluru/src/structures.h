#ifndef STRUCTURES_H
#define STRUCTURES_H

#include "pitcrew.h"

typedef struct QNode {
    Request value;
    struct QNode *next;
} QNode;

typedef struct {
    QNode *front;
    QNode *rear;
    int size;
} RequestQueue;

void queue_clear(RequestQueue *queue);
int queue_push(RequestQueue *queue, Request request);
int queue_peek(const RequestQueue *queue, Request *request);
int queue_pop(RequestQueue *queue, Request *request);

typedef struct StackNode {
    int ride_id;
    int driver_id;
    int old_node;
    int old_last_from;
    int old_last_to;
    struct StackNode *next;
} StackNode;

typedef struct {
    StackNode *top;
    int size;
} UndoStack;

void stack_clear(UndoStack *stack);
void stack_push(UndoStack *stack, int ride_id, int driver_id, int old_node, int old_last_from, int old_last_to);
int stack_pop(UndoStack *stack, int *ride_id, int *driver_id, int *old_node, int *old_last_from, int *old_last_to);
void stack_remove_ride(UndoStack *stack, int ride_id);

typedef struct ActivityNode {
    ActivityLog value;
    struct ActivityNode *next;
} ActivityNode;

typedef struct {
    ActivityNode *top;
    int size;
    int next_id;
} ActivityStack;

void activity_clear(ActivityStack *stack);
void activity_push(ActivityStack *stack, int tick, const char *category, const char *message);
int activity_collect(const ActivityStack *stack, ActivityLog *out, int capacity);

typedef struct RideNode {
    Ride value;
    struct RideNode *next;
} RideNode;

void list_clear(RideNode **head);
void list_add(RideNode **head, Ride ride);

typedef struct HistoryNode {
    Ride value;
    struct HistoryNode *prev;
    struct HistoryNode *next;
} HistoryNode;

void history_clear(HistoryNode **head, HistoryNode **tail);
void history_add(HistoryNode **head, HistoryNode **tail, Ride ride);
int history_remove_ride(HistoryNode **head, HistoryNode **tail, int ride_id, Ride *removed);

#endif
