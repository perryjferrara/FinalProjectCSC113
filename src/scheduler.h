#ifndef SCHEDULER_H
#define SCHEDULER_H

// our structure type
struct scheduler_element
{
    int scheduled_time;
    void (*function_pointer)();
    // pointer to function
};

// feed back return
// declare functions
bool add_task(int scheduled_time, void (*function_pointer)());
void inti_scheduler();

// Collect this into queue linklist or array
// simplest data structure is an array

#endif