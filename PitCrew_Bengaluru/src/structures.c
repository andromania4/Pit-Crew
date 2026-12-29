#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "structures.h"

/* --------------------------- FIFO request queue --------------------------- */

void queue_clear(RequestQueue *queue)
{
    Request discarded;

    while (queue_pop(queue, &discarded)) {
        /* Pop until the queue is empty. */
    }
}

int queue_push(RequestQueue *queue, Request request)
{
    QNode *node = malloc(sizeof *node);
    if (node == NULL) {
        return 0;
    }

    node->value = request;
    node->next = NULL;

    if (queue->rear != NULL) {
        queue->rear->next = node;
    } else {
        queue->front = node;
    }

    queue->rear = node;
    queue->size++;
    return 1;
}

int queue_peek(const RequestQueue *queue, Request *request)
{
    if (queue->front == NULL) {
        return 0;
    }

    *request = queue->front->value;
    return 1;
}

int queue_pop(RequestQueue *queue, Request *request)
{
    if (queue->front == NULL) {
        return 0;
    }

    QNode *node = queue->front;
    *request = node->value;
    queue->front = node->next;

    if (queue->front == NULL) {
        queue->rear = NULL;
    }

    free(node);
    queue->size--;
    return 1;
}

/* ---------------------------- LIFO undo stack ----------------------------- */

void stack_clear(UndoStack *stack)
{
    int ride_id;
    int driver_id;
    int old_node;
    int old_last_from;
    int old_last_to;

    while (stack_pop(stack, &ride_id, &driver_id, &old_node, &old_last_from, &old_last_to)) {
        /* Pop until the stack is empty. */
    }
}

void stack_push(UndoStack *stack, int ride_id, int driver_id, int old_node, int old_last_from, int old_last_to)
{
    StackNode *node = malloc(sizeof *node);
    if (node == NULL) {
        return;
    }

    node->ride_id = ride_id;
    node->driver_id = driver_id;
    node->old_node = old_node;
    node->old_last_from = old_last_from;
    node->old_last_to = old_last_to;
    node->next = stack->top;

    stack->top = node;
    stack->size++;
}

int stack_pop(UndoStack *stack, int *ride_id, int *driver_id, int *old_node, int *old_last_from, int *old_last_to)
{
    if (stack->top == NULL) {
        return 0;
    }

    StackNode *node = stack->top;
    *ride_id = node->ride_id;
    *driver_id = node->driver_id;
    *old_node = node->old_node;
    *old_last_from = node->old_last_from;
    *old_last_to = node->old_last_to;

    stack->top = node->next;
    free(node);
    stack->size--;
    return 1;
}

void stack_remove_ride(UndoStack *stack, int ride_id)
{
    StackNode **link = &stack->top;

    while (*link != NULL) {
        if ((*link)->ride_id == ride_id) {
            StackNode *removed = *link;
            *link = removed->next;
            free(removed);
            stack->size--;
            return;
        }
        link = &(*link)->next;
    }
}

/* -------------------------- LIFO activity log stack ----------------------- */

void activity_clear(ActivityStack *stack)
{
    ActivityNode *node = stack->top;
    while (node != NULL) {
        ActivityNode *next = node->next;
        free(node);
        node = next;
    }
    stack->top = NULL;
    stack->size = 0;
    stack->next_id = 1;
}

void activity_push(ActivityStack *stack, int tick, const char *category, const char *message)
{
    ActivityNode *node = malloc(sizeof *node);
    if (node == NULL) {
        return;
    }

    node->value.id = stack->next_id++;
    node->value.tick = tick;
    node->value.timestamp = (long long)time(NULL);
    strncpy(node->value.category, category, sizeof(node->value.category) - 1);
    node->value.category[sizeof(node->value.category) - 1] = '\0';
    strncpy(node->value.message, message, sizeof(node->value.message) - 1);
    node->value.message[sizeof(node->value.message) - 1] = '\0';

    node->next = stack->top;
    stack->top = node;
    stack->size++;

    /* Trim oldest entries beyond MAX_ACTIVITY_LOGS to bound memory. */
    if (stack->size > MAX_ACTIVITY_LOGS) {
        ActivityNode **link = &stack->top;
        int count = 0;
        while (*link != NULL && count < MAX_ACTIVITY_LOGS) {
            link = &(*link)->next;
            count++;
        }
        while (*link != NULL) {
            ActivityNode *old = *link;
            *link = old->next;
            free(old);
            stack->size--;
        }
    }
}

int activity_collect(const ActivityStack *stack, ActivityLog *out, int capacity)
{
    int count = 0;
    for (const ActivityNode *node = stack->top; node != NULL && count < capacity; node = node->next) {
        out[count++] = node->value;
    }
    return count;
}

/* -------------------------- Singly linked ride list ----------------------- */

void list_clear(RideNode **head)
{
    while (*head != NULL) {
        RideNode *node = *head;
        *head = node->next;
        free(node);
    }
}

void list_add(RideNode **head, Ride ride)
{
    RideNode *node = malloc(sizeof *node);
    if (node == NULL) {
        return;
    }

    node->value = ride;
    node->next = *head;
    *head = node;
}

/* ----------------------- Doubly linked history list ----------------------- */

void history_clear(HistoryNode **head, HistoryNode **tail)
{
    while (*head != NULL) {
        HistoryNode *node = *head;
        *head = node->next;
        free(node);
    }

    *tail = NULL;
}

void history_add(HistoryNode **head, HistoryNode **tail, Ride ride)
{
    HistoryNode *node = malloc(sizeof *node);
    if (node == NULL) {
        return;
    }

    node->value = ride;
    node->prev = NULL;
    node->next = *head;

    if (*head != NULL) {
        (*head)->prev = node;
    } else {
        *tail = node;
    }

    *head = node;
}

int history_remove_ride(HistoryNode **head, HistoryNode **tail, int ride_id, Ride *removed)
{
    HistoryNode *node = *head;

    while (node != NULL) {
        if (node->value.id == ride_id) {
            if (removed != NULL) {
                *removed = node->value;
            }
            if (node->prev != NULL) {
                node->prev->next = node->next;
            } else {
                *head = node->next;
            }
            if (node->next != NULL) {
                node->next->prev = node->prev;
            } else {
                *tail = node->prev;
            }
            free(node);
            return 1;
        }
        node = node->next;
    }

    return 0;
}
